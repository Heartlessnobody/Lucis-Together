using System;
using System.Collections.Generic;
using System.IO;
using System.Text.RegularExpressions;

// Each session writes its own files. Only names this class made are ever removed.
static class SessionFiles {
    public const int Kept=20;
    static readonly Regex ours=new Regex(@"^(\d{8}-\d{6}(?:-\d+)?-(?:HOST|JOIN))-(?:Session\.log|Link\.csv|Movement\.csv)$");
    // Returns a path prefix no session has used and makes room for it.
    public static string Next(string folder,string role,DateTime when){
        Directory.CreateDirectory(folder);
        var sessions=new SortedDictionary<string,List<string>>(StringComparer.Ordinal);
        foreach(string file in Directory.GetFiles(folder)){
            var m=ours.Match(Path.GetFileName(file));
            if(!m.Success)continue;
            List<string> set;
            if(!sessions.TryGetValue(m.Groups[1].Value,out set))sessions[m.Groups[1].Value]=set=new List<string>();
            set.Add(file);
        }
        int extra=sessions.Count-(Kept-1);
        foreach(var set in sessions.Values){
            if(extra--<=0)break;
            // An open or read-only old log must not stop a new session.
            foreach(string file in set)try{File.Delete(file);}catch(IOException){}catch(UnauthorizedAccessException){}
        }
        string stamp=when.ToString("yyyyMMdd-HHmmss"),name=stamp+"-"+role;
        for(int i=2;Taken(folder,name);i++)name=stamp+"-"+i+"-"+role;
        return Path.Combine(folder,name);
    }
    static bool Taken(string folder,string name){return Directory.GetFiles(folder,name+"-*").Length>0;}
}
