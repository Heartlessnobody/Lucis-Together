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
    public static bool Vertical(float id){return id>=1.5f && id<=2.5f;}
    // The script ends each turn after 0.098 s, which moves the companion only part
    // of the way. Repeat it for this many updates after the peer's yaw changes.
    public const int Turn=20;
    float lastYaw=float.NaN;
    int still, turning;

    // Peer motion. The two updates rarely line up, so some of ours see no new pose
    // and some see two. Carrying the last velocity over that age keeps steps even.
    // It covers time since the pose was due, never the network delay itself.
    float vx, vz;
    long offset=long.MaxValue;
    void Track(Pose q,long now){
        long gap=other==null?0:q.ms-other.ms;
        vx=vz=0;
        if(gap>0 && gap<=400){
            float x=(q.a[0]-other.a[0])*1000/gap,z=(q.a[2]-other.a[2])*1000/gap;
            if(x*x+z*z<=144){vx=x;vz=z;}
        }
        // Smallest receive minus send time seen lately. It rises slowly to follow
        // clock drift and starts again if the peer's clock restarts.
        long seen=now-q.ms;
        offset=offset==long.MaxValue || seen-offset>2000?seen:Math.Min(offset+1,seen);
        WatchHeight(q,gap);
    }
    float Age(){
        return Math.Max(0,Math.Min(200,clock.ElapsedMilliseconds-other.ms-offset))/1000f;
    }

    // Jumps. Heights are relative to each side's own takeoff point, so terrain
    // offsets between two saves never look like a jump. Slopes and stairs rise
    // in proportion to ground covered. A jump rises faster than that.
    float floor, replicaFloor;
    int grounded;
    long takeoff=-1;
    bool rising, landing;
    void WatchHeight(Pose q,long gap){
        float y=q.a[1];
        if(gap<=0 || gap>400){
            // Height history is broken. A jump in progress is over by now or
            // ends on its own time limit.
            if(takeoff<0){floor=y;grounded=0;rising=false;}
            return;
        }
        if(takeoff>=0)return;
        float dx=q.a[0]-other.a[0],dz=q.a[2]-other.a[2],dy=y-other.a[1];
        float run=(float)Math.Sqrt(dx*dx+dz*dz);
        bool climb=dy>0.03f*gap/100 && dy>0.5f*run;
        if(!climb){grounded++;rising=false;return;}
        // The first airborne sample can land just after takeoff and barely rise.
        if(!rising)floor=other.a[1];
        rising=true;
        if(grounded>=2 && y-floor>0.16f && y-floor<1.6f){takeoff=other.ms;landing=false;starting=true;}
    }
    bool starting;
    void ForgetMotion(){
        lastYaw=float.NaN;still=0;gait="Idle";
        vx=vz=0;
        if(takeoff>=0 && !starting)landing=true;
        takeoff=-1;grounded=0;rising=starting=false;
    }
    // Null releases the companion to the party AI.
    float[] Release(){ForgetMotion();landing=paired=false;return null;}
    // Only a companion already following the peer is worth holding through a gap.
    bool paired;
    static float[] Lift(float x,float dy,float z){
        return new float[]{x,2+Math.Max(-0.5f,Math.Min(0.5f,dy)),z};
    }
    // A companion left above its takeoff point is lowered before anything else.
    float[] Lower(Pose replica,float[] prior,float x,float z){
        float dy=replicaFloor-replica.a[1];
        if(prior!=null && Vertical(prior[1]))dy-=prior[1]-2;
        if(dy>-0.035f || dy<-2.5f){landing=false;return null;}
        gait="Air";still=0;lastYaw=float.NaN;
        return Lift(x,dy,z);
    }
    public float[] Move(Pose local,Pose replica,int seq,float[] prior){
        away="";
        if(local.battle)return Release();
        if(holding && paired && !other.battle){
            if(takeoff>=0 && !starting){landing=true;takeoff=-1;}
            gait="Holding";still=0;lastYaw=float.NaN;
            return (landing?Lower(replica,prior,0,0):null)??new float[]{0,Hold,0};
        }
        if(!connected || other.battle)return Release();
        float x=other.a[0]-replica.a[0],z=other.a[2]-replica.a[2];
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2];
        if(dx*dx+dz*dz>225 || x*x+z*z>144 || Math.Abs(other.a[1]-local.a[1])>3 ||
           Math.Abs(other.a[1]-replica.a[1])>2.8f){away=Directions(local,replica);return Release();}
        trend=float.NaN;paired=true;
        float age=Age()*0.4f; // Full age overshoots when the peer stops.
        x+=vx*age;z+=vz*age;
        if(prior!=null && prior[1]>0 && prior[1]<Face){x-=prior[0];z-=prior[2];}
        float distance=(float)Math.Sqrt(x*x+z*z);
        float scale=distance<0.085f?0:Math.Min(1,0.9f/distance);
        if(takeoff>=0){
            if(starting){replicaFloor=replica.a[1];starting=false;}
            long elapsed=other.ms-takeoff;
            float rise=Math.Max(0,Math.Min(2.1f,other.a[1]-floor));
            float dy=replicaFloor+rise-replica.a[1];
            if(prior!=null && Vertical(prior[1]))dy-=prior[1]-2;
            if(elapsed>1300 || (rise<0.07f && Math.Abs(dy)<0.07f)){
                takeoff=-1;grounded=0;rising=false;landing=true;
            }else if(Math.Abs(dy)>0.035f){
                gait="Air";still=0;lastYaw=float.NaN;
                return Lift(x*scale,dy,z*scale);
            }
        }
        if(landing){
            var down=Lower(replica,prior,x*scale,z*scale);
            if(down!=null)return down;
        }
        if(scale!=0){
            still=0;lastYaw=float.NaN;gait=distance>0.55f?"Fast":"Moving";
            return new float[]{x*scale,10+seq%990000,z*scale};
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

    // Tells the player how to get back in range. Left and right are not named
    // because the game's axis handedness has not been checked live.
    float trend=float.NaN;
    long trendAt;
    string way="";
    string Directions(Pose local,Pose replica){
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2],up=other.a[1]-local.a[1];
        float far=(float)Math.Sqrt(dx*dx+dz*dz);
        if(far>3000)return "Different areas. Load matching saves";
        if(far<=15 && Math.Abs(up)<=3)return "Friend is near. Bring your companion closer";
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
