using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Diagnostics;
using System.Security.Cryptography;
using System.Threading;
using System.Globalization;

// Pose exchange only. The receiving game computes all actor movement locally.
sealed class PartyLink : IDisposable {
    readonly LinkWire socket;
    IPEndPoint endpoint;
    readonly HMACSHA256 mac;
    readonly Guid nonce=Guid.NewGuid();
    Guid remote;
    readonly bool client;
    int received, sent;
    long last=-10000;
    readonly LinkClock clock;
    public int count, rejected;
    public Pose other;
    // Fresh for 400 ms. For a further 800 ms the companion is held in place, so a
    // few lost packets do not hand it back to the party AI.
    const int Fresh=400,Keep=1200;
    // How many updates old an acknowledgement may be. Four rejected every packet
    // once the round trip passed about 300 ms. Must stay below stamp.Length.
    const int Window=12;
    public bool connected {get{return Heard(Fresh);}}
    public bool holding {get{return !connected && Heard(Keep);}}
    bool Heard(int limit){return other!=null && clock.ElapsedMilliseconds-last<limit;}
    public static bool Private(IPAddress ip){
        byte[] a=ip.GetAddressBytes();
        return a.Length==4 && (ip.Equals(IPAddress.Loopback)||a[0]==10||a[0]==192&&a[1]==168||
            a[0]==172&&a[1]>=16&&a[1]<=31||a[0]==100&&a[1]>=64&&a[1]<=127);
    }
    const int Port=41771;
    // The simulator supplies its own wire and clock. Normal play uses the defaults.
    public PartyLink(bool client,string peer,string key,LinkWire wire=null,LinkClock time=null){
        this.client=client;
        var address=IPAddress.Parse(peer);
        if(!Private(address))throw new Exception("Select a private IPv4 address.");
        var secret=Convert.FromBase64String(key);
        if(secret.Length!=16)throw new Exception("Invalid invite.");
        clock=time??new LinkClock();
        endpoint=client?new IPEndPoint(address,Port):null;
        socket=wire??new LinkWire(client,new IPEndPoint(address,Port));
        mac=new HMACSHA256(secret);
    }
    byte[] Packet(Pose own){
        using(var stream=new MemoryStream())using(var w=new BinaryWriter(stream)){
            w.Write(0x3931544c);w.Write(client);w.Write(own.battle);w.Write(remote.ToByteArray());w.Write(received);
            w.Write(own.Packet(nonce));
            w.Write(mac.ComputeHash(stream.ToArray()));return stream.ToArray();
        }
    }
    bool Receive(byte[] b){
        if(b.Length!=114)return false;
        var h=mac.ComputeHash(b,0,82);int mismatch=0;
        for(int i=0;i<32;i++)mismatch|=h[i]^b[82+i];
        if(mismatch!=0)return false;
        using(var r=new BinaryReader(new MemoryStream(b))){
            if(r.ReadInt32()!=0x3931544c || r.ReadBoolean()==client)return false;
            bool battle=r.ReadBoolean();Guid echo=new Guid(r.ReadBytes(16));int ack=r.ReadInt32();
            byte[] data=r.ReadBytes(56);
            var id=new byte[16];Buffer.BlockCopy(data,4,id,0,16);Guid source=new Guid(id);
            var q=Pose.Decode(data,source);
            if(q==null || source==Guid.Empty)return false;
            if(source!=remote){
                if(connected)return false;
                remote=source;received=0;other=null;ForgetMotion();
            }
            if(q.seq<=received)return false;
            received=q.seq;
            if(echo!=nonce || ack<1 || ack>sent || sent-ack>Window)return false;
            long now=clock.ElapsedMilliseconds;
            if(!connected && count>0){resumes++;if(!holding)ForgetMotion();}
            ackMs=(int)Math.Min(9999,now-stamp[ack%stamp.Length]);
            q.battle=battle;
            Track(q,now);
            other=q;last=now;count++;return true;
        }
    }
    public void Reset(){other=null;sent+=8;ackMs=-1;ForgetMotion();}
    public void Exchange(Pose own){
        own.seq=++sent;stamp[sent%stamp.Length]=clock.ElapsedMilliseconds;
        byte[] b=Packet(own);
        try{
            if(client)socket.Send(b,b.Length);else if(endpoint!=null)socket.Send(b,b.Length,endpoint);
            for(int i=0;i<64 && socket.Available>0;i++){
                IPEndPoint from=null;
                                byte[] data=socket.Receive(ref from);
                if(!Private(from.Address) || (!client && connected && !from.Equals(endpoint))){rejected++;continue;}
                int before=received;Guid previousPeer=remote;
                if(!Receive(data))rejected++;
                if(!client && (received!=before || remote!=previousPeer))endpoint=from;
            }
                }catch(SocketException e){
            switch(e.SocketErrorCode){
                case SocketError.ConnectionReset: case SocketError.NetworkDown:
                case SocketError.NetworkUnreachable: case SocketError.HostUnreachable:
                case SocketError.TimedOut: case SocketError.NoBufferSpaceAvailable:
                    // Stop issuing moves immediately and let the next tick retry.
                    other=null;ForgetMotion();break;
                default: throw;
            }
        }
    }
    // After a local pause. Skips enough numbers to void every earlier acknowledgement.
    public void Restart(){Reset();sent+=8;}
    public int ackMs=-1, resumes;
    public string gait="Idle", away="";
    readonly long[] stamp=new long[16];
    public const int Face=999997, Hold=999998;
    // Above PlaceLow a command puts the companion at an absolute x and z, at height y - PlaceBase.
    public const float PlaceLow=1000000, PlaceBase=1020000;
    public static bool Vertical(float id){return id>=1.5f && id<=2.5f;}
    // The script ends each turn after 0.098 s, which moves the companion only part
    // of the way. Repeat it for this many updates after the peer's yaw changes.
    public const int Turn=20;
    float lastYaw=float.NaN;
    int still, turning;

