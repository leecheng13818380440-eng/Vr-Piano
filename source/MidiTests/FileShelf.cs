using System;
using System.IO;
using System.Collections.Generic;
using System.Drawing;
using System.Windows.Forms;
using System.Text;

sealed class FileShelf {
    public readonly SortedDictionary<string,string> Files =
        new SortedDictionary<string,string>(StringComparer.OrdinalIgnoreCase);
    readonly string index;
    public FileShelf(string path) {
        index=path;
        if(!File.Exists(index))return;
        foreach(string line in File.ReadAllLines(index,Encoding.UTF8)) {
            string[] parts=line.Split(new[]{'\t'},2);
            if(parts.Length==2 && Supported(parts[0])) Files[parts[0]]=parts[1];
        }
    }
    static bool Supported(string path) {
        string ext=Path.GetExtension(path);
        return ext.Equals(".mid",StringComparison.OrdinalIgnoreCase) ||
               ext.Equals(".midi",StringComparison.OrdinalIgnoreCase);
    }
    public int Add(IEnumerable<string> paths) {
        int added=0;
        foreach(string name in paths) {
            if(!Supported(name) || !File.Exists(name))continue;
            string path=Path.GetFullPath(name);
            if(Files.ContainsKey(path))continue;
            Files.Add(path,"");added++;
        }
        return added;
    }
    public void Save() {
        Directory.CreateDirectory(Path.GetDirectoryName(index));
        var lines=new List<string>();
        foreach(var item in Files)
            lines.Add(item.Key+"\t"+item.Value.Replace('\t',' ').Replace('\r',' ').Replace('\n',' '));
        string tmp=index+".new";
        File.WriteAllLines(tmp,lines,Encoding.UTF8);
        if(File.Exists(index)) File.Replace(tmp,index,null);
        else File.Move(tmp,index);
    }
}

