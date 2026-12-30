using System;
using System.Drawing;
using System.Globalization;
using System.IO;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;

// Stands in for ffxv_s.exe. Publishes the same tagged vectors as the 1.9.1 graph
// and consumes one inbox command per 100 ms tick. It is a model, not the game.
// Usage: ffxv_s.exe STATE.csv SECONDS [--pause]   --pause stops ticks while inactive.
class FakeGame : Form {
    [DllImport("kernel32.dll")] static extern IntPtr VirtualAlloc(IntPtr at,IntPtr size,uint type,uint protect);
    const float P=6317421,R=8439513,C=7543381,E=7423721,Idle=-4567123;
    static IntPtr memory;
    static volatile bool active,quit;
    static bool pause;
    static void Write(int slot,float x,float y,float z,float w){
        // Tag last, as a reader accepts the vector by its tag.
        Marshal.Copy(new float[]{x,y,z},0,IntPtr.Add(memory,slot*64),3);
        Marshal.Copy(new float[]{w},0,IntPtr.Add(memory,slot*64+12),1);
    }
    protected override void WndProc(ref Message m){
        if(m.Msg==0x1C)active=m.WParam!=IntPtr.Zero;
        base.WndProc(ref m);
    }
    static void Play(string path,int seconds){
        Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
        float[] noctis={0,0,0},gladio={3,0,0},v=new float[4];
        bool guest=false;int phase=0,ticks=0;double angle=0;
        Write(2,0,Idle,0,C);
        using(var log=new StreamWriter(new FileStream(path,FileMode.Create,FileAccess.Write,FileShare.ReadWrite))){
            log.AutoFlush=true;log.WriteLine("utc_ms,ticks,role,noctis_x,noctis_z,gladio_x,gladio_z");
            var end=DateTime.UtcNow.AddSeconds(seconds);
            while(!quit && DateTime.UtcNow<end){
                Thread.Sleep(100);
                if(pause && !active)continue;
                float[] own=guest?gladio:noctis,puppet=guest?noctis:gladio;
                angle+=0.03;
                own[0]=(guest?3:0)+2*(float)Math.Sin(angle);own[2]=2*(float)Math.Cos(angle)-2;
                phase=1-phase;ticks++;
                Write(0,puppet[0],puppet[1],puppet[2],P+phase);
                Write(4,own[0],own[1],own[2],(guest?6617421f:6517421f)+phase);
                Write(1,0,0,0,R+phase);
                Marshal.Copy(IntPtr.Add(memory,2*64),v,0,4);
                Write(3,v[0],v[1],v[2],E+phase);
                Write(2,0,Idle,0,C+phase);
                if(v[1]==999999)guest=true;
                else if(v[1]>=10 && v[1]<999997){puppet[0]+=v[0];puppet[2]+=v[2];}
                log.WriteLine((DateTime.UtcNow-new DateTime(1970,1,1)).TotalMilliseconds.ToString("F0")+","+ticks+","+(guest?"gladio":"noctis")+","+noctis[0]+","+noctis[2]+","+gladio[0]+","+gladio[2]);
            }
        }
    }
    [STAThread] static void Main(string[] args){
        if(args.Length==0)args=new[]{Path.GetTempFileName(),"20"};
        memory=VirtualAlloc(IntPtr.Zero,(IntPtr)65536,0x3000,4);
        pause=args.Length>2 && args[2]=="--pause";
        var form=new FakeGame{Text="FINAL FANTASY XV WINDOWS EDITION (simulated)",ClientSize=new Size(480,270),BackColor=Color.DimGray};
        var game=new Thread(()=>{Play(args[0],int.Parse(args[1]));try{form.BeginInvoke((Action)form.Close);}catch{}}){IsBackground=true};
        form.Shown+=delegate{game.Start();};
        form.FormClosing+=delegate{quit=true;};
        Application.Run(form);
    }
}