    // Peer motion. The two updates rarely line up, so the companion walks the
    // peer's recent path instead of chasing the newest position. See Trail below.
    readonly Trail path=new Trail();
    long offset=long.MaxValue;
    void Track(Pose q,long now){
        long gap=other==null?0:q.ms-other.ms;
        path.Add(q.ms,q.a[0],q.a[2]);
        // Smallest receive minus send time seen lately. It rises slowly to follow
        // clock drift and starts again if the peer's clock restarts.
        long seen=now-q.ms;
        offset=offset==long.MaxValue || seen-offset>2000?seen:Math.Min(offset+1,seen);
        WatchHeight(q,gap);
    }

    // Jumps. Slopes and stairs rise in proportion to ground covered. A jump rises
    // faster than that. In the game a vertical command sets an upward speed and
    // normal gravity then acts, so a jump is one push, sized for the peak the
    // peer is heading for. Steering the height on every update overshoots badly.
    const float Gravity=25, Highest=1.7f; // the recorded player jump: about 1.5 units, down again within 0.7 s
    float floor, leap, kick=0.25f; // leap: peak to reach, 0 when there is none
    int grounded;
    bool rising, airborne, measure;
    long airborneAt;
    void WatchHeight(Pose q,long gap){
        float y=q.a[1];
        if(gap<=0 || gap>400){floor=y;grounded=0;rising=false;airborne=false;return;}
        if(airborne){
            if(measure){
                // The first rising sample may include time on the ground. This one
                // is all flight, so its speed tells how high the jump will go.
                measure=false;
                float speed=Math.Max(0,(y-other.a[1])*1000/gap-Gravity*gap/2000);
                leap=Math.Max(0.3f,Math.Min(Highest,Math.Max(y,other.a[1])-floor+speed*speed/(2*Gravity)));
            }
            if(y-floor>0.07f && q.ms-airborneAt<1300)return;
            airborne=false;grounded=0;rising=false;
        }
        float dx=q.a[0]-other.a[0],dz=q.a[2]-other.a[2],dy=y-other.a[1];
        float run=(float)Math.Sqrt(dx*dx+dz*dz);
        bool climb=dy>0.03f*gap/100 && dy>0.5f*run;
        if(!climb){grounded++;rising=false;return;}
        // The first airborne sample can land just after takeoff and barely rise.
        if(!rising)floor=other.a[1];
        rising=true;
        if(grounded>=2 && y-floor>0.16f && y-floor<1.6f){
            airborne=measure=true;airborneAt=q.ms;
        }
    }
    // The companion's own jump.
    long flight=-1;
    float ground, top, goal;
    int lowered;
    void Fly(Pose replica,long now){
        if(flight<0)return;
        float up=replica.a[1]-ground;
        top=Math.Max(top,up);
        if(now-flight<350 || up>0.1f && now-flight<2500)return;
        // The push needed depends on frame rate. Learn it from the height reached, but not
        // from a small hop or a blocked jump: those made the next real jump far too high.
        if(goal>=0.6f && top>0.4f*goal)kick=Math.Max(0.1f,Math.Min(0.35f,kick*Math.Max(0.6f,Math.Min(1.6f,(float)Math.Sqrt(goal/top)))));
        flight=-1;
    }
    void ForgetMotion(){
        lastYaw=float.NaN;still=0;gait="Idle";
        path.Clear();leap=0;grounded=0;rising=false;
    }
    // Null releases the companion to the party AI.
    void Release(){
        if(paired){strayed=true;strayAt=-1;}
        ForgetMotion();paired=placing=false;flight=-1;stuck=0;checkAt=nearAt=placedAt=-1;
    }
    // Far apart. The companion follows the peer anywhere the game keeps loaded, and
    // is a normal party member beyond that. One that is stuck or a long way behind is
    // placed beside the peer. After three failures the game's AI has it for a while.
    public enum State{Following,CatchingUp,Apart,Blocked}
    public State follow=State.Following;
    public bool canPlace;          // the installed script has the place command
    public float reach=1900;       // tested to 1980: how far from the player the companion may go
    float limit=1e9f;              // where the ground ran out. Forgotten after two minutes
    long limitAt;
    long checkAt=-1, nearAt=-1, placedAt=-1, retryAt=-1, strayAt=-1;
    float markX, markZ;
    int stuck, tries;
    bool placing, strayed;
    static bool Placed(float[] prior){return prior!=null && prior[1]>PlaceLow;}
    // Leaves the companion to the game. If the game has not brought a far one back
    // after a while, place it behind the player once.
    float[] Leave(Pose local,Pose replica,float[] prior,long now){
        Release();
        float x=replica.a[0]-local.a[0],z=replica.a[2]-local.a[2];
        if(!strayed)return null;
        if(x*x+z*z<=625 || Placed(prior)){strayed=false;return null;}
        if(strayAt<0)strayAt=now;
        if(!canPlace || local.battle || now-strayAt<8000)return null;
        double yaw=local.a[4]*Math.PI/180;
        return new float[]{local.a[0]-1.5f*(float)Math.Sin(yaw),PlaceBase+local.a[1],local.a[2]-1.5f*(float)Math.Cos(yaw)};
    }
    // Only a companion already following the peer is worth holding through a gap.
    bool paired;
    static float[] Lift(float x,float dy,float z){
        return new float[]{x,2+Math.Max(-0.5f,Math.Min(0.5f,dy)),z};
    }
    public float[] Move(Pose local,Pose replica,int seq,float[] prior){
        away="";
        long now=clock.ElapsedMilliseconds;
        Fly(replica,now);
        if(local.battle)return Leave(local,replica,prior,now);
        if(holding && paired && !other.battle){
            gait="Holding";still=0;lastYaw=float.NaN;leap=0;
            return new float[]{0,Hold,0};
        }
        if(!connected || other.battle)return Leave(local,replica,prior,now);
        float x=other.a[0]-replica.a[0],z=other.a[2]-replica.a[2];
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2];
        if(now-limitAt>120000)limit=1e9f;
        float edgeAt=Math.Min(reach,limit),edge=follow==State.Apart?edgeAt*0.85f:edgeAt;
        if(dx*dx+dz*dz>edge*edge){
            follow=State.Apart;retryAt=-1;tries=0;away=Directions(local);
            return Leave(local,replica,prior,now);
        }
        float lag=x*x+z*z,drop=Math.Abs(other.a[1]-replica.a[1]),most=canPlace?12:40;
        if(placing && Placed(prior)){placing=false;placedAt=now;tries++;}
        if(lag<25 && drop<=2.8f){if(nearAt<0)nearAt=now;else if(now-nearAt>3000)tries=0;}else nearAt=-1;
        bool behind=lag>2.25f || drop>2.8f,settling=placedAt>=0 && now-placedAt<600;
        if(!behind){stuck=0;checkAt=-1;}
        else if(checkAt<0){checkAt=now;markX=replica.a[0];markZ=replica.a[2];}
        else if(now-checkAt>=1000){
            float mx=replica.a[0]-markX,mz=replica.a[2]-markZ;
            stuck=mx*mx+mz*mz<1 || drop>12?stuck+1:0; // or falling: no ground under him
            checkAt=now;markX=replica.a[0];markZ=replica.a[2];
        }
        bool lost=!settling && (placing || lag>most*most || tries>0 && drop>12 || stuck>=(canPlace?2:10));
        if(now<retryAt || lost && (!canPlace || tries>=3)){
            if(now>=retryAt){
                retryAt=now+10000;
                float d=(float)Math.Sqrt(dx*dx+dz*dz);
                if(d>100){limit=d*0.9f;limitAt=now;} // probably not loaded that far out
            }
            tries=0;follow=State.Blocked;away="Companion can't reach your friend yet";
            return Leave(local,replica,prior,now);
        }
        trend=float.NaN;paired=true;strayed=false;
        if(settling || lost && !airborne){
            follow=State.CatchingUp;gait="Placing";still=0;lastYaw=float.NaN;leap=0;flight=-1;stuck=0;checkAt=-1;
            if(settling)return new float[]{0,Hold,0};
            placing=true;
            return new float[]{other.a[0],PlaceBase+other.a[1],other.a[2]};
        }
        follow=lag>9 || drop>2.8f?State.CatchingUp:State.Following;
        bool under=prior!=null && prior[1]>0 && prior[1]<Face; // a move is still under way
        bool go=path.Step(now,offset,(double)replica.a[0]+(under?prior[0]:0),(double)replica.a[2]+(under?prior[2]:0),out x,out z);
        if(leap>0 && flight<0){
            goal=leap;leap=0;top=0;lowered=0;flight=now;ground=replica.a[1];
            gait="Air";still=0;lastYaw=float.NaN;
            return Lift(x,kick*(float)Math.Sqrt(goal),z);
        }
        leap=0;
        // Gravity lands the companion. Help only if it is still up long after.
        if(flight>=0 && now-flight>1500 && lowered<4 && (prior==null || !Vertical(prior[1]))){
            lowered++;gait="Air";
            return Lift(x,-0.3f,z);
        }
        if(flight>=0 && !go){gait="Air";still=0;return new float[]{0,Hold,0};}
        if(go){
            still=0;lastYaw=float.NaN;gait=x*x+z*z>0.3f?"Fast":"Moving";
            return new float[]{x,10+seq%990000,z};
        }
        gait="Idle";
        float yaw=Pose.Wrap(other.a[4]);
        if(++still>=3 && (float.IsNaN(lastYaw) || Math.Abs(Pose.Wrap(yaw-lastYaw))>=6)){lastYaw=yaw;turning=Turn;}
        if(still>=3 && turning>0){
            turning--;
            double angle=yaw*Math.PI/180;
            return new float[]{0.5f*(float)Math.Sin(angle),Face,0.5f*(float)Math.Cos(angle)};
        }
        return new float[]{0,Hold,0};
    }

    // Tells the player where the friend is. Left and right are not named
    // because the game's axis handedness has not been checked live.
    float trend=float.NaN;
    long trendAt;
    string way="";
    string Directions(Pose local){
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2],up=other.a[1]-local.a[1];
        float far=(float)Math.Sqrt(dx*dx+dz*dz);
        if(float.IsNaN(trend)){trend=far;trendAt=clock.ElapsedMilliseconds;way="";}
        else if(clock.ElapsedMilliseconds-trendAt>=1000){
            way=far<trend-0.5f?", closer":far>trend+0.5f?", farther":"";
            trend=far;trendAt=clock.ElapsedMilliseconds;
        }
        string side="";
        if(far>3){
            double yaw=local.a[4]*Math.PI/180;
            double facing=(dx*Math.Sin(yaw)+dz*Math.Cos(yaw))/far;
            side=facing>0.85?" ahead":facing>0.3?" ahead, to one side":facing>-0.3?" to one side":facing>-0.85?" behind, to one side":" behind you";
        }
        string height=Math.Abs(up)<=3?"":", "+Math.Abs(up).ToString("F0")+(up>0?" up":" down");
        return "Friend "+far.ToString("F0")+" units"+side+height+way;
    }

    public void Dispose(){socket.Close();mac.Dispose();}
}

