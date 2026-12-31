using System;
using System.IO;
using System.Diagnostics;
using System.Collections.Generic;
using System.Globalization;
using System.Threading;
using System.Runtime.InteropServices;

// Only the alternating LT19 command vector is writable.
class Party {
    const float C=7543381,E=7423721,Idle=-4567123;
    static Slot inbox,echo;
    [DllImport("kernel32.dll")] static extern bool WriteProcessMemory(IntPtr h,long at,byte[] buffer,IntPtr size,out IntPtr count);
    static bool Submit(Process game,int phase,float[] d){
        if(!(d[0]*d[0]+d[2]*d[2]<=0.811f && Math.Abs(d[1])<=999999 && d[1]!=0))return false;
        byte[] bytes=new byte[12];Buffer.BlockCopy(d,0,bytes,0,12);
        IntPtr writer=OpenProcess(0x28,false,game.Id);
        if(writer==IntPtr.Zero)return false;
        try{
            IntPtr n;
            if(game.HasExited || !inbox.Sample() || inbox.phase!=phase || inbox.y!=Idle || inbox.x!=0 || inbox.z!=0)return false;
            return WriteProcessMemory(writer,inbox.address,bytes,(IntPtr)12,out n) && n.ToInt64()==12;
        }finally{CloseHandle(writer);}
    }
    static float[] pending; // Only for the check before the switch to Gladio.
    static Pilot pilot;
    static PartyLink link;
    static Slot local;
    static float L=6517421;
    static long lastGame=-1;
    static volatile int rx,commands,latency=-1; static volatile string activity="Idle",away=""; static bool wasBattle,wasLinked;
    static volatile bool markers;
    static volatile string stage="Searching for game script";
    public static string State {
        get {
            long last=Interlocked.Read(ref lastGame);
            long age=timer.ElapsedMilliseconds-last;
            if(last<0)return markers?"Script found, waiting for updates":timer.ElapsedMilliseconds<15000?"Searching for game script":"No script data - check Flagrum";
            if(stage=="Switching to Gladio" && age<30000)return stage;
            if(age>1200)return "Game updates stopped";
            return stage;
        }
    }
    public static string Details {
        get {
            long last=Interlocked.Read(ref lastGame);
            string game=last<0?"No pose":timer.ElapsedMilliseconds-last>1200?"Paused":"Live";
            if(game=="Live" && away!="")return away;
            return game+"   RX "+rx+"   OK "+commands+"   ACK "+(latency<0 || game!="Live"?"--":latency+"ms")+"   "+activity;
        }
    }

