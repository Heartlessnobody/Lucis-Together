using System;
using System.IO;

// Command line for the same-PC test. With no arguments the app behaves as before.
// --local --pid N [--role host|join --invite FILE] [--keep-active]
sealed class Options {
    public bool Local,KeepActive;
    public int Pid;
    public string Role,Invite;
    public static Options Parse(string[] args){
        var o=new Options();
        for(int i=0;i<args.Length;i++){
            string key=args[i];
            if(key=="--local"){o.Local=true;continue;}
            if(key=="--keep-active"){o.KeepActive=true;continue;}
            if(key!="--pid" && key!="--role" && key!="--invite")throw new Exception("Unknown option "+key);
            if(++i==args.Length)throw new Exception("Missing value for "+key);
            if(key=="--pid"){if(!int.TryParse(args[i],out o.Pid) || o.Pid<1)throw new Exception("Bad --pid");}
            else if(key=="--role")o.Role=args[i];
            else o.Invite=Path.GetFullPath(args[i]);
        }
        if(args.Length>0 && (!o.Local || o.Pid==0))throw new Exception("Use --local with --pid.");
        if(o.Role!=null && o.Role!="host" && o.Role!="join")throw new Exception("--role is host or join.");
        if((o.Role==null)!=(o.Invite==null))throw new Exception("Use --role and --invite together.");
        return o;
    }
    static bool Rejects(params string[] args){try{Parse(args);return false;}catch{return true;}}
    public static bool SelfTest(){
        var plain=Parse(new string[0]);
        var full=Parse(new[]{"--local","--pid","42","--role","join","--invite","a.txt","--keep-active"});
        return !plain.Local && plain.Pid==0 && plain.Role==null && !plain.KeepActive &&
            full.Local && full.Pid==42 && full.Role=="join" && Path.IsPathRooted(full.Invite) && full.KeepActive &&
            Rejects("--pid","42") && Rejects("--local") && Rejects("--local","--pid","x") &&
            Rejects("--local","--pid","4","--role","host") && Rejects("--local","--pid","4","--role","x","--invite","a") &&
            Rejects("--keep-active") && Rejects("--what");
    }
}
