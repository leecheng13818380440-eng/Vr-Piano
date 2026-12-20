#pragma once
namespace harmony {
const wchar_t* name(int key){
 static const wchar_t* pc[]={L"C",L"C#",L"D",L"D#",L"E",L"F",L"F#",L"G",L"G#",L"A",L"A#",L"B"};
 return pc[key%12];
}
struct Shape {unsigned mask;const wchar_t* suffix;const wchar_t* quality;};
constexpr unsigned intervals(std::initializer_list<int> steps){
 unsigned mask=1;
 for(int n:steps)mask|=1u<<n;
 return mask;
}
constexpr Shape shapes[]={
 {intervals({4,7}),L"",L"大三和弦"},{intervals({3,7}),L"m",L"小三和弦"},
 {intervals({3,6}),L"dim",L"减三和弦"},{intervals({4,8}),L"aug",L"增三和弦"},
 {intervals({2,7}),L"sus2",L"挂二和弦"},{intervals({5,7}),L"sus4",L"挂四和弦"},
 {intervals({4,7,10}),L"7",L"属七和弦"},{intervals({4,7,11}),L"maj7",L"大七和弦"},
 {intervals({3,7,10}),L"m7",L"小七和弦"},{intervals({3,6,10}),L"m7b5",L"半减七和弦"},
 {intervals({3,6,9}),L"dim7",L"减七和弦"},{intervals({3,7,11}),L"mMaj7",L"小大七和弦"},
 {intervals({4,7,9}),L"6",L"大六和弦"},{intervals({3,7,9}),L"m6",L"小六和弦"},
 {intervals({2,4,7}),L"add9",L"加九和弦"},{intervals({2,3,7}),L"madd9",L"小加九和弦"},
 {intervals({2,4,7,10}),L"9",L"属九和弦"},{intervals({2,4,7,11}),L"maj9",L"大九和弦"},
 {intervals({2,3,7,10}),L"m9",L"小九和弦"}
};
struct Reading {wstring title,detail;};
Reading read(const Keys& keys){
 int low=-1,high=-1;
 unsigned pcs=0;
 for(int k=0;k<int(keys.size());++k)if(keys[k]){
  if(low<0)low=k;
  high=k;pcs|=1u<<(k%12);
 }
 if(low<0)return {L"—",L""};
 if(low==high)return {wide(pitch(low)),L"单音"};
 if(keys.count()==2){
  static const wchar_t* span[]={L"",L"小二度",L"大二度",L"小三度",L"大三度",L"纯四度",L"三全音",L"纯五度",L"小六度",L"大六度",L"小七度",L"大七度",L"纯八度"};
  int d=high-low;
  return {d<=12?wstring(span[d]):d%12==0?to_wstring(d/12)+L" 个八度":to_wstring(d)+L" 半音",wide(pitch(low))+L" + "+wide(pitch(high))};
 }
 // Exact pitch-class sets only. Prefer the bass as root for ambiguous sets (C6 / Am7).
 for(int i=0;i<12;i++){
  int root=(low+i)%12;
  unsigned mask=((pcs|(pcs<<12))>>root)&4095u;
  for(auto& s:shapes)if(mask==s.mask){
   wstring symbol=wstring(name(root))+s.suffix;
   if(i)symbol+=wstring(L"/")+name(low);
   return {symbol,s.quality};
  }
 }
 return {to_wstring(keys.count())+L" 音同奏",L""};
}
struct Sequence {wstring title,quality,notes;};
Sequence sequence(const History& history,double time){
 Sequence result;
 if(!history.count||time-history.groups[history.count-1].time>History::gap)return result;
 Keys keys;
 int first=history.count-1;
 // Longest matching suffix: a seventh extends the triad, unrelated earlier notes fall away.
 for(int i=first;i>=0;i--){
  auto& g=history.groups[i];
  if(history.groups[history.count-1].time-g.time>History::span)break;
  keys|=g.keys;
  if(i==history.count-1||keys.count()<3)continue;
  auto chord=read(keys);
  if(chord.detail.empty())continue;
  result.title=chord.title;result.quality=chord.detail;first=i;
 }
 // Show the two most recent attacks while a third tone is still missing.
 if(result.title.empty()){
  if(first==0&&history.groups[first].keys.count()>1)return result;
  first=max(0,first-1);
 }
 unsigned seen=0;
 for(int i=first;i<history.count;i++)for(int k=0;k<int(keys.size());k++){
  unsigned bit=1u<<(k%12);
  if(!history.groups[i].keys[k]||(seen&bit))continue;
  if(seen)result.notes+=L" · ";
  result.notes+=name(k);seen|=bit;
 }
 return result;
}
Sequence recent(){
 if(follow)return sequence(played,GetTickCount64()*.001);
 // Demo uses score time so pause and scrubbing do not collect unrelated notes.
 auto& j=song->judge;auto& c=song->clip;
 size_t end=upcomingIndex();
 History demo;
 for(size_t i=end>demo.groups.size()?end-demo.groups.size():0;i<end;i++)
  demo.add(double(j.onset(i))/c.fps,j.groupKeys(i));
 return sequence(demo,c.cursor/c.fps);
}
void draw(float y,const Prompt& now,const Prompt& next){
 using namespace studio;
 box(0,y,W,44,0,0x11243a);
 box(0,y,W,1,0,0x29435c);
 y+=22;
 auto label=[&](float x,const wchar_t* title,const Keys& keys,Color tint){
  auto a=read(keys);
  text(x,y,title,13,muted,0);
  text(x+60,y,a.title,17,tint,0,92);
  text(x+159,y,a.detail,14,white,0,105);
 };
 label(20,L"谱面",now.keys,green);
 label(562,L"实际按下",held,0xffce76);
 label(1156,L"下一组",next.keys,0x90cfff);
 for(float x:{552.f,832.f,1144.f})box(x,y-11,1,22,0,0x36506a);
 auto seq=recent();
 text(846,y,follow?L"分解和弦":L"示范分解",13,muted,0);
 if(seq.title.empty()){
  text(922,y,seq.notes.empty()?L"—":seq.notes,15,muted,0,205);
 }else{
  text(921,y,seq.title,19,0xd5b3ff,0,98);
  text(1028,y-9,seq.quality,13,white,0,110);
  text(1028,y+9,seq.notes,13,0xd5b3ff,0,110);
 }
 int n=int(now.keys.count()),i=0;
 float step=min(52.f,260.f/max(1,n));
 for(int k=28;k<=100;k++)if(now.keys[k]){
  float x=286+i++*step;
  Color tint=now.side[k]?0x60ceff:0xff83b2;
  bool hit=follow&&!song->judge.missing()[k];
  box(x,y-13,step-4,26,5,hit?green:tint);
  if(sharp(k))box(x+1.5f,y-11.5f,step-7,23,4,ground);
  text(x+(step-4)/2,y,wide(pitch(k)),14,sharp(k)?(hit?green:tint):ground,.5f,step-7);
 }
}
void test(){
 History h;
 auto add=[&](double t,int k){h.add(t,Keys{}.set(k));};
 add(0,60);add(.01,64);add(.02,67);
 if(!sequence(h,.1).title.empty())throw runtime_error("simultaneous chord");
 add(3,60);add(4,64);
 if(sequence(h,4).notes!=L"C · E")throw runtime_error("pending arpeggio");
 add(5,67);
 if(sequence(h,5).title!=L"C"||sequence(h,5).notes!=L"C · E · G")throw runtime_error("broken triad");
 add(6,71);
 if(sequence(h,6).title!=L"Cmaj7"||!sequence(h,9).title.empty())throw runtime_error("extended arpeggio");
 add(10,67);add(11,63);add(12,60);
 if(sequence(h,12).title!=L"Cm")throw runtime_error("descending arpeggio");
 add(16,60);add(17,72);add(18,64);
 if(!sequence(h,18).title.empty())throw runtime_error("octave false positive");
 auto expect=[](std::initializer_list<int> notes,const wchar_t* want){
  Keys keys;for(int k:notes)keys.set(k);
  if(read(keys).title!=want)throw runtime_error("harmony recognition");
 };
 expect({},L"—");expect({75},L"D#5");expect({60,67},L"纯五度");expect({60,72},L"纯八度");
 expect({48,60,64,67},L"C");expect({64,67,72},L"C/E");expect({57,60,64},L"Am");
 expect({55,59,62,65},L"G7");expect({48,51,55,58},L"Cm7");expect({60,61,62},L"3 音同奏");
}
}