sealed class ShelfWindow:Form {
    readonly FileShelf shelf;
    readonly ListView list=new ListView();
    readonly TextBox note=new TextBox();
    readonly Label info=new Label();
    readonly Button save=new Button(),remove=new Button();
    string selected;
    readonly string target;
    readonly CheckBox allowed=new CheckBox();
    readonly Button send=new Button();
    readonly Panel controls=new Panel();
    bool busy;
    public ShelfWindow(string index,string host=null) {
        target=host;
        shelf=new FileShelf(index);
        Text="piARno   |   MIDI 练习";
        AutoScaleMode=AutoScaleMode.Dpi;Font=new Font("Microsoft YaHei UI",10);
        StartPosition=FormStartPosition.CenterParent;BackColor=Color.White;
        ClientSize=new Size(740,565);FormBorderStyle=FormBorderStyle.FixedDialog;
        MaximizeBox=false;MinimizeBox=false;AllowDrop=true;
        Controls.Add(new Label{Text="MIDI 练习库",Left=22,Top=20,Width=280,Height=36,
            Font=new Font(Font.FontFamily,15,FontStyle.Bold),ForeColor=Color.FromArgb(22,42,60)});
        var add=new Button{Text="添加文件…",Left=572,Top=17,Width=144,Height=36,
            FlatStyle=FlatStyle.Flat,BackColor=Color.FromArgb(0,120,93),ForeColor=Color.White};
        Controls.Add(add);
        add.Click+=(s,e)=>{using(var picker=new OpenFileDialog{Multiselect=true,
          Filter="MIDI (*.mid, *.midi)|*.mid;*.midi",Title="登记本地 MIDI 文件"}) {
            if(picker.ShowDialog(this)==DialogResult.OK) AddFiles(picker.FileNames);
        }};
        Controls.Add(new Label{Text="选择或拖入 .mid / .midi 文件。发送后头显暂停在起点，默认开启弹对才继续。",
            Left=24,Top=64,Width=692,Height=28,ForeColor=Color.SlateGray});
        list.SetBounds(24,98,692,202);list.View=View.Details;list.FullRowSelect=true;
        list.HideSelection=false;list.MultiSelect=false;list.ShowItemToolTips=true;
        list.Columns.Add("文件名",225);list.Columns.Add("大小",92);
        list.Columns.Add("状态",110);list.Columns.Add("来源及授权备注",235);
        list.SelectedIndexChanged+=(s,e)=>SelectItem();Controls.Add(list);
        list.AllowDrop=true;
        foreach(Control c in new Control[]{this,list}) {
            c.DragEnter+=(s,e)=>{e.Effect=e.Data.GetDataPresent(DataFormats.FileDrop)?DragDropEffects.Copy:DragDropEffects.None;};
            c.DragDrop+=(s,e)=>{var a=e.Data.GetData(DataFormats.FileDrop) as string[];if(a!=null)AddFiles(a);};
        }
        Controls.Add(new Label{Text="来源及授权备注（可填下载页链接）",Left=24,Top=315,Width=600,Height=27});
        note.SetBounds(24,346,453,30);Controls.Add(note);
        save.Text="保存备注";save.SetBounds(488,342,110,35);Controls.Add(save);
        remove.Text="移出列表";remove.SetBounds(606,342,110,35);Controls.Add(remove);
        allowed.SetBounds(24,386,685,30);
        allowed.Text="我确认有权解析所选文件，并传到头显用于可视化练习。";
        allowed.CheckedChanged+=(s,e)=>send.Enabled=allowed.Checked && selected!=null;
        Controls.Add(allowed);
        controls.SetBounds(24,425,692,50);
        Controls.Add(controls);
        send.SetBounds(0,0,196,40);send.Text="发送到 Quest 2";send.BackColor=Color.FromArgb(0,120,93);
        send.ForeColor=Color.White;send.FlatStyle=FlatStyle.Flat;send.Click+=(s,e)=>Run(1);
        controls.Controls.Add(send);
        string[] labels={"开始 / 继续","暂停","回到起点","查询进度"};
        for(int i=0;i<4;i++){
            int op=i+2;var button=new Button{Text=labels[i]};
            button.SetBounds(206+i*122,0,116,40);button.Click+=(s,e)=>Run(op);
            controls.Controls.Add(button);
        }
        FormClosing+=(s,e)=>{if(busy && e.CloseReason==CloseReason.UserClosing)e.Cancel=true;};
        info.SetBounds(24,489,692,67);info.ForeColor=Color.SlateGray;Controls.Add(info);
        save.Click+=(s,e)=>{if(selected==null)return;shelf.Files[selected]=note.Text.Trim();Commit("已保存备注");};
        remove.Click+=(s,e)=>{if(selected==null)return;shelf.Files.Remove(selected);Commit("已移出列表，原文件保留");};
        Reload("头显保持在前台。练习仅保留在本次应用会话中。");
    }
    async void Run(int op) {
        if(busy || target==null || (op==1 && (!allowed.Checked || selected==null)))return;
        string path=selected;
        busy=true;Enabled=false;
        info.Text=op==1?"正在解析并等待头显确认…":"正在连接头显…";
        try {
            Practice p=null;
            if(op==1){
                p=await System.Threading.Tasks.Task.Run(()=>Practice.Load(path));
                if(p.skipped>0 && MessageBox.Show(this,"将略过 "+p.skipped+" 个超出 73 键范围或打击乐通道的音符。继续发送？","检查音域",MessageBoxButtons.OKCancel)!=DialogResult.OK){
                    info.Text="已取消发送。";return;
                }
            }
            string response=await System.Threading.Tasks.Task.Run(()=>Practice.Send(target,op,p));
            var fields=response.Split(' ');
            if(fields.Length!=9)throw new IOException("请检查头显应用版本");
            string state=fields[5]=="WAIT"?"等待正确按键":fields[5]=="RUN"?"进行中":"已暂停";
            info.Text=(op==1?"已导入 "+Path.GetFileName(path)+"    ":"")+(fields[7]=="1"?"头显已加载":"内置练习")+"  "+fields[1]+" 个音符，"+state+
                "    进度 "+fields[3]+" / "+fields[2]+"    等待模式"+(fields[8]=="1"?"开启":"关闭");
        } catch(Exception ex){
            info.Text="未完成："+ex.GetBaseException().Message+"  请检查文件、头显地址和前台状态。";
        } finally { busy=false;Enabled=true; }
    }
    void SelectItem() {
        allowed.Checked=false;send.Enabled=false;
        selected=list.SelectedItems.Count==0?null:(string)list.SelectedItems[0].Tag;
        allowed.Enabled=note.Enabled=save.Enabled=remove.Enabled=selected!=null;
        note.Text=selected==null?"":shelf.Files[selected];
    }
    void AddFiles(string[] paths) {
        int n=shelf.Add(paths);
        Commit("新增 "+n+" 个，跳过 "+(paths.Length-n)+" 个重复、缺失或格式不符的文件。");
        if(paths.Length>0)foreach(ListViewItem row in list.Items)
            if(string.Equals((string)row.Tag,paths[0],StringComparison.OrdinalIgnoreCase)){
                row.Selected=true;row.EnsureVisible();break;
            }
    }
    void Commit(string msg) {
        try{shelf.Save();}catch(Exception ex){msg="未能保存到磁盘："+ex.Message;}
        Reload(msg);
    }
    void Reload(string msg) {
        list.BeginUpdate();list.Items.Clear();
        foreach(var item in shelf.Files) {
            string size="—",state="文件缺失";
            try {
                var file=new FileInfo(item.Key);
                if(file.Exists){size=(file.Length/1024.0).ToString("0.0")+" KB";state="本地文件";}
            }catch(IOException) {state="不可访问";}catch(UnauthorizedAccessException){state="不可访问";}
            list.Items.Add(new ListViewItem(new[]{Path.GetFileName(item.Key),size,state,item.Value})
                {Tag=item.Key,ToolTipText=item.Key});
        }
        list.EndUpdate();SelectItem();info.Text="共 "+shelf.Files.Count+" 个文件    "+msg;
    }
}
