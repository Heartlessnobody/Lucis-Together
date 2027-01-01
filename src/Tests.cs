using System;
using System.IO;
using System.Threading;
using System.Drawing;
using System.Diagnostics;

static class Tests {
    static void Check(bool ok,string what){if(!ok)throw new Exception(what);}
    static void CheckLogs(){
        string dir=Path.Combine(Path.GetTempPath(),"LucisLogs"+Guid.NewGuid().ToString("N"));
        try{
            var day=new DateTime(2026,1,1);string first=null,last=null;
            for(int i=0;i<25;i++){
                last=SessionFiles.Next(dir,"HOST",day.AddMinutes(i));if(first==null)first=last;
                File.WriteAllText(last+"-Session.log","x");File.WriteAllText(last+"-Link.csv","x");
            }
            File.WriteAllText(Path.Combine(dir,"mine.txt"),"x");
            string same=SessionFiles.Next(dir,"HOST",day.AddMinutes(24));
            Check(same!=last,"log name reused");
            Check(!File.Exists(first+"-Session.log") && File.Exists(last+"-Session.log") && File.Exists(Path.Combine(dir,"mine.txt")),"log rotation");
            Check(Directory.GetFiles(dir,"*-Session.log").Length==SessionFiles.Kept-1,"log count");
        }finally{if(Directory.Exists(dir))Directory.Delete(dir,true);}
    }
    public static int Run(){
        try{
            using(var form=new Lobby(Process.GetCurrentProcess(),true))
            using(var bmp=new Bitmap(form.Width,form.Height)){
                form.Opacity=0;form.Show();form.DrawToBitmap(bmp,form.ClientRectangle);bmp.Save("Preview.png");
            }
            Check(Party.CheckMarkers(),"role reattach and battle telemetry");
            string ip="127.0.0.1",key=Lobby.Decode(Lobby.NewInvite(ip))[2];
            bool rejected=false;
            try{Lobby.Decode("LT9-1.2.3.4-"+key);}catch{rejected=true;}
            Check(rejected,"Public invite accepted");
            using(var host=new PartyLink(false,ip,key))
            using(var client=new PartyLink(true,ip,key)){
                Pose h=new Pose(),c=new Pose();c.a[0]=3;
                Pose gladio=new Pose(),noctis=new Pose();noctis.a[0]=3;
                float[] a=null,b=null;int holds=0,moves=0;
                using(var wrong=new PartyLink(true,ip,Lobby.Decode(Lobby.NewInvite(ip))[2])){
                    for(int i=0;i<8;i++){wrong.Exchange(c);host.Exchange(h);Thread.Sleep(3);}
                    Check(!host.connected && !wrong.connected,"wrong invite");
                }
                // In real time, as in the game: the companion replays the peer's path by the clock.
                var clock=Stopwatch.StartNew();
                for(int i=0;i<140;i++){
                    h.ms=c.ms=clock.ElapsedMilliseconds;
                    h.a[2]=0.0008f*Math.Min(7500,h.ms);c.a[2]=-h.a[2];
                    host.Exchange(h);client.Exchange(c);
                    var nextA=host.Move(h,gladio,i+1,a);
                    var nextB=client.Move(c,noctis,i+1,b);
                    if(a!=null && a[1]<PartyLink.Face){gladio.a[0]+=a[0];gladio.a[2]+=a[2];}
                    if(b!=null && b[1]<PartyLink.Face){noctis.a[0]+=b[0];noctis.a[2]+=b[2];}
                    a=nextA;b=nextB;
                    if(a!=null && b!=null){
                        if(a[1]==999998 && b[1]==999998)holds++;
                        else moves++;
                    }
                    Thread.Sleep((int)Math.Max(1,(i+1)*100-clock.ElapsedMilliseconds));
                }
                Check(holds>30 && moves>40 && host.connected && client.connected,"movement or idle");
                Check(Math.Abs(noctis.a[2]-h.a[2])<0.65 && Math.Abs(gladio.a[2]-c.a[2])<0.65,"positions"); // he may rest up to 0.6 off
                // The peer runs at 11 units a second. No single step may exceed 0.9. Towards the host, to stay in range.
                double longest=0;
                long began=clock.ElapsedMilliseconds,sentAt=c.ms+100;float startX=c.a[0];
                for(int i=0;i<9;i++){
                    long gone=clock.ElapsedMilliseconds-began;
                    c.ms=sentAt+gone;h.ms+=100;c.a[0]=startX-0.011f*gone;client.Exchange(c);Thread.Sleep(3);host.Exchange(h);
                    var d=host.Move(h,gladio,335+i,a);
                    if(a!=null && a[1]<PartyLink.Face){gladio.a[0]+=a[0];gladio.a[2]+=a[2];}
                    a=d;if(d!=null && d[1]<PartyLink.Face)longest=Math.Max(longest,Math.Sqrt(d[0]*d[0]+d[2]*d[2]));
                    Thread.Sleep((int)Math.Max(1,began+(i+1)*100-clock.ElapsedMilliseconds));
                }
                Check(Math.Abs(longest-0.9)<0.001,"sprint cap "+longest);
                c.a[0]=startX;gladio.a[0]=startX;gladio.a[2]=c.a[2];a=null;
                Thread.Sleep(450);
                Check(!host.connected && !client.connected && host.Move(h,gladio,200,a)[1]==PartyLink.Hold,"hold");
                Thread.Sleep(850);
                Check(host.Move(h,gladio,201,null)==null && !host.holding,"timeout");
                // A late packet after silence must re-establish both directions.
                for(int i=0;i<14;i++){h.ms+=100;c.ms+=100;host.Exchange(h);client.Exchange(c);Thread.Sleep(5);}
                Check(host.connected && client.connected && host.resumes>0 && host.ackMs>=0,"reconnect");
                c.battle=true;
                for(int i=0;i<6;i++){client.Exchange(c);Thread.Sleep(3);host.Exchange(h);}
                Check(host.other.battle && host.Move(h,gladio,201,null)!=null && client.Move(c,noctis,201,null)==null,"combat pause");
                c.battle=false;
                for(int i=0;i<8;i++){h.ms+=100;c.ms+=100;client.Exchange(c);Thread.Sleep(3);host.Exchange(h);}
                Check(!host.other.battle && host.connected,"combat exit");
                var q=host.other;
                gladio.a[0]=q.a[0];gladio.a[2]=q.a[2];q.a[4]=179;
                int turns=0;
                for(int i=0;i<30;i++){
                    var d=host.Move(h,gladio,i+1,null);
                    if(d[1]==PartyLink.Face)turns++;
                    else Check(d[1]==PartyLink.Hold,"idle movement");
                }
                Check(turns==PartyLink.Turn,"stationary spin");
                q.a[4]=-179;
                Check(host.Move(h,gladio,301,null)[1]==PartyLink.Hold,"yaw wrap");
                q.a[4]=90;
                var turn=host.Move(h,gladio,302,null);
                Check(turn[1]==PartyLink.Face && Math.Abs(turn[0]-0.5)<0.001 && Math.Abs(turn[2])<0.001,"east facing");
                float push=0;
                int air=0;
                foreach(float height in new float[]{0,0,0,0.35f,0.7f,1.05f,0.7f,0.35f,0,0,0,0}){
                    c.a[0]=gladio.a[0];c.a[2]=gladio.a[2];c.a[1]=height;c.a[4]=90;
                    h.ms+=100;c.ms+=100;client.Exchange(c);Thread.Sleep(3);host.Exchange(h);
                    var d=host.Move(h,gladio,330,null);
                    if(PartyLink.Vertical(d[1])){air++;push=d[1]-2;}
                }
                Check(air==1 && push>0.18f && push<0.3f,"one push per jump, "+air+" of "+push);
                q=host.other;
                q.a[0]=h.a[0];q.a[2]=h.a[2]+30;h.a[4]=0;gladio.a[0]=h.a[0];gladio.a[2]=h.a[2];
                Check(host.Move(h,gladio,336,null)[1]>10 && host.follow==PartyLink.State.CatchingUp,"no place command: walk back to a far friend");
                host.reach=100;q.a[2]=h.a[2]+200;
                Check(host.Move(h,gladio,337,null)==null && host.follow==PartyLink.State.Apart && host.away=="Friend 200 units ahead",host.away);
                h.a[4]=180;host.Move(h,gladio,338,null);
                Check(host.away=="Friend 200 units behind you",host.away);
                q.a[2]=h.a[2]+90;host.Move(h,gladio,338,null);
                Check(host.follow==PartyLink.State.Apart,"rejoined at the edge");
                host.canPlace=true;q.a[2]=h.a[2]+30;q.a[1]=8;
                var put=host.Move(h,gladio,338,null);
                Check(put[0]==q.a[0] && put[1]==PartyLink.PlaceBase+8 && put[2]==q.a[2],"placed beside the friend");
                Check(host.Move(h,gladio,338,put)[1]==PartyLink.Hold,"settling after a placement");
                q.a[2]=h.a[2]+200;Check(host.Move(h,gladio,338,null)==null,"released when apart");
                Thread.Sleep(450);
                Check(host.Move(h,gladio,339,null)==null,"released companion grabbed again");
                CheckLogs();

                File.WriteAllText("Test.log","PASS role reattach, battle telemetry, combat pause, reconnect, ACK, idle facing, jump, sprint, range, directions, log rotation, hold, invites, wrong key rejected, host "+host.count+", join "+client.count+", moves "+moves+", idle "+holds+", disconnect");
            }
            return 0;
        }catch(Exception e){File.WriteAllText("Test.log",e.ToString());return 1;}
    }
}
