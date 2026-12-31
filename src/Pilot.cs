// Decides which command, if any, goes to the game after each script update.
// Holds no game or window handles so tests/NetSim.cs can drive the real code.
sealed class Pilot {
    readonly PartyLink link;
    float[] pending;
    int refresh;
    long previous=-1000;
    public bool ready;
    public int commands;
    public string note;
    public Pilot(PartyLink link){this.link=link;}
    public void Drop(){pending=null;ready=false;}
    // echo is the command the game reports it consumed on this update.
    // The caller passes the result to Sent once it has been written.
    public float[] Step(Pose me,Pose replica,float ex,float ey,float ez){
        note=null;
        if(replica.ms-previous>400){link.Restart();Drop();}
        previous=replica.ms;
        link.Exchange(me);
        if(pending!=null){
            bool ok=ey==pending[1] && ex==pending[0] && ez==pending[2];
            if(ok && !ready)note="Command echo verified";
            if(!ok)note="Missing echo "+pending[1];
            ready=ok;
            if(ok && ey>0){refresh++;commands++;}
        }
        float[] d=link.Move(me,replica,replica.seq,ready?pending:null);
        pending=null;
        return d;
    }
    // Skip one command now and then so the game renews its 42 s AI wait. The party AI
    // has the companion for a moment then, so wait for it to stand still if possible.
    public float[] Prepare(float[] d,int seq,bool late){
        if(d==null || late){ready=false;return null;}
        if((refresh>=380 || refresh>=250 && link.gait=="Idle") && ready){ready=false;refresh=0;return null;}
        return ready?d:new float[]{0,-(1+seq%990000),0};
    }
    public void Sent(float[] d,bool written){
        if(written)pending=d;else ready=false;
    }
}