    public static volatile bool Stop;
    static bool joining;
    static void Tick(Process game,Pose p,int phase){
        Thread.Sleep(3);
        if(!local.Sample() || local.phase!=phase || !echo.Sample() || echo.phase!=phase || !inbox.Sample() || inbox.phase!=phase){
            pilot.Drop();pending=null;return;
        }
        Pose me=new Pose{battle=local.battle,ms=p.ms,a=new float[]{local.x,local.y,local.z,p.a[3],p.a[4],p.a[5]}};
        Interlocked.Exchange(ref lastGame,timer.ElapsedMilliseconds);
        if(joining && L==6517421){
            if(local.battle){stage="End battle to join";pending=null;return;}
            stage="Verifying local game script";
            // Confirm the private inbox by echo before requesting the local switch.
            if(pending!=null && echo.y==pending[1] && echo.x==0 && echo.z==0){
                if(Submit(game,phase,new float[]{0,999999,0})){
                    stage="Switching to Gladio";Log(stage);
                    L=6617421;pending=null;pilot.Drop();
                }
            }else{
                pending=new float[]{0,-p.seq,0};
                if(!Submit(game,phase,pending))pending=null;
            }
            return;
        }
        float[] d=pilot.Step(me,p,echo.x,echo.y,echo.z);
        if(pilot.note!=null)Log(pilot.note);
        commands=pilot.commands;
        latency=link.connected?link.ackMs:-1;
        activity=link.gait;away=link.away;
        if(link.connected!=wasLinked){wasLinked=link.connected;Log(wasLinked?"Peer live, reconnects="+link.resumes:"Peer quiet for 400 ms - holding companion");}
        if(local.battle!=wasBattle){wasBattle=local.battle;Log(wasBattle?"Native battle started":"Native battle ended");}
        rx=link.count;stage=local.battle?"Local battle - sync paused":
              link.connected && link.other.battle?"Peer battle - sync paused":link.holding && d!=null?"Connection unstable - holding":!link.connected?(joining?"Waiting for host packets":"Waiting for player packets"):
              d==null?link.follow==PartyLink.State.Apart?"Exploring apart":"Peer online - companion waiting":!pilot.ready || commands==0?"Peer online - checking commands":
              "Movement linked";
        Pose q=link.other;
        trace.WriteLine(string.Join(",",new object[]{p.ms,stage,me.a[0],me.a[1],me.a[2],me.a[4],q==null?"":(object)q.a[0],q==null?"":(object)q.a[1],q==null?"":(object)q.a[2],
            q==null?"":(object)q.a[4],d==null?"":(object)d[0],d==null?"":(object)d[1],d==null?"":(object)d[2],latency,me.battle?1:0,q!=null && q.battle?1:0}));
        if(p.seq%10==1)Log("tx="+p.seq+" rx="+link.count+" ack="+commands+" local="+local.Values()+" replica="+p.a[0]+","+p.a[2]+(link.connected?" peer="+link.other.a[0]+","+link.other.a[2]+(d==null?" out of range, "+link.away:" paired"):" waiting for peer"));
        if(d!=null && link.other!=null)Log("sample="+p.seq+" target="+link.other.a[0].ToString("R")+","+link.other.a[2].ToString("R")+" replica="+p.a[0].ToString("R")+","+p.a[2].ToString("R")+" ack="+commands);
        d=pilot.Prepare(d,p.seq,timer.ElapsedMilliseconds-p.ms>75);
        if(d==null)return;
        bool written=Submit(game,phase,d);
        if(!written)Log("Inbox unavailable");
        pilot.Sent(d,written);
    }

