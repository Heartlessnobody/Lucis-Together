using System.Diagnostics;
using System.Net;
using System.Net.Sockets;

// The only two things PartyLink needs from the machine: datagrams and a clock.
// tests/NetSim.cs replaces both to replay delay, loss and outages exactly.
class LinkClock {
    readonly Stopwatch watch=Stopwatch.StartNew();
    public virtual long ElapsedMilliseconds {get{return watch.ElapsedMilliseconds;}}
}
class LinkWire {
    readonly UdpClient udp;
    protected LinkWire(){}
    public LinkWire(bool client,IPEndPoint address){
        udp=new UdpClient(AddressFamily.InterNetwork);
        udp.ExclusiveAddressUse=true;
        try{
            if(client)udp.Connect(address);else udp.Client.Bind(address);
        }catch{udp.Close();throw;}
    }
    public virtual int Available {get{return udp.Available;}}
    public virtual int Send(byte[] b,int size){return udp.Send(b,size);}
    public virtual int Send(byte[] b,int size,IPEndPoint to){return udp.Send(b,size,to);}
    public virtual byte[] Receive(ref IPEndPoint from){return udp.Receive(ref from);}
    public virtual void Close(){udp.Close();}
}
