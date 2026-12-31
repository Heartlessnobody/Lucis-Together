using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using System.Net;

// Two complete players on one simulated clock, joined by a bad network.
// PartyLink, Pilot and Pose are the shipping code. The game script, the walking
// companion and the network are models, so a pass here is not a live test.
static class NetSim {
    sealed class Time:LinkClock {
        public long now,offset;
        public override long ElapsedMilliseconds {get{return now+offset;}}
    }
    sealed class Net {
        public string name;
        public int delay,jitter;           // one way, milliseconds
        public double loss,repeat;         // chance per packet
        public int outAt=-1,outFor;        // full outage, both directions
        public int restartAt=-1;           // the joining overlay closes and opens again
        public double burst;               // chance that a loss run of 3 to 6 packets starts
    }
    sealed class Wire:LinkWire {
        readonly Net net; readonly Random random; readonly Time time;
        readonly IPEndPoint self;
        readonly List<KeyValuePair<double,byte[]>> queue=new List<KeyValuePair<double,byte[]>>();
        public Wire other; int run;
        public Wire(Net n,Time t,int seed,int port){net=n;time=t;random=new Random(seed);self=new IPEndPoint(IPAddress.Loopback,port);}
        public override int Send(byte[] b,int size){
            if(net.outAt>=0 && time.now>=net.outAt && time.now<net.outAt+net.outFor)return size;
            if(run>0){run--;return size;}
            if(random.NextDouble()<net.burst){run=random.Next(2,6);return size;}
            if(random.NextDouble()<net.loss)return size;
            int copies=random.NextDouble()<net.repeat?2:1;
            while(copies-->0)other.queue.Add(new KeyValuePair<double,byte[]>(time.now+net.delay+random.NextDouble()*net.jitter,(byte[])b.Clone()));
            return size;
        }
        public override int Send(byte[] b,int size,IPEndPoint to){return Send(b,size);}
        int Next(){
            int best=-1;
            for(int i=0;i<queue.Count;i++)if(queue[i].Key<=time.now && (best<0 || queue[i].Key<queue[best].Key))best=i;
            return best;
        }
        public override int Available {get{int i=Next();return i<0?0:queue[i].Value.Length;}}
        public override byte[] Receive(ref IPEndPoint from){
            int i=Next();byte[] b=queue[i].Value;queue.RemoveAt(i);from=other.self;return b;
        }
        public override void Close(){}
    }
    // A scripted player. Speed is in game units per second.
    delegate void Path(double t,Pose p);
    static double Leg(double t,double from,double to,double speed){return Math.Max(0,Math.Min(t,to)-from)*speed;}
    static void Walk(double t,Pose p){
        // Stand, walk, sprint, stop, run back, stand and turn.
        double d=Leg(t,4,10,2.2)+Leg(t,10,18,7.5)-Leg(t,22,34,5.5);
        p.a[0]=(float)(d*0.8);p.a[2]=(float)(d*0.6);
        p.a[4]=t<22?53.13f:t<38?-126.87f:90;
    }
    // Walks and runs in a straight line, with a stop after each: the speeds that used to stutter.
    static readonly double[] paces={0.8,1.5,3,5.5};
    static double Pace(double t){int i=(int)Math.Floor((t-4)/10);double u=(t-4)-10*i;return i<0 || i>=4 || u>=6?0:paces[i];}
    static void Stroll(double t,Pose p){
        double d=0;for(int i=0;i<4;i++)d+=(i%2==0?1:-1)*Leg(t,4+10*i,10+10*i,paces[i]);
        p.a[0]=(float)(d*0.8);p.a[2]=(float)(d*0.6);p.a[4]=t<14||t>=24&&t<34?53.13f:-126.87f;
    }
    static void Hop(double t,Pose p){
        Walk(Math.Min(t,4),p);
        for(double s=6;s<36;s+=4){double u=(t-s)/0.8;if(u>0 && u<1)p.a[1]=(float)(4*1.3*u*(1-u));}
    }
    static void Hill(double t,Pose p){
        // Run up and down a 14 degree slope with no jumping at all.
        double d=Leg(t,4,12,5.5)-Leg(t,16,24,5.5);
        p.a[2]=(float)d;p.a[1]=(float)(d*0.25);p.a[4]=t<14?0:180;
    }
    sealed class Player {
        public PartyLink link; public Pilot pilot; public Wire wire;
        public Path path; public double side;
        public Pose me=new Pose(),puppet=new Pose();
        public float[] inbox; float[] moving;
        Random random; public double next; int seq;
        public int ticks,active,released,releases,air,sprint,stalls,back,hops,followed; long jumpWindow; double peak;public double highest; bool held,pushed;double climb;
        public double uneven;public int even,halts,shuffles;static readonly double[] Slide={.045,.067,.065,.061,.055,.047,.038,.028,.017};double[] glide={0,0};int gliding; long looseUntil;
        public double linkedAt=-1;
        public void Place(double t){Array.Clear(me.a,0,6);path(t,me);me.a[0]+=(float)side;}
        public void Tick(long now,Player peer,Random r){
            random=r;Place(now/1000.0);
            // The previous command has finished. The game now consumes the inbox.
            // Heights follow the game: a vertical command sets a speed 1.8 times its
            // size, consecutive ones add up, and gravity takes 0.1 off per update.
            // This matches a recorded FFXV run to within 0.07 units.
            if(slope){if(moving!=null)puppet.a[1]+=moving[1];}
            else{
                bool push=moving!=null && moving[1]!=0;
                if(push)climb=1.8*moving[1]+(pushed && climb*moving[1]>0?climb:0);
                pushed=push;
                puppet.a[1]+=(float)(climb-0.05);climb-=0.1;
                if(puppet.a[1]<=0){puppet.a[1]=0;climb=0;}
            }
            // Every move ends in a stopping animation that carries the companion on by
            // 0.41 to 0.58 units over nine updates, as recorded in the game.
            double[] went={0,0};
            if(moving!=null){
                went[0]=moving[0];went[1]=moving[2];
                double size=Math.Sqrt(went[0]*went[0]+went[1]*went[1]);
                gliding=size>0?1:0;glide[0]=went[0];glide[1]=went[1];
            }else{
                if(gliding>0 && gliding<10){
                    double size=Math.Sqrt(glide[0]*glide[0]+glide[1]*glide[1]),f=Slide[gliding-1]*(0.4+0.35*size)/0.423/size;went[0]=glide[0]*f;went[1]=glide[1]*f;gliding++;
                }
            }
            puppet.a[0]+=(float)went[0];puppet.a[2]+=(float)went[1];moving=null;
            if(path==Stroll){
                // Judged against the peer's own pace, once it has walked for a second.
                double at=now/1000.0,along=went[0]*0.8+went[1]*0.6,want=Pace(at);int leg=(int)Math.Floor((at-4)/10);double into=(at-4)-10*leg,way=leg%2==0?1:-1;
                if(want>0 && into>1){even++;uneven+=Math.Abs(along*way-want*0.1)/(want*0.1);if(along*way<want*0.03)halts++;}
                if(leg>=0 && leg<4 && into>6 && into<9.5 && along*way<-0.02 && now>looseUntil)shuffles++;
            }
            var echo=inbox??new float[]{0,-4567123,0};inbox=null;
            var seen=new Pose{ms=now,seq=++seq,a=(float[])puppet.a.Clone()};
            var own=new Pose{ms=now,battle=me.battle,a=(float[])me.a.Clone()};
            bool control=echo[1]>0;
            if(control){
                if(PartyLink.Vertical(echo[1]))moving=new float[]{echo[0],echo[1]-2,echo[2]};
                // Ground moves follow the terrain, which is flat or the peer's own slope.
                else if(echo[1]<PartyLink.Face)moving=new float[]{echo[0],0,echo[2]};
            }else{
                // Released companions walk back to the local player.
                looseUntil=now+2500; // with the glide after it
                float x=me.a[0]-puppet.a[0],z=me.a[2]-puppet.a[2];
                float gap=(float)Math.Sqrt(x*x+z*z);
                if(gap>2)moving=new float[]{x/gap*0.3f,0,z/gap*0.3f};
            }
            if(slope && moving!=null && !PartyLink.Vertical(echo[1]))moving[1]=(puppet.a[2]+moving[2])*0.25f-puppet.a[1];
            // Smoothness while the peer runs in a straight line at a fixed speed.
            double t=now/1000.0;
            if(control && t>11.5 && t<17.5 && peer.me.a[2]>8 && !slope){
                sprint++;double step=moving==null?0:moving[0]*0.8+moving[2]*0.6;
                if(step<0.2)stalls++;
            }
            if(control && !slope && moving!=null && t>10 && t<20 && moving[0]*0.8+moving[2]*0.6<-0.15)back++;
            peak=Math.Max(peak,puppet.a[1]);
            if(now/4000>jumpWindow){if(jumpWindow>=2 && jumpWindow<9){hops++;if(peak>0.6)followed++;}jumpWindow=now/4000;highest=Math.Max(highest,peak);peak=0;}
            var d=pilot.Step(own,seen,echo[0],echo[1],echo[2]);
            if(d!=null && PartyLink.Vertical(d[1]))air++;
            if(linkedAt<0 && link.connected)linkedAt=now;
            d=pilot.Prepare(d,seq,false);
            if(d!=null){inbox=d;pilot.Sent(d,true);}
            if(linkedAt>=0 && now>linkedAt+1500){
                ticks++;if(control)active++;else{released++;if(held)releases++;}
                held=control;
            }
            next=now+100+random.Next(0,12);
        }
        public bool slope;
        public double Error(Player peer){
            double x=peer.me.a[0]-puppet.a[0],z=peer.me.a[2]-puppet.a[2];
            return Math.Sqrt(x*x+z*z);
        }
    }
    sealed class Result {
        public double linked,first,p50,p95,max,control,still,height,highest;
        public double uneven;public int even,halts,shuffles;
        public int releases,air,resumes,sprint,stalls,back,hops,followed;
    }
    static Result Run(Net net,Path path,int seed,bool slope=false){
        var ta=new Time();var tb=new Time{offset=7654321}; // Peers never share a clock.
        var key=Convert.ToBase64String(new byte[]{1,2,3,4,5,6,7,8,9,10,11,12,13,14,15,16});
        var a=new Player{path=path,slope=slope,side=0};
        var b=new Player{path=path,slope=slope,side=3};
        a.wire=new Wire(net,ta,seed*2+1,1);b.wire=new Wire(net,tb,seed*2+2,2);a.wire.other=b.wire;b.wire.other=a.wire;
        a.link=new PartyLink(false,"127.0.0.1",key,a.wire,ta);b.link=new PartyLink(true,"127.0.0.1",key,b.wire,tb);
        a.pilot=new Pilot(a.link);b.pilot=new Pilot(b.link);
        a.Place(0);b.Place(0);a.puppet.a=(float[])b.me.a.Clone();b.puppet.a=(float[])a.me.a.Clone();
        var random=new Random(seed);b.next=random.Next(0,100);
        var errors=new List<double>();var result=new Result();double tall=0;
        const int end=44000;int measured=0,linkedTicks=0;
        for(long now=0;now<end;now++){
            ta.now=tb.now=now;
            if(now==net.restartAt){
                b.link.Dispose();b.link=new PartyLink(true,"127.0.0.1",key,b.wire,tb);b.pilot=new Pilot(b.link);b.inbox=null;
            }
            if(now>=a.next)a.Tick(now,b,random);
            if(now>=b.next)b.Tick(now,a,random);
            if(now%50!=0)continue;
            if(result.first==0 && a.link.connected && b.link.connected)result.first=now;
            if(result.first==0 || now<result.first+1500)continue;
            measured++;if(a.link.connected)linkedTicks++;if(b.link.connected)linkedTicks++;
            foreach(var pair in new[]{new[]{a,b},new[]{b,a}}){
                errors.Add(pair[0].Error(pair[1]));
                tall=Math.Max(tall,Math.Abs(pair[0].puppet.a[1]-pair[1].me.a[1]));
            }
        }
        errors.Sort();
        if(errors.Count>0){
            result.p50=errors[errors.Count/2];result.p95=errors[errors.Count*95/100];result.max=errors[errors.Count-1];
            result.linked=100.0*linkedTicks/(2*measured);
            result.control=100.0*(a.active+b.active)/Math.Max(1,a.ticks+b.ticks);
        }else result.max=result.p95=result.p50=999;
        result.releases=a.releases+b.releases;result.air=a.air+b.air;result.resumes=a.link.resumes+b.link.resumes;
        result.sprint=a.sprint+b.sprint;result.stalls=a.stalls+b.stalls;result.back=a.back+b.back;result.hops=a.hops+b.hops;result.followed=a.followed+b.followed;
        result.uneven=a.uneven+b.uneven;result.even=a.even+b.even;result.halts=a.halts+b.halts;result.shuffles=a.shuffles+b.shuffles;
        result.still=Math.Max(a.Error(b),b.Error(a));
        result.highest=Math.Max(a.highest,b.highest);
        result.height=Math.Max(Math.Abs(a.puppet.a[1]-b.me.a[1]),Math.Abs(b.puppet.a[1]-a.me.a[1]));
        a.link.Dispose();b.link.Dispose();
        return result;
    }
    static Result Average(Net net,Path path,int runs,bool slope){
        var sum=new Result();
        for(int i=1;i<=runs;i++){
            var r=Run(net,path,i*7919,slope);
            sum.linked+=r.linked/runs;sum.control+=r.control/runs;sum.p50+=r.p50/runs;sum.p95+=r.p95/runs;
            sum.max=Math.Max(sum.max,r.max);sum.first=Math.Max(sum.first,r.first==0?99999:r.first);
            sum.still=Math.Max(sum.still,r.still);sum.height=Math.Max(sum.height,r.height);sum.highest=Math.Max(sum.highest,r.highest);
            sum.releases+=r.releases;sum.air+=r.air;sum.resumes+=r.resumes;
            sum.uneven+=r.uneven;sum.even+=r.even;sum.halts+=r.halts;sum.shuffles+=r.shuffles;
            sum.sprint+=r.sprint;sum.stalls+=r.stalls;sum.back+=r.back;sum.hops+=r.hops;sum.followed+=r.followed;
        }
        return sum;
    }
    static int failures;
    static void Expect(bool ok,string what){if(!ok){failures++;Console.WriteLine("  FAIL "+what);}}
    static int Main(string[] args){
        System.Threading.Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
        bool report=args.Length>0 && args[0]=="--report";
        const int runs=10;
        var nets=new[]{
            new Net{name="LAN",delay=1,jitter=3},
            new Net{name="Wi-Fi, 3% loss",delay=4,jitter=30,loss=0.03,repeat=0.01},
            new Net{name="VPN 40 ms, 2% loss",delay=40,jitter=15,loss=0.02},
            new Net{name="VPN 90 ms, 5% loss",delay=90,jitter=40,loss=0.05,repeat=0.02},
            new Net{name="VPN 160 ms, 2% loss",delay=160,jitter=30,loss=0.02},
            new Net{name="Loss bursts",delay=20,jitter=10,burst=0.03},
            new Net{name="25% loss",delay=20,jitter=20,loss=0.25},
            new Net{name="1 s outage",delay=20,jitter=10,outAt=13000,outFor=1000},
            new Net{name="6 s outage",delay=20,jitter=10,outAt=13000,outFor=6000},
            new Net{name="Joiner restarts",delay=20,jitter=10,restartAt=13000},
        };
        Console.WriteLine("{0,-21}{1,-6}{2,8}{3,9}{4,9}{5,7}{6,7}{7,7}{8,7}{9,7}{10,7}","network","path","first ms","linked %","control%","drops","p50","p95","max","end","height");
        foreach(var net in nets)foreach(var path in new Path[]{Walk,Hop,Hill,Stroll}){
            bool slope=path==Hill;
            var r=Average(net,path,runs,slope);
            string name=path.Method.Name;
            Console.WriteLine("{0,-21}{1,-6}{2,8:F0}{3,9:F1}{4,9:F1}{5,7}{6,7:F2}{7,7:F2}{8,7:F2}{9,7:F2}{10,7:F2}{11}",net.name,name,r.first,r.linked,r.control,r.releases,r.p50,r.p95,r.max,r.still,r.height,path==Stroll?"  uneven "+(100*r.uneven/Math.Max(1,r.even)).ToString("F0")+"% halts "+(100.0*r.halts/Math.Max(1,r.even)).ToString("F0")+"% backward steps "+r.shuffles:slope?"  false jumps "+r.air:path==Walk?"  stalls "+(100.0*r.stalls/Math.Max(1,r.sprint)).ToString("F0")+"% back "+r.back:"  jumps "+r.followed+"/"+r.hops+" highest "+r.highest.ToString("F2"));
            if(report)continue;
            string at=net.name+" / "+name+": ";
            bool harsh=net.burst>0 || net.loss>0.2 || net.outAt>=0 || net.restartAt>=0;
            // One planned release per side keeps the game's AI wait alive.
            int planned=2*runs;
            Expect(r.first<2000,at+"took "+r.first+" ms to link");
            Expect(r.still<0.65 && r.height<0.2,at+"characters end apart");
            Expect(r.releases<=(net.outFor>1200 || net.restartAt>=0?2:1)*planned,at+"companion handed to party AI "+r.releases+" times");
            if(!harsh)Expect(r.linked>99.5 && r.max<5.3,at+"unsteady link");
            if(path==Stroll && !harsh){
                Expect(r.uneven<=0.12*r.even,at+"uneven steps");
                Expect(r.halts*100<=r.even,at+"stops and starts while the peer walks");
                Expect(r.shuffles<=3,at+"steps backwards after the peer stops");
            }
            if(slope)Expect(r.air==0,at+"slope mistaken for a jump");
            if(path==Hop && !harsh)Expect(r.followed==r.hops,at+"missed jumps "+r.followed+"/"+r.hops);
            if(path==Hop)Expect(r.highest<2,at+"jumped to "+r.highest.ToString("F2")+" instead of 1.3");
            if(path==Walk && !harsh)Expect(r.stalls*100<=2*r.sprint,at+"stutters while sprinting");
        }
        if(!report)Console.WriteLine(failures==0?"PASS two simulated players on "+nets.Length+" networks":"FAILED "+failures+" checks");
        return failures==0?0:1;
    }
}
