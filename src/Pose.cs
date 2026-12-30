using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Collections.Generic;
using System.Threading;

internal class Pose {
    public long ms; public bool battle;
    public int seq;
    public float[] a=new float[6];
    public static Pose Parse(string row,int seq){
        string[] fields=row.Split(',');
        if(fields.Length!=8)throw new InvalidDataException(row);
        var p=new Pose{ms=long.Parse(fields[0]),seq=seq};
        for(int i=0;i<6;i++)p.a[i]=float.Parse(fields[i+2]);
        return p;
    }
    public static float Wrap(float angle){return ((angle%360+540)%360)-180;}
    public static Pose Mix(Pose p,Pose q,long at){
        if(at<=p.ms)return p;
        if(at>=q.ms)return q;
        if(q.ms-p.ms>350)return p;
        float t=(float)(at-p.ms)/(q.ms-p.ms);
        var result=new Pose{ms=at,seq=p.seq};
        for(int i=0;i<6;i++){
            float d=q.a[i]-p.a[i];
            result.a[i]=i<3?p.a[i]+t*d:Wrap(p.a[i]+t*Wrap(d));
        }
        return result;
    }
    public byte[] Packet(Guid session){
        using(var m=new MemoryStream())using(var w=new BinaryWriter(m)){
            w.Write(0x31544c50);w.Write(session.ToByteArray());w.Write(seq);w.Write(ms);
            foreach(float n in a)w.Write(n);
            return m.ToArray();
        }
    }
    public static Pose Decode(byte[] data,Guid session){
        if(data.Length!=56)return null;
        using(var r=new BinaryReader(new MemoryStream(data))){
            if(r.ReadInt32()!=0x31544c50 || new Guid(r.ReadBytes(16))!=session)return null;
            var p=new Pose{seq=r.ReadInt32(),ms=r.ReadInt64()};
            if(p.seq<1 || p.ms<0 || p.ms>31536000000L)return null;
            for(int i=0;i<6;i++){
                p.a[i]=r.ReadSingle();
                if(!(Math.Abs(p.a[i])<(i<3?1000000:3600)))return null;
            }
            return p;
        }
    }
}


