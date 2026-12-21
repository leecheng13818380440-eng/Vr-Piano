#pragma once
// Course positions refer to stable catalog IDs; recordings are shared with the original menus.
namespace course {
struct Unit {int op,first;const wchar_t* goal;vector<int> warmup;};
const Unit units[]={
 {599,1,L"五指找键，跟着指号弹",{2000,1000,1001,1002,2001,1003}},
 {599,11,L"左右手分句，先唱再弹",{2003,2004,2002,2006,2007,2005,3000}},
 {599,21,L"看清节拍，双手齐落",{2008,2009,2010,3001,3002}},
 {599,31,L"区分级进与跳进",{2011,2012,1008,1009,1010,1011}},
 {599,41,L"手指回转，力度均匀",{1004,1005,1006,1007,3003}},
 {599,51,L"拇指换位，保持连贯",{2013,1012,1013,1014}},
 {599,61,L"音阶上行，提前换指",{2014,1016,1017,1018}},
 {599,71,L"下行时留意左右手指序",{1019,1020,1021,1022,1023}},
 {599,81,L"分解和弦，听清低音",{2015,3004,1015}},
 {599,91,L"跳进前先看落点",{1024,1025,1026,1027}},
 {849,1,L"琶音折返，转向不抢拍",{1028,1029,1030,1031}},
 {849,11,L"和弦换位，找到共同音",{1032,1033,1034,1035,3005,3006}},
 {849,21,L"换指接力，保持节奏",{1036,1037,1038,3007}},
 {299,1,L"先慢练，每四音一组",{1036,1037,1038}},
 {299,11,L"左右手互换，旋律突出",{3009,3008}},
 {299,21,L"难点循环，逐步提速",{1031,1035,3010}},
 {299,31,L"连贯演奏，控制强弱",{1006,1038,3010}}
};
struct Step {int index,unit;};
vector<Step> route;
int at(int index){
 for(int i=0;i<int(route.size());++i)if(route[i].index==index)return i;
 return -1;
}
wstring range(int u){
 auto& a=units[u];
 return to_wstring(a.op)+L"  "+to_wstring(a.first)+L"–"+to_wstring(a.first+9);
}
fs::path path(int op,int n){return root/"Czerny"/(to_string(op)+"-"+to_string(n)+".study");}
struct Info {int bpm,num,den,count,printed,shift,midi;};
Info header(istream& in){
 Info a{};
 if(!(in>>a.bpm>>a.num>>a.den>>a.count>>a.printed>>a.shift>>a.midi)||a.bpm<30||a.bpm>240||
    a.num<1||a.num>12||(a.den!=4&&a.den!=8)||a.count<1||a.count>12000)throw runtime_error("Invalid Czerny score");
 return a;
}
void catalog(){
 for(int u=0;u<int(size(units));u++){
  auto& a=units[u];
  for(int id:a.warmup)for(int i=0;i<int(menu.size());i++)if(menu[i].id==id)route.push_back({i,u});
  for(int n=a.first;n<a.first+10;n++){
   ifstream in(path(a.op,n));
   if(!in)continue;
   auto info=header(in);
   route.push_back({int(menu.size()),u});
   menu.push_back({5000+u*10+n-a.first,to_wstring(a.op)+L"  第 "+to_wstring(n)+L" 首  "+
     (info.midi?L"MIDI 待校":L"谱面指法＋补全")+(info.shift?L" · 移八度":L"")});
  }
 }
}
template<class Event> void animateEvents(PianoLeap& clip,int count,Event event){
 vector<moon::Shape> poses[2];
 int last[128]={},prev=-1;
 constexpr int lead=39;
 auto ms=[](int frame){return int(lround(frame*1000./PianoLeap::fps));};
 for(int i=0;i<count;i++){
  int t,end,k,d;
  event(i,t,end,k,d);
  if(t<prev||t>=end||end>73000||k<28||k>100||d<1||d>10||last[k]>t||last[d]>t)
   throw runtime_error("Invalid note event");
  prev=t;last[k]=last[d]=end;
  int h=(d-1)/5,f=(d-1)%5;
  auto& seq=poses[h];
  if(seq.empty()||seq.back().ms!=ms(t)){
   moon::Shape s{};s.ms=ms(t);
   if(!seq.empty())for(int j=0;j<5;j++)if(seq.back().release[j]>s.ms){
    s.key[j]=seq.back().key[j];s.release[j]=seq.back().release[j];
   }
   seq.push_back(s);
  }
  auto& s=seq.back();s.key[f]=k;s.release[f]=ms(end);s.repeat|=1u<<f;
  if(clip.frames.size()<lead+end)clip.frames.resize(lead+end);
  for(int n=lead+t;n<lead+end;n++){
   auto& frame=clip.frames[n];frame.keys.set(k);frame.finger[k]=BYTE(d);frame.mask[h]|=1u<<f;
  }
 }
 clip.frames.resize(clip.frames.size()+lead);
 animateScore(clip,poses,ms(int(clip.frames.size())-lead));
}
void load(PianoLeap& clip,int id){
 auto& a=units[(id-5000)/10];
 ifstream in(path(a.op,a.first+id%10));
 auto info=header(in);
 animateEvents(clip,info.count,[&](int,int& t,int& end,int& k,int& d){
  if(!(in>>t>>end>>k>>d))throw runtime_error("Invalid Czerny event");
 });
 constexpr int lead=39;
 for(int i=0;lead+i*900./info.bpm<=clip.frames.size();i++)
  clip.sixteenths.push_back({(lead+i*900./info.bpm)/clip.fps,info.num,info.den});
 }
}
