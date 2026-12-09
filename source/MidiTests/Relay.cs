using System;
using System.Collections.Generic;
using System.Drawing;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Runtime.InteropServices;
using System.Threading;
using System.Windows.Forms;
using System.Diagnostics;

sealed class Relay : IDisposable {
    [StructLayout(LayoutKind.Sequential,CharSet=CharSet.Unicode)]
    struct Caps {
        public ushort mid,pid; public uint version;
        [MarshalAs(UnmanagedType.ByValTStr,SizeConst=32)] public string name;
        public uint support;
    }
    delegate void Callback(IntPtr h,uint msg,UIntPtr instance,UIntPtr param,UIntPtr time);
    [DllImport("winmm.dll")] static extern uint midiInGetNumDevs();
    [DllImport("winmm.dll")] static extern uint midiInGetDevCapsW(UIntPtr i,out Caps caps,uint size);
    [DllImport("winmm.dll")] static extern uint midiInOpen(out IntPtr h,uint i,Callback cb,UIntPtr data,uint flags);
    [DllImport("winmm.dll")] static extern uint midiInStart(IntPtr h);
    [DllImport("winmm.dll")] static extern uint midiInStop(IntPtr h);
    [DllImport("winmm.dll")] static extern uint midiInReset(IntPtr h);
    [DllImport("winmm.dll")] static extern uint midiInClose(IntPtr h);
    readonly Callback callback;
    readonly object sync=new object();
    readonly Queue<byte[]> queue=new Queue<byte[]>();
    readonly AutoResetEvent signal=new AutoResetEvent(false);
    readonly int[] channels=new int[128];
    readonly byte[] keys=new byte[16];
    readonly Thread worker;
    readonly IPEndPoint dest;
    readonly long session=DateTime.UtcNow.Ticks;
    readonly Stopwatch clock=Stopwatch.StartNew();
    volatile bool quit;
    public volatile bool piano;
    public volatile int down,up,ackDown,ackUp,acks;
    long lastAck=-10000;
    public bool Linked {get {return clock.ElapsedMilliseconds-Interlocked.Read(ref lastAck)<1400;}}
    public volatile string error="";
    IntPtr handle;
    public Relay(IPAddress ip) {
        callback=Receive;
        dest=new IPEndPoint(ip,39421);
        worker=new Thread(Run){IsBackground=true}; worker.Start();
    }
    static int Find() {
        for(uint i=0;i<midiInGetNumDevs();++i) {
            Caps c;
            if(midiInGetDevCapsW((UIntPtr)i,out c,(uint)Marshal.SizeOf(typeof(Caps)))==0 &&
               (c.name.IndexOf("Digital Piano",StringComparison.OrdinalIgnoreCase)>=0 ||
                c.name.IndexOf("P-121",StringComparison.OrdinalIgnoreCase)>=0)) return (int)i;
        }
        return -1;
    }
    void Open(int index) {
        if(index<0) {error="等待 Digital Piano";return;}
        if(midiInOpen(out handle,(uint)index,callback,UIntPtr.Zero,0x30000)!=0) {
            handle=IntPtr.Zero; error="钢琴端口被占用，正在重试";return;
        }
        piano=true;
        if(midiInStart(handle)!=0) {Close();error="启动 MIDI 失败";return;}
        error="";
    }
    void Close() {
        piano=false;
        if(handle!=IntPtr.Zero) {
            midiInStop(handle); midiInReset(handle); midiInClose(handle);handle=IntPtr.Zero;
        }
        lock(sync) {Array.Clear(keys,0,16);Array.Clear(channels,0,128);queue.Clear();}
    }
    void Receive(IntPtr h,uint msg,UIntPtr inst,UIntPtr param,UIntPtr time) {
        if((msg!=963 && msg!=972)||quit||!piano)return;
        int raw=unchecked((int)param.ToUInt64()), kind=raw&240, note=(raw>>8)&127;
        int mask=1<<(raw&15);
        lock(sync) {
            bool changed=false;
            if(kind==128||kind==144) changed=Set(note,mask,kind==144 && ((raw>>16)&127)!=0);
            else if(kind==176 && (note==120||note>=123)) {
                for(int i=0;i<128;i++) changed|=Set(i,mask,false);
            } else if((raw&255)==255) {
                for(int i=0;i<128;i++) changed|=Set(i,-1,false);
            }
            if(!changed)return;
            if(queue.Count>=256)queue.Clear();
            queue.Enqueue((byte[])keys.Clone());
            signal.Set();
        }
    }
    bool Set(int n,int mask,bool pressed) {
        int prev=channels[n];
        channels[n]=pressed ? prev|mask : prev&~mask;
        if((prev==0)==(channels[n]==0))return false;
        if(channels[n]!=0){keys[n/8]|=(byte)(1<<(n%8));down++;}
        else {keys[n/8]&=(byte)~(1<<(n%8));up++;}
        return true;
    }
    void Run() {
        try {
            using(var udp=new UdpClient(AddressFamily.InterNetwork)) {
                udp.Connect(dest);udp.Client.Blocking=false;
                byte[] packet=new byte[49];PairId.Id.CopyTo(packet,0);BitConverter.GetBytes(session).CopyTo(packet,16);
                long seq=0,lastSeq=0,check=0;
                while(!quit) {
                    if(clock.ElapsedMilliseconds>=check) {
                        int index=Find();
                        if(piano && index<0) Close();
                        if(!piano) Open(index);
                        check=clock.ElapsedMilliseconds+2000;
                    }
                    bool more,edge;
                    lock(sync) {
                        edge=queue.Count>0;
                        (edge?queue.Dequeue():keys).CopyTo(packet,32);
                        more=queue.Count>0;
                    }
                    packet[48]=(byte)(piano?1:0);
                    BitConverter.GetBytes(++seq).CopyTo(packet,24);
                    try {
                        udp.Send(packet,packet.Length);
                        if(edge) udp.Send(packet,packet.Length); // receiver deduplicates by sequence
                        while(udp.Available>0) {
                            IPEndPoint remote=null;
                            byte[] r=udp.Receive(ref remote);
                            if(r.Length!=40 || BitConverter.ToInt64(r,16)!=session)continue;
                            long got=BitConverter.ToInt64(r,24);
                            if(got<=lastSeq || got>seq)continue;
                            bool ok=true;
                            for(int i=0;i<16;++i) if(r[i]!=packet[i])ok=false;
                            if(!ok)continue;
                            lastSeq=got;
                            ackDown=BitConverter.ToInt32(r,32);ackUp=BitConverter.ToInt32(r,36);
                            Interlocked.Exchange(ref lastAck,clock.ElapsedMilliseconds);acks++;
                        }
                    }catch(SocketException) {}
                    if(!more)signal.WaitOne(35);
                }
                Array.Clear(packet,32,17);
                BitConverter.GetBytes(++seq).CopyTo(packet,24);
                udp.Send(packet,packet.Length);
            }
        } catch(Exception ex){error=ex.Message;}
        finally {Close();}
    }
    public void Dispose(){quit=true;signal.Set();if(worker.Join(1800))signal.Dispose();}
}

