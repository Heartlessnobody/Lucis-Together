using System;
using System.Diagnostics;
using System.Drawing;
using System.Drawing.Drawing2D;
using System.IO;
using System.Net;
using System.Net.NetworkInformation;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Threading;
using System.Windows.Forms;

sealed class Lobby : Form {
    [DllImport("user32.dll")] static extern IntPtr GetForegroundWindow();
    [DllImport("user32.dll")] static extern bool SetForegroundWindow(IntPtr w);
    [DllImport("user32.dll")] static extern bool GetWindowRect(IntPtr w,out RECT r);
    [DllImport("user32.dll")] static extern bool IsIconic(IntPtr w);
    [DllImport("user32.dll")] static extern bool SetProcessDPIAware();
    [DllImport("user32.dll")] static extern bool PostMessage(IntPtr w,int msg,IntPtr a,IntPtr b);
    [StructLayout(LayoutKind.Sequential)] struct RECT{public int l,t,r,b;}
    static Color bg=Color.FromArgb(12,21,38), aqua=Color.FromArgb(111,230,214), pale=Color.FromArgb(176,198,219);
    readonly Process game;
    readonly Options options;
    int beat;
    readonly System.Windows.Forms.Timer tick=new System.Windows.Forms.Timer{Interval=100};
    ComboBox adapter=new ComboBox();
    TextBox code=new TextBox();
    Label info,sub;
    Button host,join,copy,back;
    readonly LinkStrip strip=new LinkStrip();
    string role="";
    bool expanded=true,started;
    readonly NotifyIcon tray=new NotifyIcon();
    string invite;
    volatile string failure;
    Label TextAt(string s,int y,int size,Color color){
        Label l=new Label{Text=s,Location=new Point(28,y),Size=new Size(466,size+15),Font=new Font("Segoe UI",size,FontStyle.Regular,GraphicsUnit.Pixel),ForeColor=color,BackColor=Color.Transparent};
        Controls.Add(l);return l;
    }
    Button ActionAt(string s,int x,int y,int w,bool primary,EventHandler action){
        Button b=new Button{Text=s,FlatStyle=FlatStyle.Flat,Location=new Point(x,y),Size=new Size(w,44),BackColor=primary?aqua:Color.FromArgb(31,52,76),ForeColor=primary?bg:Color.White,Cursor=Cursors.Hand,Font=new Font("Segoe UI",11,FontStyle.Bold)};
        b.FlatAppearance.BorderSize=0;b.Click+=action;Controls.Add(b);return b;
    }
    public Lobby(Process p,bool preview=false,Options o=null){
        options=o??new Options();
        game=p;Text="Lucis Together";FormBorderStyle=FormBorderStyle.None;
        AutoScaleMode=AutoScaleMode.None;ClientSize=new Size(520,388);BackColor=bg;
        DoubleBuffered=true;ShowInTaskbar=false;StartPosition=FormStartPosition.Manual;
        Font=new Font("Segoe UI",11);
        TextAt("L U C I S    T O G E T H E R      /      1.9.1",22,13,aqua);
        TextAt("Party session",48,29,Color.White);
        sub=TextAt("Host on your LAN or paste an invite to join.",94,15,pale);
        adapter.SetBounds(28,132,464,32);adapter.DropDownStyle=ComboBoxStyle.DropDownList;
        if(options.Local)adapter.Items.Add("127.0.0.1   /   This PC only");
        foreach(var n in NetworkInterface.GetAllNetworkInterfaces()){
            if(n.OperationalStatus!=OperationalStatus.Up)continue;
            foreach(var u in n.GetIPProperties().UnicastAddresses)
                if(PartyLink.Private(u.Address) && !IPAddress.IsLoopback(u.Address))
                    adapter.Items.Add(u.Address+"   /   "+n.Name);
        }
        if(adapter.Items.Count>0)adapter.SelectedIndex=0;
        Controls.Add(adapter);
        TextAt("INVITE CODE",179,13,aqua);
        code.SetBounds(28,204,464,30);code.MaxLength=80;code.Font=new Font("Consolas",11);
        Controls.Add(code);
        host=ActionAt("Host    /    Noctis",28,250,224,true,delegate{StartRole(false);});
        join=ActionAt("Join    /    Gladio",268,250,224,false,delegate{StartRole(true);});
        copy=ActionAt("Copy invite",28,250,224,true,delegate{try{Clipboard.SetText(invite);copy.Text="Copied";}catch{sub.Text="Select the code and press Ctrl+C.";}});
        back=ActionAt("Return to game",268,250,224,false,delegate{Collapse();});
        copy.Visible=back.Visible=false;
        info=TextAt("Use the same open area on both saves.",309,15,Color.White);
        ActionAt("Hide",414,29,78,false,delegate{Collapse();});
        TextAt("Open the lobby from the Lucis Together system tray icon.",348,13,pale);
        if(preview)return;
        var menu=new ContextMenuStrip();
        menu.Items.Add("Open lobby",null,delegate{OpenLobby();});
        menu.Items.Add("Return to game",null,delegate{Collapse();});
        menu.Items.Add("Disconnect and exit",null,delegate{Close();});
        tray.Icon=SystemIcons.Application;
        tray.Text="Lucis Together - click to open lobby";
        tray.ContextMenuStrip=menu;
        tray.MouseClick+=delegate(object sender,MouseEventArgs e){
            if(e.Button==MouseButtons.Left)OpenLobby();
        };
        tray.Visible=true;
        tick.Tick+=delegate{AutoStart();KeepActive();UpdateWindowState();};tick.Start();
    }
    protected override void OnPaint(PaintEventArgs e){
        base.OnPaint(e);
        using(var pen=new Pen(Color.FromArgb(84,115,144)))e.Graphics.DrawRectangle(pen,0,0,Width-1,Height-1);
        using(var brush=new LinearGradientBrush(ClientRectangle,aqua,Color.FromArgb(50,95,157),0f))e.Graphics.FillRectangle(brush,0,0,Width,3);
    }
    public static string NewInvite(string ip){
        byte[] key=new byte[16];using(var rng=RandomNumberGenerator.Create())rng.GetBytes(key);
        return "LT9-"+ip+"-"+Convert.ToBase64String(key);
    }
    public static string[] Decode(string text){
        string[] part=text.Trim().Split('-');IPAddress ip;
        if(part.Length!=3 || part[0]!="LT9" || !IPAddress.TryParse(part[1],out ip) || !PartyLink.Private(ip) || ip.ToString()!=part[1] || Convert.FromBase64String(part[2]).Length!=16)
            throw new Exception("Paste the full LT9 invite from your host.");
        return part;
    }
    void StartRole(bool guest){
        if(started)return;
        try{
            if(!guest && adapter.SelectedIndex<0)throw new Exception("No active LAN adapter found.");
            invite=guest?code.Text.Trim():NewInvite(adapter.Text.Split(' ')[0]);
            var parts=Decode(invite);
            var wire=new PartyLink(guest,parts[1],parts[2]);
            role=guest?"JOIN":"HOST";started=true;
            code.Text=invite;code.ReadOnly=true;adapter.Enabled=false;
            host.Visible=join.Visible=false;back.Visible=true;copy.Visible=!guest;
            sub.Text=guest?"Joining as Gladio. Return to the game to switch.":"Hosting as Noctis. Share the code privately.";
            var thread=new Thread(delegate(){
                try{using(wire)Party.Run(game,guest,wire);}
                catch(Exception ex){failure=ex.Message;}
            }){IsBackground=true};
            thread.Start();
            if(guest)Collapse();
        }catch(Exception e){info.Text=e.Message;}
    }
    // Same-PC tests pass the invite through a file, so neither window needs a click.
    void AutoStart(){
        if(started || options.Role==null || failure!=null)return;
        bool guest=options.Role=="join";
        try{
            if(guest){
                if(!File.Exists(options.Invite))return;
                string text=File.ReadAllText(options.Invite).Trim();
                if(text.Length==0)return;
                code.Text=text;
            }
            StartRole(guest);
            if(!started){failure=info.Text;return;}
            if(!guest)File.WriteAllText(options.Invite,invite);
            expanded=false;Hide();
        }catch(IOException){}
        catch(Exception e){failure=e.Message;info.Text=failure;}
    }
    // Experimental. Tells an unfocused game that it is active. Only this game's window is messaged.
    void KeepActive(){
        if(!options.KeepActive || game.HasExited || ++beat%5!=0)return;
        game.Refresh();IntPtr w=game.MainWindowHandle;
        if(w==IntPtr.Zero || w==GetForegroundWindow())return;
        PostMessage(w,0x1C,(IntPtr)1,IntPtr.Zero);
        PostMessage(w,0x06,(IntPtr)1,IntPtr.Zero);
        PostMessage(w,0x07,IntPtr.Zero,IntPtr.Zero);
    }
    void OpenLobby(){
        if(game.HasExited){Close();return;}
        game.Refresh();
        expanded=true;
        SetForegroundWindow(game.MainWindowHandle);
        UpdateWindowState();
    }
    void Collapse(){expanded=false;Hide();if(!game.HasExited)SetForegroundWindow(game.MainWindowHandle);}
    void UpdateWindowState(){
        if(game.HasExited){Close();return;}
        game.Refresh();IntPtr w=game.MainWindowHandle,fg=GetForegroundWindow();
        bool focused=fg==w || fg==Handle;
        RECT bounds;
        if(started && !expanded && (focused || options.Local) && w!=IntPtr.Zero && !IsIconic(w) && GetWindowRect(w,out bounds)){
            strip.Location=new Point(bounds.l+24,bounds.t+50);
            strip.UpdateText(role,Party.State,failure);
            if(!strip.Visible)strip.Show();
        }else if(strip.Visible)strip.Hide();
        if(!expanded || !focused || w==IntPtr.Zero || IsIconic(w)){if(Visible)Hide();return;}
        RECT r;if(!GetWindowRect(w,out r))return;
        Location=new Point((r.l+r.r-Width)/2,(r.t+r.b-Height)/2);
        if(started){info.Text=failure??Party.State;if(failure==null)sub.Text=Party.Details;}
        if(!Visible){TopMost=true;Show();Activate();}
    }
    protected override void OnFormClosed(FormClosedEventArgs e){Party.Stop=true;tick.Stop();tray.Visible=false;if(tray.ContextMenuStrip!=null)tray.ContextMenuStrip.Dispose();tray.Dispose();strip.Dispose();Application.ExitThread();base.OnFormClosed(e);}
    [STAThread] static int Main(string[] args){
        SetProcessDPIAware();Application.EnableVisualStyles();
        Directory.SetCurrentDirectory(AppDomain.CurrentDomain.BaseDirectory);
        if(args.Length==1 && args[0]=="--test")return Tests.Run();
        Options options;
        try{options=Options.Parse(args);}
        catch(Exception e){MessageBox.Show(e.Message,"Lucis Together");return 2;}
        string name=@"Local\LucisTogetherLobby18";
        if(options.Local){
            name+="-"+options.Pid;Party.BridgeLock+="-"+options.Pid;
            // Each copy keeps its own Session.log and Movement.csv.
            string folder=Path.Combine(Directory.GetCurrentDirectory(),"Copy-"+options.Pid);
            Directory.CreateDirectory(folder);Directory.SetCurrentDirectory(folder);
        }
        bool first;
        using(var mutex=new Mutex(true,name,out first)){
            if(!first)return 0;
            var games=Array.FindAll(Process.GetProcessesByName("ffxv_s"),g=>options.Pid==0 || g.Id==options.Pid);
            if(games.Length!=1){MessageBox.Show(games.Length>1?"Two copies of FFXV are running. See docs/Two-copies.md.":"Launch FFXV through Flagrum first, then open Lucis Together.","Lucis Together");return 1;}
            using(var form=new Lobby(games[0],false,options)){if(options.Role==null)SetForegroundWindow(games[0].MainWindowHandle);Application.Run();}
        }
        return 0;
    }
}
