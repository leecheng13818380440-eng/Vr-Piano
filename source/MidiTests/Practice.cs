using System;
using System.IO;
using System.Net;
using System.Net.Sockets;
using System.Text;
using System.Collections.Generic;

sealed class Practice {
    public sealed class Hit {public int start,end,key,part;}
    public List<Hit> notes=new List<Hit>();
    public int skipped;
    sealed class Event {
        public long tick; public int order,tempo,key,id,part; public bool on;
    }
    sealed class Reader {
        public byte[] data;public int pos,limit;
        public int Read(){if(pos>=limit)throw new InvalidDataException("MIDI 数据不完整");return data[pos++];}
        public int Value(){int b=Read();if(b>127)throw new InvalidDataException("无效的数据字节");return b;}
        public int Short(){return Read()*256+Read();}
        public int Long(){return checked(Short()*65536+Short());}
        public int Var(){
            int n=0;
            for(int i=0;i<4;i++){int v=Read();n=(n<<7)|(v&127);if(v<128)return n;}
            throw new InvalidDataException("无效的事件长度");
        }
        public void Skip(int n){if(n<0||n>limit-pos)throw new InvalidDataException("数据块越界");pos+=n;}
    }
    public static Practice Load(string path){
        byte[] data;
        using(var stream=File.OpenRead(path)){
            if(stream.Length<14 || stream.Length>8388608)throw new InvalidDataException("文件不完整或超过 8 MB");
            using(var br=new BinaryReader(stream))data=br.ReadBytes((int)stream.Length);
        }
        var r=new Reader{data=data,limit=data.Length};
        if(r.Long()!=0x4d546864)throw new InvalidDataException("文件没有标准 MIDI 头");
        int len=r.Long(),fmt=r.Short(),tracks=r.Short(),ppq=r.Short();
        if(len<6||fmt>1||tracks<1||tracks>256||(fmt==0&&tracks!=1)||ppq==0||ppq>=32768)
            throw new InvalidDataException("支持标准 MIDI 0/1 型，PPQ 时间轴，最多 256 轨");
        r.Skip(len-6);
        var events=new List<Event>();
        for(int t=0;t<tracks;t++){
            r.limit=data.Length;
            if(r.Long()!=0x4d54726b)throw new InvalidDataException("缺少 MTrk 音轨");
            int size=r.Long();
            if(size>r.limit-r.pos)throw new InvalidDataException("音轨被截断");
            r.limit=r.pos+size;
            int running=0;long tick=0;
            while(r.pos<r.limit){
                tick+=r.Var();
                int status=r.Read();
                if(status<128){if(running==0)throw new InvalidDataException("缺少状态字节");status=running;r.pos--;}
                running=status<240?status:0;
                if(events.Count>=200000)throw new InvalidDataException("事件过多");
                if(status==255){
                    int meta=r.Read(),n=r.Var();
                    if(meta==47){if(n!=0)throw new InvalidDataException("无效的音轨结束标记");r.pos=r.limit;break;}
                    if(meta==81 && n==3){
                        int tempo=r.Read()*65536+r.Short();
                        if(tempo==0)throw new InvalidDataException("速度数据无效");
                        events.Add(new Event{tick=tick,order=events.Count,tempo=tempo});
                    }else r.Skip(n);
                    continue;
                }
                if(status==240||status==247){r.Skip(r.Var());continue;}
                if(status>=240)throw new InvalidDataException("不支持的系统事件");
                int type=status>>4,ch=status&15;
                int k=r.Value(),v=(type==12||type==13)?0:r.Value();
                if(type==8||type==9)events.Add(new Event{tick=tick,order=events.Count,key=k,
                    id=(t*16+ch)*128+k,part=t,on=type==9&&v!=0});
            }
        }
        events.Sort((a,b)=>a.tick==b.tick?a.order.CompareTo(b.order):a.tick.CompareTo(b.tick));
        var result=new Practice();
        var active=new Dictionary<int,Queue<Hit>>();
        long last=0;double ms=0;int rate=500000;
        foreach(var e in events){
            ms+=(e.tick-last)*(double)rate/ppq/1000.0;last=e.tick;
            if(ms>7200000)throw new InvalidDataException("时长超过两小时");
            if(e.tempo>0){rate=e.tempo;continue;}
            if(e.key<28 || e.key>100 || (e.id/128)%16==9){if(e.on)result.skipped++;continue;}
            Queue<Hit> q;
            if(!active.TryGetValue(e.id,out q))active[e.id]=q=new Queue<Hit>();
            if(e.on){
                if(result.notes.Count>=12000)throw new InvalidDataException("练习超过 12000 个音符");
                var h=new Hit{key=e.key,start=(int)Math.Round(ms),part=e.part};
                result.notes.Add(h);q.Enqueue(h);
            }else if(q.Count>0){
                var h=q.Dequeue();h.end=Math.Max(h.start+1,(int)Math.Round(ms));
            }
        }
        if(result.notes.Count==0)throw new InvalidDataException("没有 P-121 范围内可用的非打击乐按键");
        foreach(var h in result.notes)if(h.end<=h.start||h.end>7200000)
            throw new InvalidDataException("存在未结束的按键，请检查原文件");
        int first=result.notes[0].start;
        foreach(var h in result.notes){h.start-=first;h.end-=first;}
        return result;
    }
    static void Int(Stream s,int n) {
        for(int i=24;i>=0;i-=8)s.WriteByte((byte)(n>>i));
    }
    public static string Send(string target,int op,Practice p){
        using(var c=new TcpClient(AddressFamily.InterNetwork)){
            var task=c.ConnectAsync(IPAddress.Parse(target),39422);
            if(!task.Wait(3200))throw new IOException("连接超时，请戴上头显并打开 piARno MIDI");
            c.ReceiveTimeout=5500;c.SendTimeout=4000;
            using(var s=c.GetStream())using(var packet=new MemoryStream()){
                packet.Write(PairId.Id,0,16);packet.WriteByte((byte)op);
                Int(packet,p==null?0:p.notes.Count);
                if(p!=null)foreach(var h in p.notes){
                    Int(packet,h.start);Int(packet,h.end);packet.WriteByte((byte)h.key);packet.WriteByte((byte)h.part);
                }
                packet.WriteTo(s);
                var line=new StringBuilder();
                while(line.Length<200){int ch=s.ReadByte();if(ch<0||ch==10)break;line.Append((char)ch);}
                var reply=line.ToString();
                if(!reply.StartsWith("OK "))throw new IOException("头显未确认，请将应用切换到前台并重试");
                if(p!=null && !reply.StartsWith("OK "+p.notes.Count+" "))throw new IOException("接收数量不一致");
                return reply;
            }
        }
    }
}
