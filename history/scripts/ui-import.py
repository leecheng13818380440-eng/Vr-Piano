from pathlib import Path
def edit(n,changes):
 p=Path('MidiTests')/n
 t=p.read_text()
 for a,b in changes:
  assert a in t,a
  t=t.replace(a,b)
 p.write_text(t)
edit('BuildRelay.ps1',[('"$PSScriptRoot\\FileShelf.cs"', '"$PSScriptRoot\\FileShelf.cs" "$PSScriptRoot\\Practice.cs"')])
edit('Relay.cs',[('MIDI 文件登记…','导入 MIDI…'),('仅登记，不发送到头显','练习列表和头显控制'),('using(var dialog=new ShelfWindow(Path.Combine(folder,"pending-v1.txt")))', '''IPAddress target;
                if(relay==null || !IPAddress.TryParse(address.Text.Trim(),out target) || !Private(target)){
                    MessageBox.Show("请先开始转发并确认头显地址"); return;
                }
                using(var dialog=new ShelfWindow(Path.Combine(folder,"pending-v1.txt"),target.ToString()))''')])
edit('FileShelf.cs',[('public ShelfWindow(string index) {','''readonly string target;
    readonly CheckBox allowed=new CheckBox();
    readonly Button send=new Button();
    readonly Panel controls=new Panel();
    bool busy;
    public ShelfWindow(string index,string host=null) {
        target=host;'''),('MIDI 文件登记','MIDI 练习'),('Size(740,456)','Size(740,565)'),('待确认文件','MIDI 练习库'),('可拖入多个文件。只在本机登记路径和备注，不读取音符或发送到头显。','选择或拖入 .mid / .midi 文件。发送后头显暂停在起点，默认开启弹对才继续。'),('info.SetBounds(24,394,692,50);','''allowed.SetBounds(24,386,685,30);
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
        info.SetBounds(24,489,692,67);'''),
('        Reload("选择文件后可编辑备注，悬停查看完整路径。");','''        Reload("头显保持在前台。练习仅保留在本次应用会话中。");'''),
('    void SelectItem() {','''    async void Run(int op) {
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
        allowed.Checked=false;send.Enabled=false;'''),
('        note.Enabled=save.Enabled=remove.Enabled=selected!=null;', '        allowed.Enabled=note.Enabled=save.Enabled=remove.Enabled=selected!=null;'),
('        Commit("新增 "+n+" 个，跳过 "+(paths.Length-n)+" 个重复、缺失或格式不符的文件。");','''        Commit("新增 "+n+" 个，跳过 "+(paths.Length-n)+" 个重复、缺失或格式不符的文件。");
        if(paths.Length>0)foreach(ListViewItem row in list.Items)
            if(string.Equals((string)row.Tag,paths[0],StringComparison.OrdinalIgnoreCase)){
                row.Selected=true;row.EnsureVisible();break;
            }'''),('state="待确认";','state="本地文件";')])

