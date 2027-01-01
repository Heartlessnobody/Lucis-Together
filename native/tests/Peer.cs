// Runs the overlay's C# link next to the DLL.
//   trace             replay stdin through PartyLink.Move for comparison with rules.exe
//   join|host KEY SEC walk a small circle as the other player over 127.0.0.1
//   live join|host INVITE [SECONDS]   SECONDS: stand still that much longer first. Scripted player for a live check: stand, walk, turn on the spot, three jumps
using System;
using System.Diagnostics;
using System.Globalization;
using System.Reflection;
using System.Threading;
static class Peer {
    static int Main(string[] args){
        Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
        if(args[0]=="trace" || args[0]=="place")return Trace(args[0]=="place");
        if(args[0]=="live")return Live(args[1]=="join",args[2],args.Length>3?int.Parse(args[3]):0);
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
    static int Live(bool join,string invite,int wait){
        var part=invite.Trim().Split('-');
        using(var link=new PartyLink(join,part[1],part[2])){
            var t=Stopwatch.StartNew();long linked=-1;float[] home=null;string step="";
            float ground=0,top=0,lastX=0,lastZ=0;int seen=0,rises=0; // jumps of the player in the game
            var own=new Pose();
            while(t.ElapsedMilliseconds<900000 && (linked<0 || t.ElapsedMilliseconds-linked<48000+wait*1000)){
                // Start two units beside wherever the other player stands.
                if(linked<0 && link.connected && link.other.a[0]!=0){
                    linked=t.ElapsedMilliseconds;home=new float[]{link.other.a[0]+2,link.other.a[1],link.other.a[2]};
                }
                if(home!=null){
                    double s=(t.ElapsedMilliseconds-linked)/1000.0-wait;string now;
                    float x=0,y=0,yaw=0;
                    if(s<8)now="stand";
                    else if(s<18){now="walk 4 units out and back";x=(float)(s<13?(s-8)*0.8:(18-s)*0.8);yaw=s<13?90:-90;}
                    else if(s<30){now="turn on the spot, 90 degrees every 3 s";yaw=Pose.Wrap(90*(float)Math.Floor((s-18)/3));}
                    else if(s<42){now="jump every 4 s";double j=(s-30)%4-1;if(j>0 && j<0.8)y=(float)(1.05*Math.Sin(j/0.8*Math.PI));}
                    else now="stand";
                    if(now!=step){step=now;Console.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff")+" "+now);}
                    own.a=new float[]{home[0]+x,home[1]+y,home[2],0,yaw,0};
                }
                if(link.connected && link.count!=seen){
                    var o=link.other.a;bool still=seen>0 && Math.Abs(o[0]-lastX)+Math.Abs(o[2]-lastZ)<0.1;seen=link.count;lastX=o[0];lastZ=o[2];
                    if(still && o[1]-ground>0.1){rises++;top=Math.Max(top,o[1]-ground);}
                    else {
                        if(still && rises>0)Console.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff")+" SEEN the player rise "+top.ToString("F2")+" units and land, "+rises+" updates in the air");
                        ground=o[1];top=0;rises=0;
                    }
                }
                own.ms=t.ElapsedMilliseconds;link.Exchange(own);Thread.Sleep(100);
            }
            Console.WriteLine(DateTime.Now.ToString("HH:mm:ss.fff")+(linked<0?" NEVER LINKED":" PEER DONE")+" received="+link.count+" rejected="+link.rejected+" reconnects="+link.resumes);
            return linked<0?1:0;
        }
    }
    sealed class FixedClock:LinkClock{public long at;public override long ElapsedMilliseconds{get{return at;}}}
    sealed class NoWire:LinkWire{public override int Available{get{return 0;}}public override void Close(){}}
    static int Trace(bool place){
        var clock=new FixedClock();
        using(var link=new PartyLink(true,"127.0.0.1",Convert.ToBase64String(new byte[16]),new NoWire(),clock)){
            link.canPlace=place;
            var hidden=BindingFlags.NonPublic|BindingFlags.Instance;
            var last=typeof(PartyLink).GetField("last",hidden);
            Action forget=()=>typeof(PartyLink).GetMethod("ForgetMotion",hidden).Invoke(link,null);
            float[] prior=null;int n=0;string row;
            while((row=Console.ReadLine())!=null){
                var f=row.Split(' ');Func<int,float> v=i=>(float)double.Parse(f[i]);
                clock.at=long.Parse(f[0]);
                if(f[1]=="2"){link.other=null;forget();}
                if(f[1]=="1"){ // the accepted-packet half of PartyLink.Receive
                    var q=new Pose{ms=long.Parse(f[2]),seq=int.Parse(f[3]),battle=f[4]!="0",a=new[]{v(5),v(6),v(7),v(8),v(9),v(10)}};
                    if(!link.connected && n>0 && !link.holding)forget();
                    typeof(PartyLink).GetMethod("Track",hidden).Invoke(link,new object[]{q,clock.at});
                    link.other=q;last.SetValue(link,clock.at);
                }
                prior=link.Move(new Pose{battle=f[15]!="0",a=new[]{v(11),v(12),v(13),0,v(14),0}},new Pose{a=new[]{v(16),v(17),v(18),0,0,0}},++n,prior);
                Console.WriteLine(prior==null?"none "+link.away:((double)prior[0]).ToString("F5")+" "+((double)prior[1]).ToString("F5")+" "+((double)prior[2]).ToString("F5")+" "+link.gait);
            }
            return 0;
        }
    }
}