class Window : Form {
    Relay relay;
    TextBox address;
    Label device,network,counters;
    Button toggle;
    string statusPath;
    readonly Color ink=Color.FromArgb(22,42,60), green=Color.FromArgb(0,120,93);
    Label Row(string text,int y,int size) {
        Label l=new Label{Text=text,AutoSize=false,Left=24,Top=y,Width=434,Height=34,
            ForeColor=ink,Font=new Font("Microsoft YaHei UI",size,FontStyle.Regular)};
        Controls.Add(l);return l;
    }
    public Window(string[] args) {
        if(args.Length>1)statusPath=args[1];
        Text="piARno   |   Wi-Fi MIDI";BackColor=Color.White;
        Font=new Font("Microsoft YaHei UI",10);AutoScaleMode=AutoScaleMode.Dpi;
        ClientSize=new Size(486,366);FormBorderStyle=FormBorderStyle.FixedSingle;
        MaximizeBox=false;StartPosition=FormStartPosition.CenterScreen;
        Row("P-121    →    Quest 2",18,16);
        Row("头显的局域网 IPv4 地址",66,10);
        address=new TextBox{Left=24,Top=98,Width=277,Text=args.Length>0?args[0]:"192.168.1.8",Font=new Font("Segoe UI",13)};
        toggle=new Button{Left=315,Top=95,Width=142,Height=37,BackColor=green,ForeColor=Color.White,FlatStyle=FlatStyle.Flat};
        toggle.FlatAppearance.BorderSize=0;
        Controls.Add(address);Controls.Add(toggle);
        device=Row("",155,11);network=Row("",192,11);counters=Row("",229,10);
        var shelf=new Button{Text="导入 MIDI…",Left=24,Top=265,Width=167,Height=38,FlatStyle=FlatStyle.Flat,ForeColor=green};
        shelf.Click+=(s,e)=>{
            try {
                string folder=Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData),"piARno");
                IPAddress target;
                if(relay==null || !IPAddress.TryParse(address.Text.Trim(),out target) || !Private(target)){
                    MessageBox.Show("请先开始转发并确认头显地址"); return;
                }
                using(var dialog=new ShelfWindow(Path.Combine(folder,"pending-v1.txt"),target.ToString())) dialog.ShowDialog(this);
            } catch(Exception ex){ MessageBox.Show(this,ex.Message,"无法打开文件登记"); }
        };
        Controls.Add(shelf);
        var hint=Row("练习列表和头显控制",274,9);
        hint.Left=207;hint.Width=254;hint.ForeColor=Color.SlateGray;
        Row("最小化后继续转发，关闭窗口即停止。",322,9).ForeColor=Color.SlateGray;
        toggle.Click+=(s,e)=>Switch();
        FormClosed+=(s,e)=>{if(relay!=null)relay.Dispose();};
        var timer=new System.Windows.Forms.Timer{Interval=500};
        timer.Tick+=(s,e)=>RefreshStatus();timer.Start();
        Switch();
    }
    void Switch() {
        if(relay!=null){relay.Dispose();relay=null;}
        else {
            IPAddress ip;
            if(!IPAddress.TryParse(address.Text.Trim(),out ip)||!Private(ip)){
                MessageBox.Show("请填写头显的局域网 IPv4 地址");toggle.Text="开始转发";return;
            }
            relay=new Relay(ip);
        }
        address.Enabled=relay==null;
        toggle.Text=relay==null?"开始转发":"停止转发";
        RefreshStatus();
    }
    bool Private(IPAddress ip) {
        byte[] b=ip.GetAddressBytes();
        return b.Length==4 && (b[0]==10 || (b[0]==192 && b[1]==168) || (b[0]==172 && b[1]>=16 && b[1]<=31));
    }
    void RefreshStatus() {
        string state="stopped";
        if(relay==null){device.Text="已停止";network.Text=counters.Text="";}
        else {
            device.Text=relay.piano?"钢琴    Digital Piano 已连接":relay.error;
            device.ForeColor=relay.piano?green:ink;
            network.Text=relay.Linked?"头显    已收到 Wi-Fi 回执":"头显    等待回执，请戴上头显打开 piARno MIDI";
            network.ForeColor=relay.Linked?green:ink;
            counters.Text=String.Format("按下 / 松开    电脑累计 {0} / {1}    头显本次 {2} / {3}",relay.down,relay.up,relay.ackDown,relay.ackUp);
            state=String.Format("piano={0} linked={1} sentKeys={2}/{3} receivedKeys={4}/{5} acks={6}",relay.piano,relay.Linked,relay.down,relay.up,relay.ackDown,relay.ackUp,relay.acks);
        }
        if(statusPath!=null)try{File.WriteAllText(statusPath,state);}catch(IOException){}
    }
    [STAThread] static void Main(string[] args) {
        bool first;
        using(var mutex=new Mutex(true,"Local\\PiarnoP121WifiRelay",out first)) {
            if(!first){MessageBox.Show("转发程序已在运行，请查看任务栏。");return;}
            Application.EnableVisualStyles();Application.SetCompatibleTextRenderingDefault(false);
            Application.Run(new Window(args));
        }
    }
}
