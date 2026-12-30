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
            w.Write(0x3831544c);w.Write(client);w.Write(remote.ToByteArray());w.Write(received);
            w.Write(own.Packet(nonce));
            w.Write(mac.ComputeHash(stream.ToArray()));return stream.ToArray();
        }
    }
    bool Receive(byte[] b){
        if(b.Length!=113)return false;
        var h=mac.ComputeHash(b,0,81);int mismatch=0;
        for(int i=0;i<32;i++)mismatch|=h[i]^b[81+i];
        if(mismatch!=0)return false;
        using(var r=new BinaryReader(new MemoryStream(b))){
            if(r.ReadInt32()!=0x3831544c || r.ReadBoolean()==client)return false;
            Guid echo=new Guid(r.ReadBytes(16));int ack=r.ReadInt32();
            byte[] data=r.ReadBytes(56);
            var id=new byte[16];Buffer.BlockCopy(data,4,id,0,16);Guid source=new Guid(id);
            var q=Pose.Decode(data,source);
            if(q==null || source==Guid.Empty)return false;
            if(source!=remote){
                if(connected)return false;
                remote=source;received=0;other=null;
            }
            if(q.seq<=received)return false;
            received=q.seq;
            if(echo!=nonce || ack<1 || ack>sent || sent-ack>4)return false;
            other=q;last=clock.ElapsedMilliseconds;count++;return true;
        }
    }
    public void Reset(){other=null;sent+=8;}
    public void Exchange(Pose own){
        own.seq=++sent;
        byte[] b=Packet(own);
        try{
            if(client)socket.Send(b,b.Length);else if(endpoint!=null)socket.Send(b,b.Length,endpoint);
            for(int i=0;i<64 && socket.Available>0;i++){
                IPEndPoint from=null;
                                byte[] data=socket.Receive(ref from);
                if(!Private(from.Address) || (!client && connected && !from.Equals(endpoint))){rejected++;continue;}
                int before=received;
                if(!Receive(data))rejected++;
                if(!client && received!=before)endpoint=from;
            }
        }catch(SocketException e){if(e.SocketErrorCode!=SocketError.ConnectionReset)throw;}
    }
    public float[] Move(Pose local,Pose replica,int seq,float[] prior){
        if(!connected || seq>=999998)return null;
        float x=other.a[0]-replica.a[0],z=other.a[2]-replica.a[2];
        float dx=other.a[0]-local.a[0],dz=other.a[2]-local.a[2];
        if(dx*dx+dz*dz>225 || x*x+z*z>144 || Math.Abs(other.a[1]-local.a[1])>2 || Math.Abs(other.a[1]-replica.a[1])>1.5f)return null;
        // The previous tick is just starting in the game when we observe the actor.
        if(prior!=null && prior[1]>0){x-=prior[0];z-=prior[2];}
        float distance=(float)Math.Sqrt(x*x+z*z);
        float scale=distance<0.085f?0:Math.Min(1,0.55f/distance);
        return new float[]{x*scale,scale==0?999998:seq,z*scale};
    }
    public void Dispose(){socket.Close();mac.Dispose();}
}

