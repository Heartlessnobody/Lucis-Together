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
    readonly UdpClient socket;
    IPEndPoint endpoint;
    readonly HMACSHA256 mac;
    readonly Guid nonce=Guid.NewGuid();
    Guid remote;
    readonly bool client;
    int received, sent;
    long last=-10000;
    readonly Stopwatch clock=Stopwatch.StartNew();
    public int count, rejected;
    public Pose other;
    public bool connected {get{return other!=null && clock.ElapsedMilliseconds-last<400;}}
    public static bool Private(IPAddress ip){
        byte[] a=ip.GetAddressBytes();
        return a.Length==4 && (ip.Equals(IPAddress.Loopback)||a[0]==10||a[0]==192&&a[1]==168||
            a[0]==172&&a[1]>=16&&a[1]<=31||a[0]==100&&a[1]>=64&&a[1]<=127);
    }
    public PartyLink(bool client,string peer,string key){
        this.client=client;
        var address=IPAddress.Parse(peer);
        if(!Private(address))throw new Exception("Select a private IPv4 address.");
        var secret=Convert.FromBase64String(key);
        if(secret.Length!=16)throw new Exception("Invalid invite.");
        mac=new HMACSHA256(secret);
        socket=new UdpClient(AddressFamily.InterNetwork);
        socket.ExclusiveAddressUse=true;
        try{
            if(client){
                endpoint=new IPEndPoint(address,41771);
                socket.Connect(endpoint);
            }else socket.Client.Bind(new IPEndPoint(address,41771));
        }catch{socket.Close();mac.Dispose();throw;}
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
            if(echo!=nonce || ack<1 || ack>sent || sent-ack>4)return false;
                        long now=clock.ElapsedMilliseconds;
            if(!connected && count>0){resumes++;ForgetMotion();}
            ackMs=(int)Math.Min(9999,now-stamp[ack%stamp.Length]);
            q.battle=battle;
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
    // Observe the sender's height relative to its takeoff point. Flat terrain
    // offsets between the two saves must never look like a jump.
    float floor, replicaFloor, lastYaw=float.NaN;
    int observed, grounded, still;
    long lastSample, takeoff=-1;
    bool tracking;
    public int ackMs=-1, resumes;
    public string gait="Idle";
    readonly long[] stamp=new long[16];
    public const int Face=999997, Hold=999998;
    public static bool Vertical(float id){return id>=1.5f && id<=2.5f;}
    void ForgetMotion(){
        lastYaw=float.NaN;tracking=false;takeoff=-1;still=grounded=0;gait="Idle";
    }
    public float[] Move(Pose local,Pose replica,int seq,float[] prior){
        if(!connected || local.battle || other.battle){ForgetMotion();return null;}
        float x=other.a[0]-replica.a[0],z=other.a[2]-replica.a[2];
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2];
        if(dx*dx+dz*dz>225 || x*x+z*z>144 || Math.Abs(other.a[1]-local.a[1])>3 ||
           Math.Abs(other.a[1]-replica.a[1])>2.8f){ForgetMotion();return null;}
        if(prior!=null && prior[1]>0 && prior[1]<Face){x-=prior[0];z-=prior[2];}
        float distance=(float)Math.Sqrt(x*x+z*z);
        float scale=distance<0.085f?0:Math.Min(1,0.9f/distance);
        float y=other.a[1];
        if(!tracking || other.ms-lastSample>400 || other.ms<lastSample){
            ForgetMotion();tracking=true;floor=y;lastSample=other.ms;observed=other.seq;
        }
        if(observed!=other.seq){
            if(takeoff<0){
                if(grounded>=2 && y-floor>0.16f && y-floor<1.15f && other.ms-lastSample<=250){
                    takeoff=other.ms;replicaFloor=replica.a[1];
                }else{grounded=Math.Abs(y-floor)<0.09f?grounded+1:0;floor=y;}
            }
            observed=other.seq;lastSample=other.ms;
        }
        if(takeoff>=0){
            long elapsed=other.ms-takeoff;
            float rise=elapsed>1300?0:Math.Max(0,Math.Min(2.1f,y-floor));
            float dy=replicaFloor+rise-replica.a[1];
            if(prior!=null && Vertical(prior[1]))dy-=prior[1]-2;
            if(elapsed>1900 || (rise<0.07f && Math.Abs(dy)<0.07f)){
                takeoff=-1;grounded=0;floor=y;
            }else if(Math.Abs(dy)>0.035f){
                gait="Air";still=0;lastYaw=float.NaN;
                return new float[]{x*scale,2+Math.Max(-0.5f,Math.Min(0.5f,dy)),z*scale};
            }
        }
        if(scale!=0){
            still=0;lastYaw=float.NaN;gait=distance>0.55f?"Fast":"Moving";
            return new float[]{x*scale,10+seq%990000,z*scale};
        }
        gait="Idle";
        float yaw=Pose.Wrap(other.a[4]);
        if(++still>=3 && (float.IsNaN(lastYaw) || Math.Abs(Pose.Wrap(yaw-lastYaw))>=6)){
            lastYaw=yaw;
            double angle=yaw*Math.PI/180;
            return new float[]{0.5f*(float)Math.Sin(angle),Face,0.5f*(float)Math.Cos(angle)};
        }
        return new float[]{0,Hold,0};
    }

    public void Dispose(){socket.Close();mac.Dispose();}
}



