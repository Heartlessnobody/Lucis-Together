using System;
using System.IO;
using System.Threading;
using System.Drawing;
using System.Diagnostics;

static class Tests {
    static void Check(bool ok,string what){if(!ok)throw new Exception(what);}
    public static int Run(){
        try{
            using(var form=new Lobby(Process.GetCurrentProcess()))
            using(var bmp=new Bitmap(form.Width,form.Height)){
                form.Opacity=0;form.Show();form.DrawToBitmap(bmp,form.ClientRectangle);bmp.Save("Preview.png");
            }
            string ip="127.0.0.1",key=Lobby.Decode(Lobby.NewInvite(ip))[2];
            bool rejected=false;
            try{Lobby.Decode("LT8-1.2.3.4-"+key);}catch{rejected=true;}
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
                    if(a!=null){gladio.a[0]+=a[0];gladio.a[2]+=a[2];}
                    if(b!=null){noctis.a[0]+=b[0];noctis.a[2]+=b[2];}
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
                File.WriteAllText("Test.log","PASS invites, wrong key rejected, host "+host.count+", join "+client.count+", moves "+moves+", idle "+holds+", disconnect");
            }
            return 0;
        }catch(Exception e){File.WriteAllText("Test.log",e.ToString());return 1;}
    }
}

