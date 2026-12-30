using System;
using System.Drawing;
using System.Windows.Forms;

// Non-activating, click-through status strip. Never displays the invite.
sealed class LinkStrip:Form {
    protected override bool ShowWithoutActivation {get{return true;}}
    protected override CreateParams CreateParams {
        get{var p=base.CreateParams;p.ExStyle|=0x08000000|0x20|0x80|0x80000;return p;}
    }
    readonly Label title,details;
    public LinkStrip(){
        FormBorderStyle=FormBorderStyle.None;ShowInTaskbar=false;TopMost=true;
        AutoScaleMode=AutoScaleMode.None;StartPosition=FormStartPosition.Manual;
        ClientSize=new Size(394,56);BackColor=Color.FromArgb(10,20,34);Opacity=0.92;
        title=new Label{Location=new Point(12,6),Size=new Size(376,22),Font=new Font("Segoe UI",10,FontStyle.Bold)};
        details=new Label{Location=new Point(12,29),Size=new Size(376,21),Font=new Font("Segoe UI",9),ForeColor=Color.White};
        Controls.Add(title);Controls.Add(details);
    }
    public void UpdateText(string role,string status,string error){
        title.Text=role+"    /    "+(error==null?status:"Session failed");
        title.ForeColor=error!=null?Color.Salmon:status=="Movement linked"?Color.Turquoise:Color.Wheat;
        details.Text=error??Party.Details;
    }
}