// Turns the peer's recent positions into even steps for the companion. The same
// rules, with their reasons, are in native/src/trail.h. Change both together.
sealed class Trail {
    const int Size=8;
    const double MaxStep=0.9,Rest=0.6,Behind=0.2;
    readonly long[] at=new long[Size];
    readonly double[] px=new double[Size],pz=new double[Size];
    int count;
    double render,delay=60,period=100,last;
    long tickAt=-1;
    bool playing,moving;
    static double Length(double x,double z){return Math.Sqrt(x*x+z*z);}
    void At(double ms,out double x,out double z){
        int n=count-1;
        x=px[n];z=pz[n];
        if(count<2)return;
        double t;
        if(ms>=at[n]){
            t=Math.Min(100,ms-at[n])/(at[n]-at[n-1]);
            x+=(px[n]-px[n-1])*t;z+=(pz[n]-pz[n-1])*t;return;
        }
        int i=count-2;while(i>0 && at[i]>ms)i--;
        t=Math.Max(0,(ms-at[i])/(at[i+1]-at[i]));
        x=px[i]+(px[i+1]-px[i])*t;z=pz[i]+(pz[i+1]-pz[i])*t;
    }
    public void Clear(){count=0;playing=moving=false;last=0;tickAt=-1;}
    public void Add(long ms,float x,float z){
        if(count>0){
            double gap=ms-at[count-1];
            if(gap<=0 || gap>400 || Length(x-px[count-1],z-pz[count-1])>0.012*gap){count=0;playing=false;}
        }
        if(count==Size){for(int i=1;i<Size;i++){at[i-1]=at[i];px[i-1]=px[i];pz[i-1]=pz[i];}count--;}
        at[count]=ms;px[count]=x;pz[count]=z;count++;
    }
    public bool Step(long now,long offset,double x,double z,out float outX,out float outZ){
        outX=outZ=0;
        if(count==0)return false;
        double since=tickAt<0?100:now-tickAt;tickAt=now;
        if(since>0 && since<=400)period+=(since-period)*0.1;
        int n=count-1;
        double due=now-offset,age=due-at[n];
        delay=Math.Max(30,Math.Min(160,Math.Max(delay-1.5,age)));
        double ideal=due-delay,fromX,fromZ,toX,toZ;
        if(!playing || Math.Abs(ideal-render)>400){render=ideal-period;playing=true;}
        At(render,out fromX,out fromZ);
        double drift=ideal-render-period;
        render+=period+Math.Max(-10,Math.Min(10,drift*0.2));
        At(render,out toX,out toZ);
        double walkX=toX-fromX,walkZ=toZ-fromZ,walk=Length(walkX,walkZ),errorX=toX-x,errorZ=toZ-z,error=Length(errorX,errorZ);
        double left=Length(px[n]-x,pz[n]-z);
        bool quiet=count<2 || Length(px[n]-px[n-1],pz[n]-pz[n-1])<0.0003*(at[n]-at[n-1]);
        if(quiet && left<=(moving?0.4+0.35*last:Rest)){moving=false;last=0;return false;}
        if(!quiet && !moving && walk<0.02 && error<Rest)return false;
        double sx,sz,size;
        if(quiet && walk<0.02){
            size=Math.Min(left,Math.Max(0.1,0.4*left));
            sx=(px[n]-x)*size/left;sz=(pz[n]-z)*size/left;
        }else{
            double back=walk<0.02?0:Behind/walk;
            sx=walkX+0.4*(errorX-walkX*(1+back));sz=walkZ+0.4*(errorZ-walkZ*(1+back));
            if(sx*walkX+sz*walkZ<0 && error<0.6)sx=sz=0;
        }
        size=Length(sx,sz);
        if(!quiet && !moving && size<0.5*walk)return false;
        if(size>MaxStep){sx*=MaxStep/size;sz*=MaxStep/size;size=MaxStep;}
        moving=true;last=size;
        if(size<0.012)return false;
        outX=(float)sx;outZ=(float)sz;
        return true;
    }
}
