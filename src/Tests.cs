using System;
using System.IO;
using System.Threading;
using System.Drawing;
using System.Diagnostics;

static class Tests {
    static void Check(bool ok,string what){if(!ok)throw new Exception(what);}
    public static int Run(){
        try{
            using(var form=new Lobby(Process.GetCurrentProcess(),true))
            using(var bmp=new Bitmap(form.Width,form.Height)){
                form.Opacity=0;form.Show();form.DrawToBitmap(bmp,form.ClientRectangle);bmp.Save("Preview.png");
            }
            Check(Options.SelfTest(),"options");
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
                for(int i=0;i<160;i++){
                    h.ms=c.ms=i*100;
                    if(i<80){h.a[2]+=0.08f;c.a[2]-=0.08f;}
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
                    Thread.Sleep(4);
                }
                Check(holds>50 && moves>40 && host.connected && client.connected,"movement or idle");
                Check(Math.Abs(noctis.a[2]-h.a[2])<0.1 && Math.Abs(gladio.a[2]-c.a[2])<0.1,"positions");
                Thread.Sleep(450);
                Check(host.Move(h,gladio,200,a)==null && !client.connected,"timeout");
                // A late packet after silence must re-establish both directions.
                for(int i=0;i<14;i++){h.ms+=100;c.ms+=100;host.Exchange(h);client.Exchange(c);Thread.Sleep(5);}
                Check(host.connected && client.connected && host.resumes>0 && host.ackMs>=0,"reconnect");
                c.battle=true;
                for(int i=0;i<6;i++){client.Exchange(c);Thread.Sleep(3);host.Exchange(h);}
                Check(host.other.battle && host.Move(h,gladio,201,null)==null && client.Move(c,noctis,201,null)==null,"combat pause");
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
                Check(turns==1,"stationary spin");
                q.a[4]=-179;
                Check(host.Move(h,gladio,301,null)[1]==PartyLink.Hold,"yaw wrap");
                q.a[4]=90;
                var turn=host.Move(h,gladio,302,null);
                Check(turn[1]==PartyLink.Face && Math.Abs(turn[0]-0.5)<0.001 && Math.Abs(turn[2])<0.001,"east facing");
                float[] last=null;
                int air=0;
                foreach(float height in new float[]{0,0,0,0.35f,0.7f,1.05f,0.7f,0.35f,0,0,0,0}){
                    q.ms+=100;q.seq++;q.a[1]=height;
                    var d=host.Move(h,gladio,330,last);
                    if(last!=null && PartyLink.Vertical(last[1]))gladio.a[1]+=last[1]-2;
                    if(PartyLink.Vertical(d[1]))air++;
                    last=d;
                }
                Check(air>=6 && Math.Abs(gladio.a[1])<0.01,"jump landing");
                q.a[0]+=4;
                Check(Math.Abs(host.Move(h,gladio,335,null)[0]-0.9)<0.001,"sprint cap");
                q.a[0]+=20;
                Check(host.Move(h,gladio,336,null)==null,"range limit");

                File.WriteAllText("Test.log","PASS role reattach, battle telemetry, combat pause, reconnect, ACK, idle facing, jump, sprint, range, invites, wrong key rejected, host "+host.count+", join "+client.count+", moves "+moves+", idle "+holds+", disconnect");
            }
            return 0;
        }catch(Exception e){File.WriteAllText("Test.log",e.ToString());return 1;}
    }
}
