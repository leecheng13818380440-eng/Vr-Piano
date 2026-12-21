#pragma once
#include <shellapi.h>
#include <commdlg.h>
#include <map>
#include <numeric>
#pragma comment(lib,"Shell32.lib")
#pragma comment(lib,"Comdlg32.lib")

namespace imports {
struct Note {int start,end,key,voice,digit=0,automatic=0;};
struct Score {
 vector<Note> notes;
 vector<PianoLeap::Pulse> grid;
 int shifted=0;
};
vector<fs::path> library;
fs::path folder;
wstring title(const fs::path& p){
 auto name=p.stem().wstring();
 if(name.size()>5&&name[4]==L'-')name.erase(0,5);
 return L"MIDI   "+name;
}
void catalog(){
 error_code ec;
 folder=root/"Imported";
 for(auto& f:fs::directory_iterator(folder,ec))
  if(f.is_regular_file()&&f.path().extension()==L".mid")library.push_back(f.path());
 sort(library.begin(),library.end());
 for(int i=0;i<int(library.size());i++)menu.push_back({6000+i,title(library[i])});
}
struct Reader {
 const unsigned char* p;size_t left;
 void skip(size_t n){
  if(n>left)throw runtime_error("MIDI 文件不完整");
  p+=n;left-=n;
 }
 unsigned get(int n=1){
  unsigned x=0;
  while(n--){skip(1);x=x*256+p[-1];}
  return x;
 }
 unsigned delta(){
  unsigned x=0;
  for(int i=0;i<4;i++){auto b=get();x=x*128+(b&127);if(b<128)return x;}
  throw runtime_error("MIDI 变长字段无效");
 }
};
string bytes(const fs::path& file){
 ifstream f(file,ios::binary|ios::ate);
 if(!f||f.tellg()<14||f.tellg()>16*1024*1024)throw runtime_error("请选择可读取的 MIDI 文件（不超过 16 MB）");
 string s(size_t(f.tellg()),0);f.seekg(0);
 if(!f.read(s.data(),s.size()))throw runtime_error("读取 MIDI 失败");
 return s;
}
// PPQ timing is shared by every track, including tempo-only conductor tracks.
Score parse(const string& data){
 Reader in{reinterpret_cast<const unsigned char*>(data.data()),data.size()};
 if(in.get(4)!=0x4d546864||in.get(4)!=6||in.get(2)>1)throw runtime_error("请使用标准 MIDI 0 型或 1 型文件");
 int tracks=in.get(2),ppq=in.get(2);
 if(!tracks||tracks>512||!ppq||ppq>32767)throw runtime_error("不支持该轨道数或 SMPTE 时间格式");
 struct Tempo {int micros=0,num=0,den=0;double time=0;};
 map<int,Tempo> clock;clock[0]={500000,4,4};
 vector<Note> raw;
 int eventCount=0;
 for(int track=0;track<tracks;track++){
  if(in.get(4)!=0x4d54726b)throw runtime_error("缺少 MIDI 音轨");
  auto length=in.get(4);Reader r{in.p,length};in.skip(length);
  int tick=0,status=0,active[16][128]={};
  while(r.left){
   unsigned dt=r.delta();
   if(++eventCount>1000000||dt>1000000000u-tick)throw runtime_error("曲目事件过多，请分段导入");
   tick+=dt;
   int a=r.get();
   if(a==255){
    status=0;int type=r.get();unsigned n=r.delta();
    if(type==81&&n==3){
     int us=r.get(3);if(us>0)clock[tick].micros=us;
    }else if(type==88&&n==4){
     int num=r.get(),power=r.get();r.skip(2);
     if(num&&power<=4){clock[tick].num=num;clock[tick].den=1<<power;}
    }else r.skip(n);
    if(type==47)break;
    continue;
   }
   if(a==240||a==247){status=0;r.skip(r.delta());continue;}
   if(a>=128){status=a;a=r.get();}
   if(status<128||status>=240||a>=128)throw runtime_error("无效的 MIDI 状态");
   int op=status>>4,ch=status&15;
   int b=op==12||op==13?0:r.get();
   if(b>=128)throw runtime_error("无效的 MIDI 数据");
   if(ch==9||(op!=8&&op!=9))continue;
   auto& index=active[ch][a];
   if(index){raw[index-1].end=tick;index=0;}
   if(op==9&&b){
    if(raw.size()>=40000)throw runtime_error("音符超过四万个，请分段导入");
    raw.push_back({tick,tick+max(1,ppq/2),a,track*16+ch});
    index=int(raw.size());
   }
  }
 }
 if(raw.empty())throw runtime_error("没有找到可演奏的音符（已忽略鼓通道）");
 int prev=0;Tempo state=clock[0];
 for(auto& [tick,t]:clock){
  state.time+=double(tick-prev)*state.micros/(ppq*1e6);
  if(t.micros)state.micros=t.micros;
  if(t.num){state.num=t.num;state.den=t.den;}
  t=state;prev=tick;
 }
 auto sec=[&](double tick){
  auto& [pos,t]=*std::prev(clock.upper_bound(int(tick)));
  return t.time+(tick-pos)*t.micros/(ppq*1e6);
 };
 sort(raw.begin(),raw.end(),[](auto& a,auto& b){return a.start<b.start;});
 Score result;
 int first=raw.front().start,stop=0;
 double zero=sec(first);
 map<pair<int,int>,Note> unique;
 int anchor=-10;
 for(auto n:raw){
  if(sec(n.end)-zero>1200)throw runtime_error("单曲超过 20 分钟，请分段导入");
  stop=max(stop,n.end);
  int t=int(lround((sec(n.start)-zero)*PianoLeap::fps));
  if(t-anchor>=3)anchor=t;
  n.start=anchor;n.end=max(anchor+2,int(lround((sec(n.end)-zero)*PianoLeap::fps)));
  if(n.key<28||n.key>100){
   result.shifted++;
   while(n.key<28)n.key+=12;
   while(n.key>100)n.key-=12;
  }
  auto& u=unique[{anchor,n.key}];
  if(n.end>u.end)u=n;
 }
 for(auto& pair:unique)result.notes.push_back(pair.second);
 for(double tick=first;tick<=stop+ppq;tick+=ppq*.25){
  if(result.grid.size()>100000)throw runtime_error("MIDI 节拍数据过长");
  auto& t=std::prev(clock.upper_bound(int(tick)))->second;
  result.grid.push_back({39/PianoLeap::fps+sec(tick)-zero,t.num,t.den});
 }
 return result;
}
using Group=vector<Note*>;
void assign(Score& score){
 map<int,pair<double,int>> voices;
 for(auto& n:score.notes){auto& v=voices[n.voice];v.first+=n.key;++v.second;}
 for(auto& [key,v]:voices)v.first/=v.second;
 double center[]={48,72};
 vector<Group> hands[2];
 for(size_t i=0,j;i<score.notes.size();i=j){
  j=i+1;while(j<score.notes.size()&&score.notes[j].start==score.notes[i].start)++j;
  int count=int(j-i),split=0;double best=1e10;
  if(count>10)throw runtime_error("同一时刻超过十个音，请先导出钢琴声部");
  for(int cut=max(0,count-5);cut<=min(5,count);cut++){
   double cost=0;
   for(int k=0;k<count;k++){
    int h=k>=cut;auto& n=score.notes[i+k];
    cost+=abs(n.key-center[h])+.22*abs(n.key-(h?72:48));
    if(voices.size()==2){
     double diff=voices.rbegin()->second.first-voices.begin()->second.first;
     if(abs(diff)>5&&h!=(voices[n.voice].first>min(voices.begin()->second.first,voices.rbegin()->second.first)))cost+=28;
    }else if(voices.size()==1&&count==1&&n.key>=60&&!h)cost+=3;
    int span=n.key-score.notes[i+(h?cut:0)].key;
    cost+=max(0,span-12)*25;
   }
   if(cost<best){best=cost;split=cut;}
  }
  for(int h=0;h<2;h++){
   Group g;for(int k=h?split:0;k<(h?count:split);k++)g.push_back(&score.notes[i+k]);
   if(g.empty())continue;
   center[h]=(g.front()->key+g.back()->key)*.5;
   hands[h].push_back(move(g));
  }
 }
 // Optimize a whole hand at a time, including future notes and thumb crossings.
 struct Option {array<int,5> digits{};double cost=0;int from=0;};
 for(int h=0;h<2;h++){
  auto& seq=hands[h];vector<vector<Option>> path(seq.size());
  for(size_t i=0;i<seq.size();i++){
   auto& g=seq[i];
   for(int mask=1;mask<32;mask++){
    Option opt;size_t count=0;
    for(int d=1;d<=5;d++)if(mask&(1<<(d-1)))opt.digits[count++]=h?d:6-d;
    if(count!=g.size())continue;
    for(size_t k=0;k<count;k++){
     int d=opt.digits[k];opt.cost+=abs(d-3)*.1;
     if((d==1||d==5)&&moon::black(g[k]->key))opt.cost+=.9;
     if(k)opt.cost+=abs(abs(d-opt.digits[k-1])-min(4.,(g[k]->key-g[k-1]->key)*.58));
    }
    if(i){
     double best=1e20;
     auto& before=seq[i-1];
     for(int z=0;z<int(path[i-1].size());z++){
      auto& old=path[i-1][z];double c=old.cost;
      int a=old.digits[0],b=opt.digits[0],dx=(g[0]->key-before[0]->key)*(h?1:-1);
      if(abs(dx)>10||g[0]->start-before[0]->start>60)c+=.4;
      else if(!dx)c+=a==b?0:.7;
      else if(dx*(b-a)>0)c+=abs(abs(b-a)-.58*abs(dx));
      else if((dx>0&&b==1&&a<5&&a>1)||(dx<0&&a==1&&b<5&&b>1))c+=1.55;
      else c+=5;
      for(size_t k=0;k<count;k++)for(size_t l=0;l<before.size();l++)
       if(opt.digits[k]==old.digits[l]&&before[l]->end>g[k]->start&&before[l]->key!=g[k]->key)c+=5;
      if(c<best){best=c;opt.from=z;}
     }
     opt.cost+=best;
    }
    path[i].push_back(opt);
   }
  }
  int best=0;
  if(!path.empty())for(int i=1;i<int(path.back().size());i++)if(path.back()[i].cost<path.back()[best].cost)best=i;
  for(size_t i=seq.size();i-->0;){
   auto& opt=path[i][best];
   for(size_t k=0;k<seq[i].size();k++)seq[i][k]->automatic=seq[i][k]->digit=5*h+opt.digits[k];
   best=opt.from;
  }
 }
}
void validate(const Score& score){
 int tick=-1;unsigned used=0;
 for(auto& n:score.notes){
  if(tick!=n.start){tick=n.start;used=0;}
  if(n.digit<1||n.digit>10||used&(1u<<n.digit))throw runtime_error("同组指法冲突");
  used|=1u<<n.digit;
 }
}
Score read(const fs::path& file){
 Score s=parse(bytes(file));assign(s);
 ifstream in(file.wstring()+L".digits");
 if(in){
  int row,d;
  while(in>>row>>d){
   if(row<0||row>=int(s.notes.size()))throw runtime_error("指法记录不匹配");
   s.notes[row].digit=d;
  }
  if(!in.eof())throw runtime_error("指法记录损坏");
 }
 validate(s);return s;
}
void save(const fs::path& file,const Score& s){
 validate(s);
 auto dest=file.wstring()+L".digits",temp=dest+L".tmp";
 ofstream out(temp,ios::trunc);
 for(size_t i=0;i<s.notes.size();i++)if(s.notes[i].digit!=s.notes[i].automatic)out<<i<<" "<<s.notes[i].digit<<"\n";
 out.close();
 if(!out||!MoveFileExW(temp.c_str(),dest.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))
  throw runtime_error("无法保存指法，请检查练习室目录权限和磁盘空间");
}
void change(Score& s,int index,int digit){
 auto& target=s.notes.at(index);
 for(auto& n:s.notes)if(n.start==target.start){
  if(!digit)n.digit=n.automatic;
  else if(n.digit==digit)n.digit=target.digit;
 }
 if(digit)target.digit=digit;
 validate(s);
}
void build(PianoLeap& clip,const Score& s){
 auto notes=s.notes;
 int next[128]={};
 for(size_t i=notes.size();i-->0;){
  auto& n=notes[i];
  for(int k:{n.key,n.digit}){
   if(next[k])n.end=min(n.end,next[k]-1);
   next[k]=n.start;
  }
 }
 clip.sixteenths=s.grid;
 course::animateEvents(clip,int(notes.size()),[&](int i,int& t,int& end,int& k,int& d){
  auto& n=notes[i];t=n.start;end=n.end;k=n.key;d=n.digit;
 });
}
}
