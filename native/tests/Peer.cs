// Runs the shipped 1.9.1 C# link next to the DLL.
//   trace             replay stdin through PartyLink.Move for comparison with rules.exe
//   join|host KEY SEC walk a small circle as the other player over 127.0.0.1
using System;
using System.Diagnostics;
using System.Globalization;
using System.Reflection;
using System.Threading;
static class Peer {
    static int Main(string[] args){
        Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
        if(args[0]=="trace")return Trace();
        bool join=args[0]=="join";
        using(var link=new PartyLink(join,"127.0.0.1",args[1])){
            var t=Stopwatch.StartNew();int live=0,n=0;
            while(t.ElapsedMilliseconds<int.Parse(args[2])*1000){
                double a=n++*0.02;
                var own=new Pose{ms=t.ElapsedMilliseconds,a=new float[]{101+(float)Math.Sin(a),73,200+(float)Math.Cos(a),0,0,0}};
                link.Exchange(own);if(link.connected)live++;
                Thread.Sleep(100);
            }
            Console.WriteLine("PEER sent="+n+" received="+link.count+" live="+live+" rejected="+link.rejected+
                (link.other==null?"":" last="+link.other.a[0].ToString("F2")+","+link.other.a[2].ToString("F2")));
            return link.count>n/2?0:1;
        }
    }
    static int Trace(){
        using(var link=new PartyLink(true,"127.0.0.1",Convert.ToBase64String(new byte[16]))){
            var last=typeof(PartyLink).GetField("last",BindingFlags.NonPublic|BindingFlags.Instance);
            float[] prior=null;int n=0;string row;
            while((row=Console.ReadLine())!=null){
                var f=row.Split(' ');Func<int,float> v=i=>(float)double.Parse(f[i]);
                link.other=new Pose{ms=long.Parse(f[0]),seq=int.Parse(f[1]),battle=f[2]!="0",a=new[]{v(3),v(4),v(5),v(6),v(7),v(8)}};
                last.SetValue(link,1L<<40); // always fresh
                prior=link.Move(new Pose{a=new[]{v(9),v(10),v(11),0,0,0}},new Pose{a=new[]{v(12),v(13),v(14),0,0,0}},++n,prior);
                Console.WriteLine(prior==null?"none":prior[0].ToString("F5")+" "+prior[1].ToString("F5")+" "+prior[2].ToString("F5")+" "+link.gait);
            }
            return 0;
        }
    }
}