    const float P=6317421, R=8439513;
    [StructLayout(LayoutKind.Sequential)] struct Region {
        public long start, allocation; public uint initial, padding;
        public long size; public uint state, protect, type, end;
    }
    [DllImport("kernel32.dll")] static extern IntPtr OpenProcess(uint access,bool inherit,int id);
    [DllImport("kernel32.dll")] static extern bool CloseHandle(IntPtr h);
    [DllImport("kernel32.dll")] static extern int VirtualQueryEx(IntPtr h, long at, out Region region, int size);
    [DllImport("kernel32.dll")] static extern bool ReadProcessMemory(IntPtr h,long at,byte[] buffer,IntPtr size,out IntPtr count);
    static IntPtr handle;
    static StreamWriter status,trace;
    static Stopwatch timer=Stopwatch.StartNew();
    static void Log(string text){Console.WriteLine(text);status.WriteLine(DateTime.Now.ToString("HH:mm:ss")+" "+text);}
    static bool Read(long addr,byte[] bytes,int size){
        IntPtr count;
        return ReadProcessMemory(handle,addr,bytes,(IntPtr)size,out count) && count.ToInt64()==size;
    }
    // A re-opened joining overlay may find Gladio already under local control.
    static bool IsOwn(float tag){return tag==L || (joining && tag==6617421);}
    static float LocalTag(float w){
        if(w==L || w==L+1 || w==L+10000 || w==L+10001)return L;
        if(joining && (w==6617421 || w==6617422 || w==6627421 || w==6627422))return 6617421;
        return 0;
    }
    class Slot {
        public long address;
        public float tag,x,y,z; public bool battle;
        public int phase=-1, flips;
        public byte[] bytes=new byte[16];
        public bool Decode(){
            float w=BitConverter.ToSingle(bytes,12);
            battle=IsOwn(tag) && (w==tag+10000 || w==tag+10001);if(battle)w-=10000;if(w!=tag && w!=tag+1)return false;
            x=BitConverter.ToSingle(bytes,0); y=BitConverter.ToSingle(bytes,4); z=BitConverter.ToSingle(bytes,8);
            float limit=(tag==C || tag==E)?5000000:(tag==P || IsOwn(tag)?1000000:3600);
            if(!(Math.Abs(x)<limit && Math.Abs(y)<limit && Math.Abs(z)<limit))return false;
            int next=(int)(w-tag);
            if(phase>=0 && next!=phase) flips++;
            phase=next;
            return true;
        }
        public bool Sample(){return Read(address,bytes,16) && Decode();}
        public string Values(){return x.ToString("R")+","+y.ToString("R")+","+z.ToString("R");}
    }
    public static bool CheckMarkers(){
        var s=new Slot{tag=6617421};
        joining=true;
        Buffer.BlockCopy(new float[]{21924,73,13725,6627421},0,s.bytes,0,16);
        bool ok=LocalTag(6627421)==6617421 && s.Decode() && s.battle;
        Buffer.BlockCopy(BitConverter.GetBytes(6617422f),0,s.bytes,12,4);
        ok=ok && s.Decode() && !s.battle && s.flips==1;
        joining=false;
        return ok && LocalTag(6617421)==0 && LocalTag(6527422)==6517421 && LocalTag(7543281)==0;
    }
    static bool Fresh(Slot p,Slot r,int last){
        return p.flips>=3 && r.flips>=3 && p.phase==r.phase && p.phase!=last;
    }
    static void Candidates(byte[] b,int length,long start,List<Slot> slots){
        byte bp=BitConverter.GetBytes(P)[3],br=BitConverter.GetBytes(R)[3];
        for(int i=15;i<length;i+=4){
            if(b[i]!=bp && b[i]!=br)continue;
            float w=BitConverter.ToSingle(b,i-3);
            if(w!=P && w!=P+1 && w!=R && w!=R+1 && w!=C && w!=C+1 && w!=E && w!=E+1 && LocalTag(w)==0)continue;
            Slot s=new Slot{address=start+i-15,tag=w>=R?R:w>=C?C:w>=E?E:w>=L?LocalTag(w):P};
            Buffer.BlockCopy(b,i-15,s.bytes,0,16);
            if(s.Decode() && slots.Count<2048)slots.Add(s);
        }
    }
    static bool Find(Process game,out Slot pos,out Slot rot){
        pos=rot=null;
        var slots=new List<Slot>();
        byte[] data=new byte[1024*1024];
        long addr=0;
        Region m;
        while(VirtualQueryEx(handle,addr,out m,48)!=0 && m.start+m.size>addr){
            addr=m.start+m.size;
            if(m.state!=0x1000 || m.protect!=4 || m.type!=0x20000)continue;
            for(long a=m.start;a<addr;a+=data.Length){
                int size=(int)Math.Min(data.Length,addr-a);
                int previous=slots.Count;
                if(Read(a,data,size))Candidates(data,size,a,slots);
                if(slots.Count>previous && slots.Exists(s=>s.tag==P) && slots.Exists(s=>s.tag==R) && slots.Exists(s=>s.tag==C) && slots.Exists(s=>s.tag==E) && slots.Exists(s=>IsOwn(s.tag))
                    && Confirm(slots,35,out pos,out rot)){
                    Array.Clear(data,0,data.Length);
                    return true;
                }
            }
            if(Stop || game.HasExited)return false;
        }
        Array.Clear(data,0,data.Length);
        markers=slots.Count>0;int pc=slots.FindAll(s=>s.tag==P).Count;
        Log("LT19 marker candidates P="+pc+" total="+slots.Count);
        if(Confirm(slots,150,out pos,out rot))return true;
        if(pc>0 || slots.Count>0)Log("Markers present but no live pair yet. Retrying.");
        return false;
    }
    static bool Confirm(List<Slot> slots,int attempts,out Slot pos,out Slot rot){
        pos=rot=null;
        for(int i=0;i<attempts && slots.Count>1;i++){
            Thread.Sleep(10);
            slots.RemoveAll(s=>!s.Sample());
            foreach(Slot p in slots)if(p.tag==P && p.flips>=3)
                foreach(Slot r in slots)if(r.tag==R && Fresh(p,r,-1)){
                                        var commands=slots.FindAll(s=>s.tag==C && s.flips>=3 && s.phase==p.phase && s.y==Idle && s.x==0 && s.z==0);
                    echo=slots.Find(s=>s.tag==E && s.flips>=3 && s.phase==p.phase && s.y==Idle && s.x==0 && s.z==0);
                    local=slots.Find(s=>IsOwn(s.tag) && s.flips>=3 && s.phase==p.phase);if(local==null || commands.Count!=1 || echo==null)continue;
                    L=local.tag;inbox=commands[0];pending=null;pilot.Drop();
                    pos=p;rot=r;return true;
                }
        }
        return false;
    }
    static void Capture(Process game,StreamWriter output){
        int total=0;
        while(!Stop && !game.HasExited){
            Slot p,r;
            if(!Find(game,out p,out r)){Thread.Sleep(5000);continue;}
            Log("Live paired markers confirmed");
            long changed=timer.ElapsedMilliseconds, report=changed;
            int last=-1;
            while(!Stop && !game.HasExited && timer.ElapsedMilliseconds-changed<2500){
                if(!p.Sample() || !r.Sample())break;
                if(Fresh(p,r,last)){
                    int phase=p.phase;
                    if(!p.Sample() || p.phase!=phase)continue;
                    last=phase;changed=timer.ElapsedMilliseconds;
                    output.WriteLine(changed+","+last+","+p.Values()+","+r.Values());
                    total++;
                    Tick(game,new Pose{seq=total,ms=changed,a=new float[]{p.x,p.y,p.z,r.x,r.y,r.z}},phase);
                    if(local.tag!=L)break;
                    if(changed-report>2000 || total==1){
                        report=changed;output.Flush();trace.Flush();Log("Local samples "+total);
                    }
                }
                Thread.Sleep(8);
            }
            output.Flush();trace.Flush();Log("No fresh pair. Waiting for LT19.");
            Thread.Sleep(2500);
        }
    }
    public static void Run(Process game,bool client,PartyLink connection){
        Thread.CurrentThread.CurrentCulture=CultureInfo.InvariantCulture;
        joining=client;
        using(var mutex=new Mutex(false,@"Local\LucisTogetherPose09")){
            if(!mutex.WaitOne(0))throw new Exception("Close the other bridge.");
            try{
                string root=Path.GetDirectoryName(game.MainModule.FileName);
                string archive=Path.Combine(root,@"datas\level\world\worldshare\worldshare_buddy.earc");
                using(var sha=System.Security.Cryptography.SHA256.Create())using(var f=File.OpenRead(archive)){
                    if(BitConverter.ToString(sha.ComputeHash(f)).Replace("-","")!="53C634A6F69B5C148999303D5664E447915DE05E4D02C415EF04AF7C891B1276")throw new Exception("Game build mismatch");
                }
                if(game.ProcessName!="ffxv_s" || game.HasExited)throw new Exception("Game closed");
                link=connection;pilot=new Pilot(connection);
                handle=OpenProcess(0x410,false,game.Id);
                if(handle==IntPtr.Zero)throw new Exception("Game not readable");
                try{
                    string name=SessionFiles.Next("logs",client?"JOIN":"HOST",DateTime.Now);
                    using(status=new StreamWriter(name+"-Session.log",false))
                    using(trace=new StreamWriter(name+"-Link.csv",false))
                    using(var output=new StreamWriter(name+"-Movement.csv",false)){
                        status.AutoFlush=true;Log("Lucis Together "+FileVersionInfo.GetVersionInfo(typeof(Party).Assembly.Location).ProductVersion);
                        trace.WriteLine("ms,state,own_x,own_y,own_z,own_yaw,peer_x,peer_y,peer_z,peer_yaw,command_x,command_id,command_z,ack_ms,own_battle,peer_battle");
                        Log(client?"JOIN - looking for local script":"HOST - looking for local script");
                        output.WriteLine("ms,phase,remote_x,remote_y,remote_z,local_pitch,local_yaw,local_roll");
                        Capture(game,output);
                    }
                }finally{CloseHandle(handle);}
            }finally{mutex.ReleaseMutex();}
        }
    }
}
