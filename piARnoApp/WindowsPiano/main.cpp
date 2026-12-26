#define NOMINMAX
#define UNICODE
#include "Duet.h"
#include "RecordedLessons.h"
#include "Repertoire.h"
#include "RecitalSkin.h"
#include "PerformanceScore.h"
#include "GrandPiano.h"
#include <windows.h>
#include <strmif.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <commctrl.h>
#include <GL/gl.h>
#include <fstream>
#include <filesystem>
#include <memory>
#include <chrono>
#include <stdexcept>
#include <cassert>
using namespace std;
using namespace scoreview;
using Keys=practice::Keys;
namespace fs=std::filesystem;
fs::path root;
wstring wide(const string& s){
 wstring r(s.size(),0);
 r.resize(MultiByteToWideChar(CP_UTF8,0,s.data(),int(s.size()),r.data(),int(r.size())));return r;
}
struct Mapping {
 const char* data=nullptr;size_t size=0;
 void open(fs::path path){
  HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
  if(f==INVALID_HANDLE_VALUE)throw runtime_error(path.string());
  size=GetFileSize(f,nullptr);
  HANDLE m=CreateFileMappingW(f,nullptr,PAGE_READONLY,0,0,nullptr);CloseHandle(f);
  if(m){data=(const char*)MapViewOfFile(m,FILE_MAP_READ,0,0,0);CloseHandle(m);}
  if(!data)throw runtime_error("mapping");
 }
 ~Mapping(){if(data)UnmapViewOfFile(data);}
};
string readSmall(string name){
 ifstream in(root/"assets"/name,ios::binary);
 if(!in)throw runtime_error(name);
 return string(istreambuf_iterator<char>(in),{});
}
#include "../DesktopPiano/BasicClip.h"
struct Choice{int id;wstring title;};
vector<Choice> menu;
vector<fs::path> localScores;
#include "LocalScore.h"
#include "Czerny.h"
#include "MidiImport.h"
void catalog(){
 error_code ec;
 for(auto& f:fs::directory_iterator(root/"Practice",ec))
  if(f.path().extension()==L".practice"&&f.is_regular_file())localScores.push_back(f.path());
 sort(localScores.begin(),localScores.end());
 if(localScores.size()>999)localScores.resize(999);
 for(int i=0;i<repertoire::count;i++)if(!repertoire::study(i))
  menu.push_back({i,L"曲目   "+wide(repertoire::list[i].title)});
 for(size_t i=0;i<localScores.size();i++)
  menu.push_back({4000+int(i),localScores[i].stem().wstring()});
 for(int i=0;i<int(desktop::E::Count);i++)menu.push_back({2000+i,L"基础   "+wide(desktop::basics[i])});
 for(int i=0;i<recorded::count;i++)menu.push_back({1000+i,L"真人课   "+to_wstring(i+1)+L"   "+wide(recorded::list[i].title)});
 for(int i=0;i<coordination::count;i++)menu.push_back({3000+i,L"双手   "+wide(coordination::pieces[i].title)});
 course::catalog();imports::catalog();
}
using Difficulty=MoonPractice::Difficulty;
Difficulty level=Difficulty::Beginner;
struct OverlayOpacity {
 int palm=100,tip=100,key=57,demoPalm=100;
 int& hand(bool demo){return demo?demoPalm:palm;}
 void load(){
  ifstream in(root/"GhostOpacity.txt");
  read(in);
 }
 void read(istream& in){
  int a,b,c,d;
  if(in>>a>>b&&a>=0&&a<=100&&b>=0&&b<=100){
   palm=a;tip=b;
   if(in>>c&&c>=0&&c<=100)key=c;
   if(in>>d&&d>=0&&d<=100)demoPalm=d;
  }
 }
 void save()const{ofstream(root/"SolidTutorOpacity.txt")<<palm<<" "<<tip<<" "<<key<<" "<<demoPalm<<"\n";}
} opacity;

#include "StudyMotion.h"
struct Song {
 StudyMotion motion;
 imports::Score imported;
 int matched=0;
 Mapping file,adapted;
 RecitalSkin skin;
 recorded::Session session;
 PianoLeap full,clip;
 MoonPractice judge;
 Timeline timeline;
 int stride=1,part=0;
 bool mesh=false;
 void load(int id,const imports::Score* edited=nullptr){
  PianoLeap src;
  const auto* lesson=id>=1000&&id<2000?&recorded::list[id-1000]:nullptr;
  int i=lesson?recorded::asset(lesson->source):id;
  size_t offset=0,samples=0;
  bool ok=true;
  if(id>=6000){
   imported=edited?*edited:imports::read(imports::library.at(id-6000));
   imports::build(src,imported);
  }else if(id>=5000)course::load(src,id);
  else if(id>=4000)loadLocalScore(src,localScores.at(id-4000));
  else if(id>=3000)coordination::build(src,id-3000);
  else if(id>=2000)src=desktop::basic(id-2000,readSmall);
  else if(lesson&&lesson->source==recorded::Chopin100){
   ok=src.load(readSmall("chopin.leap"));file.open(root/"assets/chopin.skin");offset=4;samples=360;ok=ok&&file.size>=4&&!memcmp(file.data,"SKN1",4);
  }else if(lesson&&lesson->source==recorded::Study105){
   file.open(root/"assets/study105.bin");offset=PianoLeap::studyHeader;samples=PianoLeap::studyFrames;
   ok=src.loadStudy(file.data,file.size);
  }else if(i==repertoire::silenceIndex)silence::build(src);
  else{
   auto& item=repertoire::list[i];
   file.open(root/"assets"/(i==0?"moon81.bin":i==repertoire::weddingIndex?"mariage.bin":"piece"+to_string(item.id)+".bin"));
   offset=i?repertoire::header(i):PianoLeap::moonHeader;
   if(!repertoire::simulated(i))samples=i?repertoire::samples(i):PianoLeap::moonFrames;
   stride=i&&!repertoire::study(i)?3:1;
   ok=i?repertoire::decode(src,i,file.data,file.size):src.loadMoon(file.data,file.size);
  }
  if(!ok||src.frames.empty())throw runtime_error("capture "+to_string(id));
  if(samples){
   mesh=file.size>=offset&&skin.load(file.data+offset,file.size-offset,samples);
   if(!mesh)throw runtime_error("mesh "+to_string(id));
  }
  if(!mesh){
   // Reuse the Quest neutral hand and strike poses for simulated lessons.
   adapted.open(root/"assets/moon81.bin");
   if(adapted.size<=PianoLeap::moonHeader||!skin.load(adapted.data+PianoLeap::moonHeader,
      adapted.size-PianoLeap::moonHeader,PianoLeap::moonFrames))throw runtime_error("adapted skin");
  }
  if(lesson){
   if(!session.build(full,src,id-1000))throw runtime_error("lesson");
   part=lesson->hands%3;
  }else full=move(src);
  if(!mesh&&(id==repertoire::weddingIndex||id==repertoire::silenceIndex||id>=4000))
   motion.build(full,skin,id>=6000);
  for(auto& hand:motion.arcs)for(auto& arc:hand)if(arc.source)++matched;
  if(!selectPart(part))throw runtime_error("empty part");
 }
 bool selectPart(int p){
  PianoLeap next;MoonParts::select(next,full,MoonParts::Part(p));
  MoonPractice trial;trial.difficulty=level;trial.start(next);if(!trial.count())return false;
  clip=move(next);judge=move(trial);part=p;
  timeline.capture(clip);timeline.meter(clip.sixteenths);clip.paused=true;
  return true;
 }
 array<int,10> tipVertex{},allTips{};
 void hands(HandSurface& out,bool demo,const array<unsigned,2>& highlights){
  tipVertex.fill(-1);allTips.fill(-1);
  out.clear();auto& f=clip.frames[clip.index()];
  double sample=session.sourceFrames.empty()?clip.cursor:session.sourceTime(clip.cursor);
  for(int h=0;h<2;h++)if(!part||part==h+1){
   OVR::Vector3f eye{0,.65f,.24f};
   unsigned pressed=highlights[h];
   auto blend=motion.at(h,clip);
   auto joints=f.hand[h];
   if(!mesh)for(int d=0;d<5;++d)if(!(f.mask[h]&(1u<<d)))
    joints[5+5*d]=clip.joint(h,5+5*d);
   auto approach=clip.fingerLight(h,false);
   int first=int(out.vertices.size()/3);
   if((mesh||f.hand[h][1].LengthSq()>.000001f)&&
      skin.draw(out,h,mesh?sample/stride:0,OVR::Matrix4f::Identity(),eye,pressed,approach,
              mesh?nullptr:joints.data(),false,opacity.hand(demo)*.01f,opacity.tip*.01f,demo,true,&blend)){
    for(int d=0;d<5;++d){
     allTips[h*5+d]=first+RecitalSkin::fingertip(d);
     if(pressed&(1u<<d))tipVertex[h*5+d]=allTips[h*5+d];
    }
   }
  }
 }
};

unique_ptr<Song> song;
GrandPiano piano;
HMIDIIN midi;
HWAVEOUT audio;
HANDLE audioReady=nullptr;
void openAudio(WAVEFORMATEX& fmt){
 audioReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 if(audioReady&&waveOutOpen(&audio,WAVE_MAPPER,&fmt,reinterpret_cast<DWORD_PTR>(audioReady),0,CALLBACK_EVENT)==MMSYSERR_NOERROR)return;
 if(audioReady)CloseHandle(audioReady);
 audioReady=nullptr;audio=nullptr;
 waveOutOpen(&audio,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL);
}
void closeAudio(){
 if(audio)waveOutClose(audio);
 audio=nullptr;
 if(audioReady)CloseHandle(audioReady);
 audioReady=nullptr;
}
HWND host,view;
HDC dc;HGLRC rc;
constexpr float waterfallSeconds=3.4f;
int waterfallTilt=65;
int courseStep=-1;
bool follow=false,sheet=false,scrub=false,focusMode=true;
enum class Ghost {Full,Off};
Ghost practiceHand=Ghost::Full,showHand=Ghost::Full;
Ghost& ghostMode(){return follow?practiceHand:showHand;}
bool captureTesting=false,captureTest=false; int speed=50,selection=0;
vector<practice::Change> events;
Keys held;
#include "AttackHistory.h"
struct KeyLight {
 double down=-10,up=-10;
 float peak=0,released=0;
 float intensity(double t)const{
  if(up>=down){
   float f=float(std::clamp(1-(t-up)/.21,0.,1.));
   return released*f*f;
  }
  float elapsed=float(max(0.,t-down));
  return peak*(.68f+.32f*min(1.f,elapsed/.032f))*(1-.22f*min(1.f,elapsed/.14f));
 }
 void change(bool on,int velocity,double t){
  if(on){down=t;up=-10;peak=.74f+.26f*velocity/127.f;}
  else if(down>up){released=intensity(t);up=t;}
 }
};
array<KeyLight,128> lights{};
struct Block{WAVEHDR header{};short pcm[480];};
Block blocks[6];
void sound(){
 if(!audio)return;
 for(auto& b:blocks){
  auto& h=b.header;if(h.dwFlags&WHDR_INQUEUE)continue;
  float mono[480];piano.render(mono,480);
  for(int j=0;j<480;j++)b.pcm[j]=short(std::clamp(mono[j],-1.f,1.f)*32767);
  if(!h.lpData){
   h.lpData=(char*)b.pcm;h.dwBufferLength=sizeof(b.pcm);
   waveOutPrepareHeader(audio,&h,sizeof h);
  }
  waveOutWrite(audio,&h,sizeof h);
 }
}
// WinMM can call us on its own thread. Only the frame thread touches the judge.
struct NoteMessage {int key,velocity; double time;};
struct MidiBatch {
 array<NoteMessage,1024> data;
 size_t count=0;
 bool overflow=false;
} incoming;
SRWLOCK midiLock=SRWLOCK_INIT;
int lastInput=-1;
unsigned attacksReceived=0;
void CALLBACK receiveMidi(HMIDIIN,UINT msg,DWORD_PTR,DWORD_PTR data,DWORD_PTR){
 if(msg!=MIM_DATA && msg!=MIM_MOREDATA)return;
 int type=data&240;
 if(type!=144&&type!=128)return;
 AcquireSRWLockExclusive(&midiLock);
 if(incoming.count==incoming.data.size()){incoming.count=0;incoming.overflow=true;}
 incoming.data[incoming.count++]={int(data>>8&127),type==144?int(data>>16&127):0,GetTickCount64()*.001};
 ReleaseSRWLockExclusive(&midiLock);
}
void drainMidi(){
 MidiBatch batch;
 AcquireSRWLockExclusive(&midiLock);
 batch.count=incoming.count;batch.overflow=incoming.overflow;
 copy_n(incoming.data.begin(),batch.count,batch.data.begin());
 incoming.count=0;incoming.overflow=false;
 ReleaseSRWLockExclusive(&midiLock);
 if(batch.overflow){harmony::played={};held.reset();events.clear();lights={};song->judge.resetInput();}
 for(size_t i=0;i<batch.count;i++){
  auto e=batch.data[i];
  bool down=e.velocity>0;
  if(down){
   lastInput=e.key;++attacksReceived;
   harmony::played.add(e.time,Keys{}.set(e.key));
  }
  held[e.key]=down;
  lights[e.key].change(down,e.velocity,e.time);
  events.push_back({e.key,down,e.time});
 }
}
void connect(){
 if(midi){midiInStop(midi);midiInReset(midi);midiInClose(midi);midi=nullptr;}
 incoming.count=0;incoming.overflow=false;lastInput=-1;attacksReceived=0;
 events.clear();held.reset();lights={};song->judge.resetInput();harmony::played={};
 for(UINT i=0;i<midiInGetNumDevs();i++){
  MIDIINCAPSW caps{};
  if(midiInGetDevCapsW(i,&caps,sizeof caps))continue;
  wstring n=caps.szPname;
  if(n.find(L"Piano")==wstring::npos&&n.find(L"YAMAHA")==wstring::npos&&n.find(L"P-121")==wstring::npos)continue;
  if(!midiInOpen(&midi,i,(DWORD_PTR)receiveMidi,0,CALLBACK_FUNCTION)){
   if(!midiInStart(midi))return;
   midiInClose(midi);midi=nullptr;
  }
 }
}
float lane(int n){return 23.6f*(step(n)+(sharp(n)?.5f:0));}
#include "Camera.h"
template<class Mesh>void triangles(const Mesh& mesh){
 if(mesh.indices.empty())return;
 glVertexPointer(3,GL_FLOAT,0,mesh.vertices.data());
 glColorPointer(4,GL_UNSIGNED_BYTE,0,mesh.colors.data());
 glDrawElements(GL_TRIANGLES,GLsizei(mesh.indices.size()),GL_UNSIGNED_SHORT,mesh.indices.data());
}
Drawing draw;
HandSurface hands;
string pitch(int k){
 static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
 return names[k%12]+to_string(k/12-1);
}
// Follow the judge's grouped attacks. A sustained note from a previous
// group must never look like another key the player needs to strike.
struct Prompt {
 Keys keys;
 array<double,128> sustain{};
 array<int,128> fingers{},side{};
 double seconds=0;
};
struct PracticeLoop {
 int a=-1,b=-1,round=1;
 bool active() const {return a>=0&&b>=a;}
 bool outside(int index) const {return active()&&(index<a||index>b);}
} segment;
Prompt groupPrompt(size_t i,bool current){
 auto& j=song->judge;auto& c=song->clip;
 Prompt p;
 if(i>=j.count()||(follow&&segment.outside(int(i))))return p;
 p.keys=j.groupKeys(i);
 int first=j.onset(i);
 p.seconds=max(0.,((current?j.stop():first)-c.cursor)/c.fps);
 const int end=i+1<j.count()?j.onset(i+1):int(c.frames.size());
 for(int k=28;k<=100;k++)if(p.keys[k]){
  int f=first;
  while(f+1<end&&!c.frames[f].keys[k])++f;
  if(current){
   int release=f+1;
   while(release<int(c.frames.size())&&c.frames[release].keys[k])++release;
   p.sustain[k]=(release-f)/double(c.fps);
  }
  const auto& pose=c.frames[f];
  p.side[k]=MoonParts::handAt(pose,k)==MoonParts::Left?0:1;
  int finger=pose.finger[k];
  if(finger>0&&finger<=10)p.fingers[k]=(finger-1)%5+1;
 }
 return p;
}
Prompt prompt(size_t offset){
 return groupPrompt(song->judge.completed()+offset,offset==0);
}
size_t upcomingIndex(){
 auto& j=song->judge;auto& c=song->clip;
 if(follow)return j.completed()+1;
 size_t lo=0,hi=j.count();
 while(lo<hi){
  auto m=(lo+hi)/2;
  if(j.onset(m)<=c.cursor)lo=m+1;else hi=m;
 }
 return lo;
}
Prompt previewGroup(){
 auto p=groupPrompt(upcomingIndex(),false);
 return !follow&&p.seconds>waterfallSeconds?Prompt{}:p;
}
// Infer connected single notes only when they touch or overlap in the same hand.
// A recorded performance does not provide the composer's phrase markings.
bool connected(size_t i){
 auto& j=song->judge;auto& c=song->clip;
 if(!i||i>=j.count()||j.groupKeys(i).count()!=1||j.groupKeys(i-1).count()!=1)return false;
 int a=0,b=0;
 while(!j.groupKeys(i-1)[a])++a;
 while(!j.groupKeys(i)[b])++b;
 if(a==b||abs(a-b)>7)return false;
 int first=j.onset(i-1),last=j.onset(i);
 int f=c.frames[first].finger[a],g=c.frames[last].finger[b];
 return first<last&&f&&g&&(f<=5)==(g<=5)&&c.frames[last-1].keys[a];
}
void joinChord(const Keys& keys,float y){
 if(y<3||y>328||keys.count()<2)return;
 int prev=-1;
 for(int k=28;k<=100;k++)if(keys[k]){
  if(prev>=0){
   float mid=(lane(prev)+lane(k))*.5f;
   Ink l{169,200,222,128},r=l;
   draw.line(lane(prev),y,mid,y,2,l);draw.line(mid,y,lane(k),y,2,r);
  }
  prev=k;
 }
}
void joinMelody(size_t i,float low,float high){
 if(high<=low+3||high>=330||!connected(i))return;
 auto& j=song->judge;
 int a=0,b=0;
 while(!j.groupKeys(i-1)[a])++a;
 while(!j.groupKeys(i)[b])++b;
 float x=lane(a),y=low;
 for(int n=1;n<=12;n++){
  float u=n/12.f;
  float xx=lane(a)+(lane(b)-lane(a))*u*u*(3-2*u),yy=low+(high-low)*u;
  auto col=accent(song->clip.frames[j.onset(i)].finger[b]>5?1:0);col[3]=140;
  draw.line(x,y,xx,yy,1.8f,col);x=xx;y=yy;
 }
}
// Use the same visual position on both sides of a group change. Travel is
// tied to the score cursor, so pauses freeze it and speed changes stay in sync.
struct RailMotion {
 static constexpr float rate=330.f/2.4f;
 Prompt last,tail;
 size_t group=0;
 bool visible=false;
 double duration=0,age=1;
 float y=0,previewY=0,start=0,emphasis=1,previewAlpha=1,initial=1;
 array<double,128> remaining{};
 array<float,128> height{};
 void advance(double dt,double speed){
  age+=dt;
  for(int k=28;k<=100;++k)if(tail.keys[k]){
   remaining[k]-=dt*speed;
   if(remaining[k]<=0)tail.keys.reset(k);
  }
 }
 float tailSize(int k)const{
  if(!tail.keys[k])return 0;
  float h=height[k]*float(remaining[k]/tail.sustain[k]);
  // Keep a visible gap before a repeated strike on the same key.
  return last.keys[k]?min(h,max(0.f,y-3)):h;
 }
 Keys visibleTails()const{
  Keys visible;
  for(int k=28;k<=100;k++)if(tailSize(k)>=.1f)visible.set(k);
  return visible;
 }
 static float ease(double t){
  float u=float(std::clamp(t,0.,1.));
  return u*u*(3-2*u);
 }
 float farY=0,farAlpha=1,previewStart=0,distantAlpha=0;
 static float spacing(const Prompt& from,const Prompt& to){
  return std::clamp(float(to.seconds-from.seconds)*220.f,31.f,76.f);
 }
 void frame(size_t index,const Prompt& now,const Prompt& next,const Prompt& farNote={}){
  if(visible&&index==group+1){
   // Each sounding pitch survives subsequent groups until its own release.
   for(int k=28;k<=100;++k)if(last.keys[k]){
    tail.keys.set(k);
    tail.side[k]=last.side[k];
    remaining[k]=tail.sustain[k]=max(.18,last.sustain[k]);
    height[k]=31+22*emphasis;
   }
   start=previewY;initial=previewAlpha;previewStart=farAlpha;duration=now.seconds;age=0;
  }else if(!visible||index!=group){
   duration=0;age=1;tail={};
  }
  float progress=duration>0?float(std::clamp(1-now.seconds/duration,0.,1.)):1;
  // Ease out of a wait and brake at the strike line without delaying MIDI.
  float travel=progress+.58f*(ease(progress)-progress);
  y=duration>0?start*(1-travel):float(now.seconds)*rate;
  emphasis=max(ease(age/.14),ease(progress*2));
  float blend=max(ease(age/.18),ease(progress*1.6));
  previewAlpha=previewStart+(1-previewStart)*blend;
  farAlpha=.32f+.29f*blend;
  distantAlpha=blend;
  previewY=max(y+spacing(now,next),float(next.seconds)*rate);
  farY=max(previewY+spacing(next,farNote),float(farNote.seconds)*rate);
  group=index;last=now;visible=true;
 }
} rails;
void focusRails(const Prompt& now,const Prompt& next){
 draw.clear();
 auto farNote=prompt(2);
 rails.frame(song->judge.completed(),now,next,farNote);
 Keys played=now.keys&~song->judge.missing();
 auto bar=[&](const Prompt& p,float lo,float height,float strength,float opacity){
  if(lo>=330||opacity<=0||height<.1f)return;
  for(int k=28;k<=100;k++)if(p.keys[k]){
   float h=min(330-lo,&p==&rails.tail?rails.tailSize(k):height);
   if(h<.1f)continue;
   auto ink=accent(p.side[k]);
   if(&p==&now&&played[k]){ink={82,235,173,255};}
   ink[3]=BYTE((100+155*strength)*opacity*min(1.f,h/6));
   float width=sharp(k)?11.f:16.f;
   auto end=ink;end[3]=BYTE((25+55*strength)*opacity*min(1.f,h/6));
   if(&p==&now&&!played[k]&&lo<25){
    auto halo=ink;halo[3]=BYTE(36*(1-lo/25)*strength);
    auto clear=halo;clear[3]=0;
    draw.fadeStrip(lane(k),lo,width+6,lo+25,halo,clear);
   }
   draw.glass(lane(k),lo+h*.5f,width,h,4,end,ink);
   draw.keyStripe(lane(k),lo,width,h,sharp(k),opacity);
   Ink edge=ink;
   for(int i=0;i<3;++i)edge[i]=BYTE(ink[i]+(int(paper[i])-ink[i])*strength);
   float lip=min(h,2.f);
   draw.box(lane(k),lo+lip/2,width-2,lip,edge);
   if(strength>0&&lo>1)draw.fadeStrip(lane(k),0,3,lo,{ink[0],ink[1],ink[2],BYTE(18*strength*opacity)},{ink[0],ink[1],ink[2],BYTE(75*strength*opacity)});
  }
 };
 joinChord(now.keys,rails.y);
 joinChord(next.keys,rails.previewY);
 joinChord(farNote.keys,rails.farY);
 if(next.keys.any())joinMelody(upcomingIndex(),rails.y,rails.previewY);
 if(farNote.keys.any())joinMelody(upcomingIndex()+1,rails.previewY,rails.farY);
 bar(rails.tail,0,53,1,1);
 // Reuse the same spacing as the next two groups, without adding distant labels.
 Prompt prior=farNote;
 float pos=rails.farY;
 for(int offset=3;offset<=4&&prior.keys.any();++offset){
  auto distant=prompt(offset);
  if(distant.keys.none())break;
  pos=max(pos+RailMotion::spacing(prior,distant),float(distant.seconds)*RailMotion::rate);
  if(pos>=330)break;
  float a=offset==3?.18f+.14f*rails.distantAlpha:.18f*rails.distantAlpha;
  bar(distant,pos,25,0,a);
  prior=distant;
 }
 bar(farNote,rails.farY,25,0,rails.farAlpha);
 bar(next,rails.previewY,25+6*rails.previewAlpha,.48f,rails.previewAlpha);
 float e=rails.emphasis;
 bar(now,rails.y,31+22*e,e,rails.initial+(1-rails.initial)*e);
}

#include "Studio.h"
#include "TutorCues.h"
#include "Harmony.h"
struct Tag{float x,y;wstring value;float size;};
// Match the camera overlay: white keys narrow between the raised black keys.
// Keep the key front translucent so the player's fingers remain visible.
void keyGlow(int k,Ink ink){
 const bool black=sharp(k);
 const float x=lane(k),depth=black?86.f:135.f;
 const float l=black?6.5f:(k>28&&sharp(k-1)?4.9f:11.3f);
 const float r=black?6.5f:(k<100&&sharp(k+1)?4.9f:11.3f);
 const float center=x+(r-l)*.5f;
 auto fade=[&](float ratio){Ink c=ink;c[3]=BYTE(ink[3]*ratio);return c;};
 const auto knee=fade(.84f),end=fade(.48f);
 const auto shoulder=fade(.84f-.36f*(86/depth-.15f)/.85f);
 draw.fadeStrip(center,-depth*.15f,l+r,0,knee,ink);
 draw.fadeStrip(center,-86,l+r,-depth*.15f,shoulder,knee);
 if(!black)draw.fadeStrip(x,-depth,22.6f,-86,end,shoulder);
 draw.box(center,-.8f,l+r,1.6f,ink);
 // A soft center and a thin rim keep the key texture visible.
 draw.fadeStrip(center,-depth*.52f,(l+r)*.68f,-2,fade(0),fade(.32f));
 draw.fadeStrip(center,-depth*.26f,(l+r)*.32f,-1,fade(0),fade(.26f));
 draw.box(black?center:x,-depth+1.4f,black?11.f:20.f,2.8f,fade(.86f));
}
void render(){
 RECT r;GetClientRect(view,&r);if(!r.right||!r.bottom)return;
 auto& c=song->clip;auto& j=song->judge;
 const double t=c.cursor/c.fps;
 glViewport(0,0,r.right,r.bottom);
 glClearColor(.035f,.069f,.12f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);
 using namespace studio;
 unit=r.right/1440.f;W=1440;H=r.bottom/unit;
 const bool tutorOn=ghostMode()!=Ghost::Off;
 // Sustained notes still shape the pose, but only the ring owners light up.
 const auto beat=tutorOn?tutorBeat():TutorBeat{};
 // Both keyboards share a metric viewport. Fit the pair as a unit, never flatten the hand.
 const float stripStart=56,bottom=H-152,span=lane(100)-lane(28)+46;
 const float available=max(1.f,bottom-stripStart);
 const float handDepth=205.f,handOffset=62.f;
 const float desired=tutorOn?min(W/span,available*.355f/handDepth):W/span;
 const int inset=max(0,int((r.right-desired*span*unit)*.5f+.5f));
 const int sceneWidth=max(1,int(r.right)-2*inset);
 const float scale=sceneWidth/(unit*span);
 const float strip=tutorOn?handDepth*scale:0.f;
 const float top=stripStart+strip;
 const float base=tutorOn?bottom-strip:max(top+135.f,bottom-(camera.state==3?215.f:150.f)*scale);
 auto plane=[&]{
  glMatrixMode(GL_PROJECTION);glLoadIdentity();
  glOrtho(lane(28)-23,lane(100)+23,-250,332,-1000,1000);
  glMatrixMode(GL_MODELVIEW);glLoadIdentity();
 };
 int seam=int(r.bottom-base*unit),high=r.bottom-int(top*unit)-seam;
 auto runway=[&]{
  glViewport(inset,seam-250*high/332,sceneWidth,582*high/332);
  plane();
 };
 runway();
 const float mid=(lane(28)+lane(100))*.5f;
 // One perspective transform for the rails, text and fingertip cues.
 const float depth=waterfallTilt*.015f,stretch=1+depth;
 auto perspective=[&](float y){return 1/(1+depth*y/330);};
 auto projectRamp=[&]{
  glTranslatef(mid,0,0);
  const float tilt[]={1,0,0,0,0,stretch,0,depth/330,0,0,1,0,0,0,0,1};
  glMultMatrixf(tilt);glTranslatef(-mid,0,0);
 };
 projectRamp();
 glBegin(GL_QUADS);
 color(0x132941);glVertex2f(mid-520,0);glVertex2f(mid+520,0);
 color(0x0c192e);glVertex2f(mid+520,332);glVertex2f(mid-520,332);glEnd();
 glBegin(GL_LINES);
 for(int k=28;k<=100;k++)if(!sharp(k)){
  float x=lane(k)-11.8f;
  bool octave=k%12==0;
  color(0x709dd4,octave?.32f:.105f);glVertex2f(x,0);color(0x709dd4,octave?.11f:.022f);glVertex2f(x,332);
 }
 glEnd();
 glScalef(1000,1000,1000);
 Cues cues;Keys hits;
 if(follow){
  cues.follow(j,c.cursor,c.fps,c.speed(),j.count());
  hits=j.target()&~j.missing();cues.partial=hits;
  for(int k=28;k<=100;k++)if(j.light(k)==MoonPractice::Light::Wrong)cues.wrong.set(k);
 }
 auto& pose=c.frames[c.index()];
 vector<Tag> tags;
 const bool focused=follow&&focusMode;
 const Prompt current=follow?prompt(0):Prompt{};
 const bool railDigits=follow&&!sheet&&current.seconds<.65;
 if(!focused)rails.visible=false;
 const Prompt preview=previewGroup();
 if(focused)focusRails(current,preview);
 else draw.waterfall(song->timeline,t,lane,[&](const Note& n,float x,float y,float,bool digit){
  if(follow&&(digit||(railDigits&&current.fingers[n.midi]&&y<108)))return;
  wstring v=digit?to_wstring(n.finger):wide(pitch(n.midi));
  float f=perspective(y);
  float room=(sharp(n.midi)?11:17)*scale*f;
  // Keep accidentals legible even at the far end of the perspective plane.
  if(!digit&&y>108)return;
  float size=std::clamp(room/(.56f*v.size()),digit?12.f:12.5f,digit?14.f:16.f);
  if(digit&&high/unit<330) return;
  tags.push_back({W*.5f+(x-mid)*f*scale,base-y*f*stretch*high/(332*unit),v,size});
 },follow?&hits:nullptr,cues,true,tutorOn&&opacity.tip,waterfallSeconds);
 if(!focused){
  size_t start=follow?j.completed():upcomingIndex();
  for(size_t i=start;i<j.count()&&!segment.outside(int(i));++i){
   auto y=[&](size_t n){return float(max(0.,(j.onset(n)-c.cursor)/c.fps)*330/waterfallSeconds);};
   if(y(i)>=330)break;
   if(!follow||i>=start+cues.count+size_t(j.waiting(c.cursor)))joinChord(j.groupKeys(i),y(i));
   if(i&&(!follow||i>start))joinMelody(i,y(i-1),y(i));
  }
 }
 triangles(draw);
 const int bedHeight=int(582*scale*unit+.5f);
 glViewport(inset,seam-int(250*scale*unit+.5f),sceneWidth,bedHeight);
 plane();
 auto virtualKey=[&](int k,bool b,Ink col){
  if(b)draw.box(lane(k),-45,15,88,{6,12,23,204});
  Ink low=col;
  for(int i=0;i<3;i++)low[i]=BYTE(col[i]*(b?.56f:.88f));
  draw.fadeStrip(lane(k),b?-86:-135,b?13:22.6f,0,low,col);
   draw.box(lane(k),b?-82:-133,b?11:21,2,b?Ink{88,100,121,170}:Ink{249,253,255,206});
   if(b)draw.box(lane(k),-40,10,77,{53,66,89,BYTE(col[0]==21?120:24)});
 };
 const bool calibrated=camera.state==3;
 bool live=camera.draw();
 // A held MIDI key can outlive its visual note. Keep the actual input intact.
 Keys feedback;
 if(!follow||(c.paused&&!j.done()))feedback.set();
 else{
  feedback=hits|cues.wrong;
  if(focused)feedback|=rails.visibleTails();
  else for(const auto& n:song->timeline.notes){
   if(n.start>t)break;
   if((n.end-t)*330/waterfallSeconds>=.5&&n.midi>=28&&n.midi<=100)feedback.set(n.midi);
  }
 }
 const Keys shownHeld=held&feedback;
 const double lightTime=GetTickCount64()*.001;
 glScalef(1000,1000,1000);
 draw.clear();
 for(int b=0;b<2;b++)for(int k=28;k<=100;k++)if(sharp(k)==bool(b)){
  Ink col=b?Ink{21,33,52,255}:Ink{218,231,244,255};
  const Ink base=col;
  if(live)col[3]=0;
  if(follow?cues.targets[k]:pose.keys[k])
   col=accent(MoonParts::handAt(pose,k)==MoonParts::Left?0:1);
  if(focused&&current.keys[k]&&current.seconds<=.6){
   col=accent(current.side[k]);
   if(!j.waiting(c.cursor)){
    if(live)col[3]=80;
    else for(int q=0;q<3;q++)col[q]=BYTE((col[q]+(b?25:228))/2);
   }
  }
  if(live){
   col[3]=min(col[3],BYTE(b?208:198));
  }
  if(hits[k])col={82,235,173,BYTE(live?72:255)};
  float amount=feedback[k]?lights[k].intensity(lightTime):0.f;
  if(shownHeld[k]||amount>.01f){
   float mix=shownHeld[k]?1.f:amount;
   Ink tint={70,245,172,255};
   if(!live||col[3])for(int i=0;i<3;i++)tint[i]=BYTE(col[i]+(tint[i]-col[i])*mix);
   tint[3]=live?max(col[3],BYTE(213*amount)):255;
   col=tint;
  }
  if(cues.wrong[k])col={255,56,64,255};
  if(live&&!col[3])continue;
  if(live){
   col[3]=BYTE(min(col[3],BYTE(212))*opacity.key/100.f);
   if(col[3])keyGlow(k,col);
   continue;
  }
  for(int i=0;i<3;i++)col[i]=BYTE((base[i]*(100-opacity.key)+col[i]*opacity.key+50)/100);
  virtualKey(k,b,col);
 }
 // A hollow notch at the key front previews position only. It never crosses the strike line.
 if(!sheet&&opacity.key>0)for(int k=28;k<=100;k++)if(preview.keys[k]&&!shownHeld[k]){
  const float x=lane(k),y=sharp(k)?-80.f:-128.f,w=sharp(k)?9.f:17.f;
  auto tint=accent(preview.side[k]);
  float alpha=opacity.key*.01f;
  tint[3]=BYTE(245*alpha);
  for(int layer=0;layer<2;layer++){
   Ink col=layer?tint:Ink{4,13,27,BYTE(220*alpha)};
   float pad=layer?0.f:2.f;
   draw.box(x,y,w+pad,2.3f+pad,col);
   for(int sign:{-1,1})draw.box(x+sign*(w/2-1),y+4,2+pad,9+pad,col);
  }
 }
 triangles(draw);glLoadIdentity();
 glBegin(GL_QUADS);color(0x84dfff,.86f);glVertex2f(mid-507,0);glVertex2f(mid+507,0);
 color(0x84dfff,0);glVertex2f(mid+507,-3);glVertex2f(mid-507,-3);glEnd();
 if(live&&calibrated){glLoadIdentity();camera.draw(true);}
 if(sheet){
  runway();draw.staff(song->timeline,t);
  glLoadIdentity();glTranslatef(0,166,0);glScalef(900,900,900);triangles(draw);
 }
 if(strip>0){
  const int low=r.bottom-int(top*unit),height=int(top*unit)-int(stripStart*unit);
  glEnable(GL_SCISSOR_TEST);
  glScissor(0,low,r.right,height);
  glViewport(inset,low,sceneWidth,height);
  glMatrixMode(GL_PROJECTION);glLoadIdentity();
  glOrtho(lane(28)-23,lane(100)+23,-strip/scale,0,-1000,1000);
  glMatrixMode(GL_MODELVIEW);glLoadIdentity();glScalef(1000,1000,1000);
  draw.clear();
  draw.box(mid,-handDepth*.5f,1100,handDepth,{9,20,35,255});
  for(int b=0;b<2;b++)for(int k=28;k<=100;k++)if(sharp(k)==bool(b)){
   bool active=follow?current.seconds<=.65&&current.keys[k]:pose.keys[k];
   Ink col=b?Ink{21,33,52,255}:Ink{218,231,244,255};
   if(active){
    Ink tint=hits[k]?Ink{82,235,173,255}:accent(follow?current.side[k]:MoonParts::handAt(pose,k)==MoonParts::Left?0:1);
    for(int i=0;i<3;i++)col[i]=BYTE((col[i]*(100-opacity.key)+tint[i]*opacity.key+50)/100);
   }
   virtualKey(k,b,col);
  }
  triangles(draw);
  glDisable(GL_SCISSOR_TEST);
 }
 if(tutorOn){
  song->hands(hands,!follow,beat.fingers());
  glEnable(GL_SCISSOR_TEST);
  glScissor(0,r.bottom-int(top*unit),r.right,int(top*unit)-int(stripStart*unit));
  glClear(GL_DEPTH_BUFFER_BIT);
  // Project the piano plane, with elevation visible and only the nearest skin blended.
  glLoadIdentity();glTranslatef(0,-handOffset,0);glScalef(1000,1000,1000);
  glRotatef(72,1,0,0);
  glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glColorMask(0,0,0,0);triangles(hands);
  glColorMask(1,1,1,1);glDepthFunc(GL_EQUAL);triangles(hands);glDisable(GL_DEPTH_TEST);glDisable(GL_SCISSOR_TEST);
 }
 glViewport(0,0,r.right,r.bottom);ortho();
 if(railDigits){
  float lo=focused?rails.y:float(max(0.,current.seconds)*330/waterfallSeconds);
  float f=perspective(lo);
  float cy=base-15-lo*f*stretch*high/(332*unit);
  // Centre the badge on the sloping rail at its own height.
  f=max(1/stretch,f-15*depth*332*unit/(stretch*330*max(1,high)));
  // One small number per target, spaced at the minimum half-key interval.
  for(int k=28;k<=100;k++)if(current.keys[k]&&current.fingers[k]){
   float x=W*.5f+(lane(k)-mid)*scale*f;
   auto tint=hits[k]?green:current.side[k]?0x74deff:0xff9dc9;
   box(x-8,cy-8,16,16,8,tint);
   box(x-7,cy-7,14,14,7,ground);
   text(x,cy,to_wstring(current.fingers[k]),13,tint);
  }
 }
 vector<pair<float,float>> used;
 if(!sheet)for(auto& a:tags){
  if(a.y+6>base||a.y<top+6)continue;
  if(a.y>base-28&&shownHeld.any()){
   bool covered=false;
   for(int k=28;k<=100;k++)if(shownHeld[k]&&abs(a.x-(W*.5f+(lane(k)-mid)*scale))<18)covered=true;
   if(covered)continue;
  }
  bool occupied=false;
  for(auto [x,y]:used)if(abs(a.x-x)<16&&abs(a.y-y)<13)occupied=true;
  if(occupied)continue;
  used.emplace_back(a.x,a.y);
  if(a.value.size()>1){
   float width=a.size*(a.value.size()==3?1.9f:1.35f)+4;
   box(a.x-width/2,a.y-a.size*.55f,width,a.size*1.1f,4,0x102036);
  }else text(a.x+.6f,a.y+1,a.value,a.size,0x081a32);
  text(a.x,a.y,a.value,a.size);
 }
 if(!focused||c.paused)for(int k=36;k<=96;k+=12){
  float x=W*.5f+(lane(k)-mid)*scale;
  text(x,base+min(119.f*scale,bottom-base-10.f),wide(pitch(k)),13,live?white:0x36516d);
 }
 // Keep the guide entirely within the upper keyboard, including the approach rings.
 if(tutorOn&&opacity.tip){
  glEnable(GL_SCISSOR_TEST);
  glScissor(0,r.bottom-int(top*unit),r.right,int(top*unit)-int(stripStart*unit));
  tutorCues(stripStart,top,scale,mid,beat);
  glDisable(GL_SCISSOR_TEST);
 }
 // Render after the hands and labels, even when paused or reading the score.
 for(int k=28;k<=100;k++)if(shownHeld[k]){
  float x=W*.5f+(lane(k)-mid)*scale;
  if(railDigits&&current.fingers[k]&&hits[k])continue;
  if(cues.wrong[k]){box(x-5,base-14,10,10,5,0xff3840);continue;}
  box(x-7,base-16,14,14,7,0x093e38);
  box(x-5,base-14,10,10,5,0x52ebad);
 }
 if(captureTesting&&tutorOn&&(abs((bottom-base)-strip)>.01f||strip/scale<200))
  throw runtime_error("mismatched tutor and camera bounds");
 if(captureTesting&&glIsEnabled(GL_SCISSOR_TEST))throw runtime_error("tutor clip leak");
 Prompt scoreGroup=current;
 if(!follow){
  auto next=upcomingIndex();
  if(next&& (j.groupKeys(next-1)&pose.keys).any())scoreGroup=groupPrompt(next-1,false);
 }
 harmony::draw(bottom,scoreGroup,preview);
 controls();
 if(captureTest){
  vector<unsigned char> rgb(r.right*r.bottom*3);glPixelStorei(GL_PACK_ALIGNMENT,1);
  glReadPixels(0,0,r.right,r.bottom,GL_RGB,GL_UNSIGNED_BYTE,rgb.data());
  ofstream out(root/"PianoNative.ppm",ios::binary);out<<"P6\n"<<r.right<<" "<<r.bottom<<"\n255\n";
  for(int i=r.bottom-1;i>=0;i--)out.write((char*)rgb.data()+3*i*r.right,r.right*3);
  captureTest=false;
 }
 SwapBuffers(dc);
}
void setRun(bool run){
 song->clip.paused=!run;piano.silence();
}
void seek(double where){
 harmony::played={};
 rails={};
 auto& c=song->clip;auto& j=song->judge;
 where=std::clamp(where,0.,double(c.frames.size()-1));
 size_t n=0;while(n+1<j.count()&&j.onset(n+1)<=where)n++;
 if(j.onset(n)<where&&n+1<j.count()){
  j.seekPractice(c,n);
  if(j.stop()<where)n++;
 }
 if(segment.outside(int(n)))segment={};
 j.seekPractice(c,n);c.cursor=follow?min(where,double(j.stop())):where;
 piano.silence();events.clear();
}
void jumpGroup(int n){
 harmony::played={};
 auto& j=song->judge;
 n=std::clamp(n,0,int(j.count())-1);
 if(segment.outside(n))segment={};
 j.seekPractice(song->clip,size_t(n));
 rails={};events.clear();piano.silence();
}
void markLoop(){
 auto& j=song->judge;
 int n=min(int(j.completed()),int(j.count())-1);
 if(segment.active()){segment={};return;}
 if(segment.a<0){segment.a=n;return;}
 segment.b=max(n,segment.a);segment.a=min(n,segment.a);
 jumpGroup(segment.a);
}
ofstream midiTrace;
#include "DeskPiano.h"
void update(double dt){
 if(desk::mode.active){
  desk::mode.poll();
  desk::mode.renderPage();
  return;
 }
 drainMidi();
 auto& c=song->clip;auto& j=song->judge;
 c.fineSpeed=speed*.01f;
 const auto before=j.completed();
 if(follow&&!scrub){
  if(!c.paused||j.done())rails.advance(dt,c.speed());
  j.update(c,dt,midi!=nullptr,false,events);
  if(segment.active()&&int(j.completed())>segment.b){
   ++segment.round;
   jumpGroup(segment.a);
  }else if(j.done()&&!c.paused)setRun(false);
 }else if(!scrub&&!c.paused){
  c.advance(dt);
  if(c.cursor>=c.frames.size()-1){c.cursor=c.frames.size()-1;setRun(false);}
  else piano.keys(c.frames[c.index()].keys);
 }
 static int previous=-1;
 const int mode=camera.state.load()+10*int(midi!=nullptr);
 if(mode!=previous){
  previous=mode;
  const wchar_t* states[]={L"虚拟琴键",L"开启相机",L"正在定位",L"琴键已定位",L"相机未连接"};
  wstring title=wstring(L"piARno  /  Windows 钢琴练习室  ·  ")+states[mode%10]+(midi?L"  ·  MIDI 已连接":L"  ·  MIDI 未连接");
  SetWindowTextW(host,title.c_str());
 }
 if(midiTrace.is_open()&&(!events.empty()||before!=j.completed())){
  midiTrace<<GetTickCount64()<<" ms group "<<before+1<<" -> "<<j.completed()+1
           <<" follow="<<follow<<" paused="<<c.paused<<" waiting="<<j.waiting(c.cursor)<<" missing=";
  auto missing=j.missing();
  for(int k=0;k<128;k++)if(missing[k])midiTrace<<pitch(k)<<",";
  for(auto e:events)midiTrace<<" "<<(e.down?"ON ":"OFF ")<<pitch(e.note);
  midiTrace<<endl;
 }
 events.clear();sound();
 render();
}
void loadChoice(int ix){
 harmony::played={};
 setRun(false);
 try{
  auto next=make_unique<Song>();next->load(menu.at(ix).id);
  segment={};rails={};song=move(next);selection=ix;courseStep=course::at(ix);events.clear();
 }catch(exception& e){MessageBoxW(host,wide(e.what()).c_str(),L"曲目加载失败",MB_OK);}

}
#include "MidiEditor.h"
LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp){
 auto& table=desk::mode;
 if(table.active){
  if(table.paper.active()){
   if(msg==WM_LBUTTONDOWN&&table.paperClick(lp))return 0;
   if(msg==WM_KEYDOWN&&wp==VK_ESCAPE)table.command(desk::PaperCancel);
   if(msg==WM_KEYDOWN||msg==WM_KEYUP||(wp==VK_F10&&(msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP)))return 0;
  }
  if(table.front&&table.annotate>=0){
   if(msg==WM_KEYDOWN&&wp==VK_ESCAPE)table.cancelLabel();
   else if(msg==WM_LBUTTONDOWN)table.labelClick(lp);
   if(msg==WM_KEYDOWN||msg==WM_LBUTTONDOWN||msg==WM_COMMAND)return 0;
  }
  if(table.front&&wp==VK_F10&&(msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN||msg==WM_SYSKEYUP||msg==WM_KEYUP)){
   if((msg==WM_KEYDOWN||msg==WM_SYSKEYDOWN)&&!(lp&(1L<<30)))table.reviewNext();
   return 0;
  }
  if(table.front&&msg==WM_KEYDOWN&&(wp==VK_F8||wp==VK_F9)){
   if(!(lp&(1L<<30)))table.requestLabel(wp==VK_F9);
   return 0;
  }
  if(msg==WM_DROPFILES){DragFinish(reinterpret_cast<HDROP>(wp));return 0;}
  if(table.sim.enabled&&wp==VK_SPACE&&(msg==WM_KEYDOWN||msg==WM_KEYUP)){
   if(msg==WM_KEYUP||!(lp&(1L<<30)))table.manual(msg==WM_KEYDOWN);
   return 0;
  }
  if(table.editing){
   if(msg==WM_KEYDOWN&&wp==VK_ESCAPE){table.command(desk::PlaneUndo);return 0;}
   if(msg==WM_LBUTTONDOWN&&table.moveCorner(lp,true)){SetCapture(win);return 0;}
   if(msg==WM_MOUSEMOVE&&table.corner>=0){table.moveCorner(lp,false);return 0;}
   if(msg==WM_LBUTTONUP&&table.corner>=0){table.moveCorner(lp,false);table.corner=-1;ReleaseCapture();return 0;}
   if(msg==WM_CAPTURECHANGED)table.corner=-1;
   if((msg==WM_KEYDOWN||msg==WM_KEYUP)&&wp==VK_SPACE)return 0;
  }
  if(msg==WM_KEYDOWN){
   if(!(lp&(1L<<30))){
    if(wp==VK_ESCAPE&&table.guide.visible())table.command(table.guide.running()?desk::TestStop:desk::TestClose);
    else if(wp==VK_ESCAPE)table.leave();
    else if(wp==VK_SPACE&&!table.take.busy())table.calibrate();
   }
   return 0;
  }
  if(msg==WM_COMMAND){
   if(wp>=desk::Back&&wp<desk::CommandEnd)table.command(int(wp));
   return 0;
  }
  if(msg==WM_CAPTURECHANGED||msg==WM_LBUTTONUP){
   if(table.mouse>=0){table.mouse=-1;table.play();}
  }
  if(msg==WM_ACTIVATEAPP){table.clear();table.background=!wp;}
 }
 switch(msg){
 case WM_DROPFILES:{
  HDROP drop=reinterpret_cast<HDROP>(wp);
  UINT count=DragQueryFileW(drop,0xffffffff,nullptr,0);
  wstring file(DragQueryFileW(drop,0,nullptr,0)+1,0);
  file.resize(DragQueryFileW(drop,0,file.data(),UINT(file.size())));
  DragFinish(drop);
  if(count!=1)MessageBoxW(win,L"请一次拖入一首 MIDI。",L"导入",MB_OK);
  else imports::openFile(file);
  return 0;
 }
 case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize={1180,620};return 0;
 case WM_ERASEBKGND:return 1;
 case WM_MOUSEMOVE:{
  using namespace studio;
  hovered=hit(lp);
  if(table.active&&table.tuningSlider(pressed)){table.dragTuning(pressed,lp);return 0;}
  if(isSlider(pressed))adjustSlider(pressed,lp);
  if(scrub)fraction=std::clamp((GET_X_LPARAM(lp)/unit-88)/(W-176),0.f,1.f);
  return 0;
 }
 case WM_LBUTTONDOWN:{
  using namespace studio;
  pressed=hit(lp);
  if(table.active&&table.tuningSlider(pressed)){SetCapture(win);table.dragTuning(pressed,lp);return 0;}
  if(table.active&&pressed>=desk::KeyId){
   table.mouse=pressed-desk::KeyId;table.play();SetCapture(win);return 0;
  }
  if(pressed!=25&&pressed!=9&&pressed!=13&&!isSlider(pressed))settings=false;
  if(pressed)SetCapture(win);
  if(isSlider(pressed))adjustSlider(pressed,lp);
  if(pressed==12){scrub=true;piano.silence();SendMessage(win,WM_MOUSEMOVE,0,lp);}
  return 0;
 }
 case WM_CAPTURECHANGED:studio::pressed=0;scrub=false;return 0;
 case WM_LBUTTONUP:{
  using namespace studio;
  int id=pressed;
  if(table.active&&table.tuningSlider(id)){table.dragTuning(id,lp);pressed=0;ReleaseCapture();return 0;}
  if(isSlider(id)){
   adjustSlider(id,lp);
   if(!captureTesting){
    if(id==27)ofstream(root/"WaterfallTilt.txt")<<waterfallTilt<<"\n";
    else opacity.save();
   }
   ReleaseCapture();pressed=0;return 0;
  }
  if(scrub)seek(fraction*(song->clip.frames.size()-1));
  ReleaseCapture();pressed=0;scrub=false;
  if(id&&id==hit(lp)){
   if(id==1||id==28)pick(win,id==28);
   else if(id==20||id==21){if(follow!=(id==21))SendMessage(win,WM_COMMAND,3,0);}
   else SendMessage(win,WM_COMMAND,id,0);
  }
  return 0;
 }
 case WM_KEYDOWN:
  if((GetKeyState(VK_CONTROL)&0x8000)&&wp=='O'){imports::choose();return 0;}
  if(follow&&(wp==VK_LEFT||wp==VK_RIGHT)){
   SendMessage(win,WM_COMMAND,wp==VK_LEFT?16:17,0);return 0;
  }
  if(follow&&wp=='L'&&!(lp&(1L<<30))){markLoop();return 0;}
  break;
 case WM_COMMAND:
  if(wp>=10000&&wp<10000+course::route.size()){
   int step=int(wp)-10000;
   int index=course::route[step].index;
   loadChoice(index);
   if(selection==index){courseStep=step;follow=true;jumpGroup(0);}
   return 0;
  }
  if(wp>100&&wp<=100+menu.size()){loadChoice(int(wp)-101);return 0;}
  switch(LOWORD(wp)){
   case desk::Open:desk::mode.enter();break;
   case 2:
    if(follow&&!midi){connect();if(!midi){MessageBoxW(win,L"请连接 Digital Piano 再点 MIDI 重连。",L"跟练",MB_OK);break;}}
    if(follow?song->judge.done():song->clip.cursor>=song->clip.frames.size()-1)seek(0);
    setRun(song->clip.paused);break;
   case 3:segment={};follow=!follow;setRun(false);seek(song->clip.cursor);break;
   case 4:{
    segment={};setRun(false);auto pos=song->clip.cursor;
    if(!song->selectPart((song->part+1)%3))song->selectPart((song->part+2)%3);
    seek(pos);break;
   }
   case 5:speed=max(20,speed-5);break;
   case 6:speed=min(100,speed+5);break;
   case 7:segment={};seek(0);break;
   case 16:case 17:if(follow)jumpGroup(int(song->judge.completed())+(wp==16?-1:1));break;
   case 18:if(follow)markLoop();break;
   case 8:sheet=!sheet;break;
   case 9:{
    auto& mode=ghostMode();
    mode=mode==Ghost::Full?Ghost::Off:Ghost::Full;
    break;
   }
   case 14:
    level=level==Difficulty::Beginner?Difficulty::Normal:level==Difficulty::Normal?Difficulty::Strict:Difficulty::Beginner;
    song->judge.difficulty=level;song->judge.resetInput();events.clear();break;
   case 25:studio::settings=!studio::settings;break;
   case 26:studio::settings=false;break;
   case 13:focusMode=!focusMode;break;
   case 10:connect();break;
   case 19:if(camera.state==3)camera.state=2;break;
   case 15:if(camera.state&&camera.state!=4){camera.shutdown();}else{camera.start();}break;
   case 30:imports::choose();break;
   case 31:imports::edit();break;
   case 29:if(courseStep>=0&&courseStep+1<int(course::route.size()))
    SendMessage(win,WM_COMMAND,10001+courseStep,0);
    break;
   case 11:loadChoice((selection+1)%menu.size());break;
  }
 return 0;
 case WM_CLOSE:PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(win,msg,wp,lp);
}
void initWindow(HINSTANCE inst){
 InitCommonControls();SetProcessDPIAware();
 WNDCLASSW wc{};wc.style=CS_OWNDC;wc.lpfnWndProc=proc;wc.lpszClassName=L"NativePiano";wc.hInstance=inst;
 wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=CreateSolidBrush(RGB(12,24,41));RegisterClassW(&wc);
 host=CreateWindowW(L"NativePiano",L"piARno   /   Windows 钢琴练习室",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1360,850,nullptr,nullptr,inst,nullptr);
 view=host;
 DragAcceptFiles(host,TRUE);
 dc=GetDC(view);PIXELFORMATDESCRIPTOR fmt{};fmt.nSize=sizeof fmt;fmt.nVersion=1;
 fmt.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;fmt.iPixelType=PFD_TYPE_RGBA;fmt.cColorBits=32;fmt.cDepthBits=24;
 if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&fmt),&fmt)||!(rc=wglCreateContext(dc))||!wglMakeCurrent(dc,rc))throw runtime_error("OpenGL");
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR cmd,int){
 wchar_t path[MAX_PATH];GetModuleFileNameW(nullptr,path,MAX_PATH);root=fs::path(path).parent_path();
 bool test=wcsstr(cmd,L"--test")!=nullptr;
 // Reopening the studio must not claim the same camera twice.
 if(!test&&!wcsstr(cmd,L"--probe-camera")&&!wcsstr(cmd,L"--desk-check")){
  HWND existing=FindWindowW(L"NativePiano",nullptr);
  if(existing&&IsWindowVisible(existing)){
   if(IsIconic(existing))ShowWindow(existing,SW_RESTORE);
   SetForegroundWindow(existing);
   if(wcsstr(cmd,L"--desk"))PostMessage(existing,WM_COMMAND,desk::Open,0);
   return 0;
  }
 }
 captureTesting=test;
 if(!test){
  opacity.load();
  int tiltSetting;
  if(ifstream(root/"WaterfallTilt.txt")>>tiltSetting)waterfallTilt=std::clamp(tiltSetting,0,100);
  ifstream tutor(root/"TutorOpacity.txt");
  if(tutor)opacity.read(tutor);
  // Migrate only the keyboard preference from the translucent tutor.
  opacity.palm=opacity.demoPalm=opacity.tip=100;
  ifstream solid(root/"SolidTutorOpacity.txt");
  if(solid)opacity.read(solid);
 }
 ofstream log(root/(test?"NativeTest.log":wcsstr(cmd,L"--desk-check")?"DeskCheck.log":"Native.log"));
 try{
  catalog();song=make_unique<Song>();song->load(0);
  auto pcm=readSmall("grand.pcm");if(!piano.load(pcm.data(),pcm.size()))throw runtime_error("audio");
  initWindow(inst);
  if(wcsstr(cmd,L"--desk-check")){
   WAVEFORMATEX format{WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
   openAudio(format);
   auto& page=desk::mode;
   page.enter();
   auto start=desk::clockMs();
   while(desk::clockMs()-start<11000&&camera.state!=4&&page.live.status!=2){
    page.poll();page.renderPage();
    if(page.live.fps>0&&page.engine.now>0&&desk::clockMs()-start>4900)break;
    Sleep(12);
   }
   bool feeds=camera.state==2&&page.live.status==1&&page.engine.now>0;
   log<<"camera="<<camera.state.load()<<" tracker="<<page.live.status.load()
      <<" processed="<<(page.engine.now>0)<<" fps="<<page.live.fps.load()
      <<" audio="<<!page.monitor.error.load()<<endl;
   auto& keys=studio::buttons;
   bool ui=std::count_if(keys.begin(),keys.end(),[](auto hit){return hit.id>=desk::KeyId;})==24;
   if(feeds&&wcsstr(cmd,L"--tune-test")){
    page.command(desk::Tune);page.renderPage();
    auto initial=camera.tuning.snapshot();
    auto waitControl=[&](int i){
     for(int tries=0;tries<120&&camera.tuning.snapshot()[i].pending;tries++)Sleep(15);
     page.renderPage();
     return camera.tuning.snapshot()[i];
    };
    for(int i=0;i<2;i++){
     auto before=initial[i];
     if(!before.manual()){ui=false;continue;}
     int id=i?desk::BalanceBar:desk::ExposureBar;
     auto bar=find_if(keys.begin(),keys.end(),[&](auto& v){return v.id==id;});
     if(bar==keys.end()){ui=false;continue;}
     float fraction=(before.value-before.lo)>(before.hi-before.lo)/2?.4f:.6f;
     LPARAM xy=MAKELPARAM(int((bar->x+bar->w*fraction)*studio::unit),int((bar->y+16)*studio::unit));
     SendMessage(host,WM_LBUTTONDOWN,MK_LBUTTON,xy);
     SendMessage(host,WM_LBUTTONUP,0,xy);
     auto manual=waitControl(i);
     ui=ui&&!manual.failed&&!manual.automatic&&!manual.pending&&manual.value!=before.value;
     if(before.toggle()){
      page.command(i?desk::BalanceAuto:desk::ExposureAuto);
      auto automatic=waitControl(i);
      ui=ui&&!automatic.failed&&automatic.automatic;
     }
     page.command(desk::ResetImage);
     auto restored=waitControl(i);
     ui=ui&&!restored.failed&&before.automatic==restored.automatic&&(before.automatic||before.value==restored.value);
     log<<"property "<<i<<" initial "<<before.value<<" manual "<<manual.value<<" restored "<<restored.value<<" ok "<<ui<<endl;
    }
   }
   bool soundOK=!page.monitor.error&&audio;
   page.leave(false);closeAudio();
   const int gl=glGetError();
   log<<"keys="<<ui<<" gl="<<gl<<" stopped="<<!camera.state<<endl;
   return feeds&&ui&&soundOK&&!gl?0:2;
  }
  if(wcsstr(cmd,L"--probe-camera")){
   camera.start();
   for(int iteration=0;iteration<150&&camera.state<3;iteration++)Sleep(100);
   log<<"state "<<camera.state.load()<<endl;
   render();log<<"size "<<camera.w<<" "<<camera.h<<" gl "<<glGetError()<<endl;
   camera.shutdown();return 0;
  }
  if(test){
   desk::testLesson();log<<"finger lesson OK"<<endl;
   desk::testPair();log<<"pair gate OK"<<endl;
   harmony::test();log<<"harmony OK"<<endl;
   if(fs::exists(root/"sleeve.raw")){
    vector<unsigned char> gray(640*360);ifstream input(root/"sleeve.raw",ios::binary);
    if(!input.read((char*)gray.data(),gray.size())||!camera.detect(gray))throw runtime_error("detector");
    auto moved=camera.grid;
    for(size_t i=0;i<moved.size();i+=2)moved[i]+=.014f;
    if(!Camera::consistent(camera.grid,camera.grid)||Camera::consistent(camera.grid,moved))throw runtime_error("camera consensus");
    log<<"camera fixture OK"<<endl;
   }
   captureTest=true;song->clip.cursor=240;render();
   // Exercise the same client-coordinate mapping and capture path as a drag.
   auto at=[](int x,int y){return MAKELPARAM(int(studio::unit*x),int(studio::unit*y));};
   int bar=int(studio::H-60);
   SendMessage(host,WM_LBUTTONDOWN,0,at(200,bar));
   SendMessage(host,WM_MOUSEMOVE,0,at(720,bar));
   if(!scrub||song->clip.cursor!=240)throw runtime_error("scrub preview");
   SendMessage(host,WM_LBUTTONUP,0,at(720,bar));
   if(scrub||abs(song->clip.cursor-8154)>30)throw runtime_error("scrub release");
   log<<"scrub OK"<<endl;
   follow=true;seek(0);
   auto& gate=song->judge;
   for(size_t i=0;i<gate.count();i++){
    gate.seekPractice(song->clip,i);
    if(prompt(0).keys!=gate.target()||prompt(1).keys!=gate.groupKeys(i+1))throw runtime_error("focus groups");
   }
   auto& clip=song->clip;
   clip.paused=false;
   const int chord[]={49,54,58,61,66,70,75}, digits[]={5,3,2,1,1,2,4};
   // Each preview must become the active rail at the exact same height.
   RailMotion motion;
   for(size_t i=0;i<gate.count();++i){
    gate.seekPractice(clip,i);
    if(i)clip.cursor=gate.onset(i-1);
    auto now=prompt(0),next=prompt(1);
    float prior=motion.previewY;
    motion.frame(i,now,next);
    if(i&&abs(motion.y-prior)>.001f)throw runtime_error("rail jump");
    double duration=now.seconds;
    for(int tick=1;tick<=20;tick++){
     float before=motion.y;
     now.seconds=duration*(20-tick)/20;
     motion.advance(.016,1);motion.frame(i,now,next);
     if(motion.y>before+.001f||motion.y<0)throw runtime_error("rail travel");
    }
    if(motion.y!=0)throw runtime_error("rail landing");
   }
   {
    RailMotion testRail;
    Prompt chord,single;
    chord.keys.set(60);chord.keys.set(64);single.keys.set(67);
    chord.sustain[60]=1;chord.sustain[64]=.25;
    testRail.frame(0,chord,single);
    testRail.frame(1,single,{});
    if(testRail.tailSize(60)!=53)throw runtime_error("tail onset");
    testRail.advance(.26,.5);
    if(testRail.tailSize(60)<45||testRail.tailSize(64)<24)throw runtime_error("tail cut");
    testRail.frame(2,{},{});
    testRail.advance(.13,1);
    if(testRail.tailSize(60)<38||testRail.tailSize(64)!=0)throw runtime_error("overlap");
    Keys stillDown=chord.keys;
    if((stillDown&testRail.visibleTails())!=Keys{}.set(60))throw runtime_error("short key feedback lingered");
    testRail.advance(1,1);
    if((stillDown&testRail.visibleTails()).any())throw runtime_error("held feedback after tail");
    log<<"key feedback follows note tails OK"<<endl;
    if(testRail.tail.keys.any())throw runtime_error("tail release");
    log<<"independent note tails OK"<<endl;
   }
   follow=false;
   for(size_t i=0;i<gate.count();i++){
    clip.cursor=gate.onset(i);
    auto p=previewGroup();
    if(i+1==gate.count()?p.keys.any():(gate.onset(i+1)-clip.cursor<=waterfallSeconds*clip.fps&&p.keys!=gate.groupKeys(i+1)))throw runtime_error("demo preview");
   }
   {
    Prompt chord;chord.keys.set(48).set(51).set(55).set(58);
    if(studio::blackCount(chord)!=2||registerInk(48)==registerInk(55))throw runtime_error("pitch palette");
    bool captured=false;
    for(size_t i=1;i<gate.count();++i){
     if(gate.groupKeys(i).count()!=4)continue;
     clip.cursor=max(gate.onset(i-1),gate.onset(i)-24);
     Prompt next=previewGroup();
     if(studio::blackCount(next)!=2)continue;
     if(next.keys!=gate.groupKeys(i))throw runtime_error("mixed chord preview");
     sheet=false;captureTest=true;render();
     fs::copy_file(root/"PianoNative.ppm",root/"RegisterChord.ppm",fs::copy_options::overwrite_existing);
     sheet=true;captureTest=true;render();sheet=false;
     fs::copy_file(root/"PianoNative.ppm",root/"RegisterScore.ppm",fs::copy_options::overwrite_existing);
     captured=true;log<<"Moonlight mixed chord "<<i+1<<endl;
     break;
    }
    if(!captured)throw runtime_error("missing Moonlight 2+2 chord");
    log<<"mixed chord 2 white 2 black OK"<<endl;
   }
   int singles=0;
   for(size_t i=0;i<gate.count();++i){
    clip.cursor=gate.onset(i);
    auto beat=tutorBeat();
    if(beat.notes.keys.none()||(beat.notes.keys&~gate.groupKeys(i)).any()||beat.progress!=0)
     throw runtime_error("demo ring ownership");
    if(singles<3){
     singles=gate.groupKeys(i).count()==1?singles+1:0;
     if(singles==3){
      for(int n=0;n<3;n++){
       size_t q=i-2+n;
       clip.cursor=gate.onset(q);
       if(q+1<gate.count()){
        double mid=(gate.onset(q)+gate.onset(q+1))*.5;
        if((clip.frames[size_t(mid)].keys&gate.groupKeys(q)).any())clip.cursor=mid;
       }
       if(tutorBeat().notes.keys!=gate.groupKeys(q))throw runtime_error("single circle handoff");
       captureTest=true;render();
       fs::copy_file(root/"PianoNative.ppm",root/("TutorStep"+to_string(n+1)+".ppm"),fs::copy_options::overwrite_existing);
      }
     }
    }
   }
   if(singles!=3)throw runtime_error("three consecutive notes");
   follow=true;
   log<<"demo preview OK"<<endl;
   for(size_t i=0;i<gate.count();++i){
    gate.seekPractice(clip,i);
    auto beat=tutorBeat();
    if(!beat.ready||beat.notes.keys!=gate.groupKeys(i))throw runtime_error("waiting circle timing");
    if(i&&gate.onset(i)>gate.onset(i-1)){
     clip.cursor=gate.onset(i)-1;
     if(tutorBeat().ready)throw runtime_error("early circle timing");
    }
   }
   int heldThumbCases=0;
   for(size_t i=0;i<gate.count();++i){
    gate.seekPractice(clip,i);
    auto mask=tutorBeat().fingers();
    auto& pose=clip.frames[clip.index()];
    if(!((pose.mask[0]&~mask[0]|pose.mask[1]&~mask[1])&1u))continue;
    ++heldThumbCases;
    if(heldThumbCases<=3||i==17){
     sheet=true;render();sheet=false;
     for(int d=0;d<10;d++){
      bool expected=(mask[d/5]>>(d%5))&1u;
      if((song->tipVertex[d]>=0)!=expected)throw runtime_error("extra finger highlight");
      int v=4*song->allTips[d];
      if(v<0||(!expected&&hands.colors[v]>220&&hands.colors[v+1]>170&&hands.colors[v+2]<100))
       throw runtime_error("sustained finger still gold");
     }
    }
   }
   if(!heldThumbCases)throw runtime_error("missing sustained thumb fixture");
   log<<"sustained thumbs filtered "<<heldThumbCases<<endl;
   log<<"one group at a time OK"<<endl;
   log<<"rail continuity OK "<<gate.count()<<endl;
   gate.seekPractice(clip,53);
   if(gate.difficulty!=Difficulty::Beginner||gate.target().count()!=7)throw runtime_error("beginner default");
   for(int i=0;i<7;i++){
    if(prompt(0).fingers[chord[i]]!=digits[i])throw runtime_error("chord finger");
    gate.update(clip,.05,true,false,{{chord[i],true}});
    if(i<6&&tutorBeat().notes.keys!=gate.missing())throw runtime_error("completed finger still lit");
    if(i==3){
     captureTest=true;render();
     if(song->tipVertex[0]>=0||song->tipVertex[5]<0)throw runtime_error("partial chord thumbs");
     if(ghostMode()!=Ghost::Full||hands.vertices.size()!=2*2380*3)throw runtime_error("persistent chord hands");
     int bright=0;
     for(size_t v=3;v<hands.colors.size();v+=4){
      if(hands.colors[v]!=255)throw runtime_error("translucent tutor");
      if(hands.colors[v-3]>195&&hands.colors[v-2]>150&&hands.colors[v-1]<100)++bright;
     }
     if(bright<30)throw runtime_error("finger highlight");
     auto defaults=opacity;
     SendMessage(host,WM_COMMAND,25,0);render();
     if(!studio::settings||studio::hit(at(320,int(studio::H-125)))!=23)throw runtime_error("settings menu");
     auto drag=[&](int dy,int pos){
      int y=int(studio::H-125)+dy;
      SendMessage(host,WM_LBUTTONDOWN,0,at(320,y));
      SendMessage(host,WM_MOUSEMOVE,0,at(pos,y));
      SendMessage(host,WM_LBUTTONUP,0,at(pos,y));
      render();
     };
     int savedTilt=waterfallTilt;
     drag(-56,248);
     if(waterfallTilt!=0)throw runtime_error("flat waterfall");
     drag(-56,406);
     if(waterfallTilt!=100)throw runtime_error("tilted waterfall");
     waterfallTilt=savedTilt;
     auto alpha=[](int i){return hands.colors[4*i+3];};
     drag(-28,248);
     if(opacity.palm||opacity.tip!=defaults.tip||alpha(745)<100)throw runtime_error("tip isolation");
     drag(0,248);
     for(size_t v=3;v<hands.colors.size();v+=4)if(hands.colors[v])throw runtime_error("zero opacity");
     drag(-28,406);
     if(opacity.palm!=100||opacity.tip||alpha(745))throw runtime_error("palm isolation");
     drag(0,406);
     if(opacity.tip!=100||alpha(745)<150)throw runtime_error("tip maximum");
     auto oldMode=ghostMode();
     ghostMode()=Ghost::Off;render();
     drag(28,248);
     if(opacity.key||opacity.palm!=100||opacity.tip!=100)throw runtime_error("key isolation");
     drag(28,406);
     if(opacity.key!=100)throw runtime_error("key maximum");
     ghostMode()=oldMode;
     SendMessage(host,WM_COMMAND,26,0);
     opacity=defaults;render();
     OverlayOpacity settings;
     istringstream legacy("13 68"),saved("31 86 0");
     settings.read(legacy);
     if(settings.palm!=13||settings.tip!=68||settings.key!=57)throw runtime_error("legacy opacity");
     settings.read(saved);
     if(settings.key!=0||settings.demoPalm!=100)throw runtime_error("saved key opacity");
     istringstream glass("100 90 80 32");
     settings.read(glass);
     if(settings.hand(true)!=32||settings.hand(false)!=100)throw runtime_error("demo palm isolation");
     log<<"opacity sliders OK"<<endl;
     log<<"opaque guide OK "<<bright<<" accents"<<endl;
     fs::copy_file(root/"PianoNative.ppm",root/"ChordPreview.ppm",fs::copy_options::overwrite_existing);
    }
    gate.update(clip,.05,true,false,{{chord[i],false}});
    if(i<6&&(prompt(0).keys.count()!=7||gate.missing().count()!=6-i))throw runtime_error("partial chord");
   }
   if(gate.completed()!=54)throw runtime_error("seven notes");
   for(double gap:{.30,.45,.11,.15}){
    if(gap==.30||gap==.11)SendMessage(host,WM_COMMAND,14,0);
    gate.seekPractice(clip,53);
    vector<practice::Change> presses;
    for(int k:chord)presses.push_back({k,true,k==75?1+gap:1});
    gate.update(clip,.01,true,false,presses);
    if((gate.completed()==54)!=(gap==.30||gap==.11))throw runtime_error("difficulty timing");
   }
   SendMessage(host,WM_COMMAND,14,0);
   log<<"seven notes and timing OK"<<endl;
   jumpGroup(53);markLoop();
   SendMessage(host,WM_COMMAND,17,0);markLoop();
   if(segment.a!=53||segment.b!=54||gate.completed()!=53||prompt(2).keys.any())throw runtime_error("loop markers");
   for(int n=53;n<=54;n++){
    clip.cursor=gate.stop();vector<practice::Change> keys;
    for(int k=28;k<=100;k++)if(gate.target()[k]){keys.push_back({k,true});keys.push_back({k,false});}
    gate.update(clip,.016,true,false,keys);
   }
   if(gate.completed()!=55)throw runtime_error("loop end");
   update(.016);
   if(segment.round!=2||gate.completed()!=53)throw runtime_error("loop rewind");
   markLoop();if(segment.active())throw runtime_error("loop clear");
   jumpGroup(54);SendMessage(host,WM_COMMAND,16,0);
   if(gate.completed()!=53)throw runtime_error("previous group");
   harmony::played.add(1,Keys{}.set(60));
   jumpGroup(53);
   if(harmony::played.count)throw runtime_error("jump retained chord");
   log<<"practice loop OK"<<endl;
   clip.paused=true;
   gate.seekPractice(song->clip,7);song->clip.cursor=gate.stop();
   auto input=[](int status,int k,int velocity){
    receiveMidi(nullptr,MIM_DATA,0,status|(k<<8)|(velocity<<16),0);drainMidi();
   };
   input(144,60,85);input(144,73,62);input(144,75,64);
   if(held.count()!=3||!held[60]||!held[73]||!held[75])throw runtime_error("held chord");
   captureTest=true;render();
   input(128,73,0);input(144,60,0);
   if(held.count()!=1||!held[75])throw runtime_error("release");
   input(128,75,0);events.clear();
   if(held.any())throw runtime_error("stuck glow");
   harmony::played={};
   for(int key:{60,64,67}){
    input(144,key,80);input(128,key,0);
    for(int i=0;i<harmony::played.count;i++)harmony::played.groups[i].time-=.4;
   }
   if(held.any()||harmony::sequence(harmony::played,GetTickCount64()*.001).title!=L"C")
    throw runtime_error("released MIDI arpeggio");
   captureTest=true;render();
   fs::copy_file(root/"PianoNative.ppm",root/"Arpeggio.ppm",fs::copy_options::overwrite_existing);
   events.clear();harmony::played={};
   log<<"MIDI arpeggio OK"<<endl;
   draw.clear();keyGlow(60,mint);keyGlow(73,mint);
   if(draw.indices.empty()||draw.vertices.size()!=156)throw runtime_error("key contours");
   KeyLight pulse;
   pulse.change(true,100,1.);
   if(pulse.intensity(1.03)<=pulse.intensity(1.))throw runtime_error("attack");
   pulse.change(false,0,1.2);
   if(!(pulse.intensity(1.2)>pulse.intensity(1.3)&&pulse.intensity(1.3)>0&&pulse.intensity(1.42)==0))throw runtime_error("release fade");
   Camera::KeyImage filter;
   Camera::Grid fixture{};
   vector<BYTE> shot(640*360*4);
   for(int i=0;i<640*360;i++){shot[i*4]=230;shot[i*4+1]=180;shot[i*4+2]=138;}
   for(int i=0;i<44*21;i++){fixture[i*2]=float(i%44)/43;fixture[i*2+1]=float(i/44)/20;}
   for(int y=100;y<210;y++)for(int x=280;x<360;x++){
    auto* q=shot.data()+(y*640+x)*4;q[0]=124;q[1]=104;q[2]=115;
   }
   filter.process(shot,640,360,fixture);
   auto* keyPixel=shot.data()+4*(150*640+160);
   auto* handPixel=shot.data()+4*(150*640+320);
   if(abs(keyPixel[0]-keyPixel[2])>3||keyPixel[3]>5||handPixel[3]<220)throw runtime_error("balance and foreground");
   Camera::Grid warped=fixture;
   for(int k=0;k<44;k++)warped[2*(44*7+k)]+=(k%2?.15f:-.15f)/43;
   Camera::Grid corrected;
   camera.handMesh(shot,640,360,warped,corrected);
   const int edge=2*(44*7+21);
   if(abs(corrected[edge]-fixture[edge])>.055f/43||corrected[edge-28]!=warped[edge-28])
    throw runtime_error("hand mesh continuity");
   // The fixture partially covers the lip. Both axes must blend by the
   // same measured fraction, without moving the white front.
   float coverage=(corrected[edge]-warped[edge])/(fixture[edge]-warped[edge]);
   float expectedY=fixture[edge+1]+coverage*(Camera::bedDepth(7)/20.f-fixture[edge+1]);
   if(abs(corrected[edge+1]-expectedY)>.0001f||
      corrected[edge+88*5+1]!=fixture[edge+88*5+1])throw runtime_error("finger depth continuity");
   log<<"key feedback and camera matte OK"<<endl;
   focusMode=false;
   for(auto expected:{Ghost::Off,Ghost::Full}){
    SendMessage(host,WM_COMMAND,9,0);
    if(ghostMode()!=expected)throw runtime_error("ghost switch");
    render();
   }
   if(showHand!=Ghost::Full)throw runtime_error("independent ghost switch");
   focusMode=true;
   log<<"focus OK"<<endl;
   {
    Song wedding;wedding.load(repertoire::weddingIndex);
    if(!wedding.selectPart(2))throw runtime_error("right hand");
    auto& gate=wedding.judge;auto& clip=wedding.clip;
    int matched=0,crossed=0;
    for(auto& a:wedding.motion.arcs[1])if(a.source){
     ++matched;
     if(a.crossing)++crossed;
    }
    if(matched<100||crossed<4)throw runtime_error("missing captured transitions "+to_string(matched)+" "+to_string(crossed));
    log<<"captured right transitions "<<matched<<" crossings "<<crossed<<endl;
    HandSurface sample;
    bool tucked=false;
    for(int i=1178;i<=1206;++i){
     clip.cursor=i;wedding.hands(sample,false,{});
     auto& frame=clip.frames[i];
     auto tip=[&](int d){return sample.vertices.data()+3*RecitalSkin::fingertip(d);};
     if(tip(0)[0]>tip(1)[0]&&tip(0)[2]>tip(1)[2])tucked=true;
     for(int f=0;f<5;f++)if(frame.mask[1]&(1u<<f))
      if(abs(tip(f)[0]-frame.hand[1][5+5*f].x)>.0001f)throw runtime_error("contact drift");
    }
    if(!tucked)throw runtime_error("missing thumb under");
    // Check every matched attack, including repeated seeks and both hands.
    for(int h=0;h<2;++h){
     wedding.selectPart(h+1);
     for(const auto& arc:wedding.motion.arcs[h])if(arc.source){
      clip.cursor=arc.start;
      wedding.hands(sample,false,{});
      auto& frame=clip.frames[arc.start];
      for(int f=0;f<5;++f)if(frame.mask[h]&(1u<<f)){
       auto v=sample.vertices.data()+3*RecitalSkin::fingertip(f);
       for(int axis=0;axis<3;axis++)
        if(!isfinite(v[axis])||abs(v[axis]-frame.hand[h][5+5*f][axis])>.0001f)
         throw runtime_error("retargeted contact");
      }
     }
    }
    log<<"transfer contact OK"<<endl;
    gate.seekPractice(clip,7);clip.paused=false;clip.fineSpeed=.55f;
    if(gate.count()!=650||!gate.missing()[81])throw runtime_error("wedding target");
    events.clear();
    receiveMidi(nullptr,MIM_DATA,0,0x90|(82<<8)|(43<<16),0);
    receiveMidi(nullptr,MIM_DATA,0,0x80|(82<<8),0);
    drainMidi();gate.update(clip,.016,true,false,events);events.clear();
    if(gate.completed()!=7)throw runtime_error("wrong note advanced");
    receiveMidi(nullptr,MIM_DATA,0,0x90|(81<<8)|(61<<16),0);
    receiveMidi(nullptr,MIM_DATA,0,0x90|(81<<8),0);
    drainMidi();gate.update(clip,.016,true,false,events);events.clear();
    if(gate.completed()!=8||held.any())throw runtime_error("A5 stalled");
    log<<"MIDI wedding A5 group 8 -> 9 OK"<<endl;
   }
   int total=0;
   if(fs::exists(root/"Czerny")&&count_if(menu.begin(),menu.end(),[](auto& r){return r.id>=5000&&r.id<6000;})!=170)throw runtime_error("incomplete books");
   for(auto& row:menu){
    log<<row.id<<" "<<flush; song=make_unique<Song>();song->load(row.id);
    if(!song->judge.count())throw runtime_error("groups");
    song->clip.cursor=song->judge.stop();follow=true;sheet=false;render();
    if(draw.indices.empty()||glGetError()!=GL_NO_ERROR)throw runtime_error("render");
    if(row.id>=5000&&row.id<6000){
     int adapted=0;
     for(auto& hand:song->motion.arcs)for(auto& arc:hand)if(arc.source)++adapted;
     log<<"groups "<<song->judge.count()<<" adapted "<<adapted<<" ";
     if(row.id==5000||row.id==5100||row.id==5130){
      selection=int(&row-menu.data());courseStep=course::at(selection);
      captureTest=true;render();
      fs::copy_file(root/"PianoNative.ppm",root/("Course"+to_string(row.id)+".ppm"),fs::copy_options::overwrite_existing);
      courseStep=-1;selection=0;
     }
    }
   if(row.id==repertoire::weddingIndex){
    auto oldSelection=selection;selection=&row-menu.data();
    song->selectPart(2);jumpGroup(69);
    for(int n:{0,5,11}){
     song->clip.cursor=song->judge.onset(69)+n;
     captureTest=true;render();
     fs::copy_file(root/"PianoNative.ppm",root/("Pass"+to_string(n)+".ppm"),fs::copy_options::overwrite_existing);
    }
    jumpGroup(77);captureTest=true;render();
    selection=oldSelection;
    fs::copy_file(root/"PianoNative.ppm",root/"WeddingHands.ppm",fs::copy_options::overwrite_existing);
    song->selectPart(0);jumpGroup(0);
   }
    if(hands.indices.empty()||glGetError()!=GL_NO_ERROR)throw runtime_error("hands");
    if(row.id>=4000&&row.id<5000){
     log<<"groups "<<song->judge.count()<<" ";
     for(int p:{1,2})if(song->selectPart(p))log<<"part "<<p<<" groups "<<song->judge.count()<<" ";
    }
    if(row.id>=4000&&row.id<5000){
     song->selectPart(0);song->clip.cursor=song->judge.stop();
     follow=false;sheet=true;
     auto savedOpacity=opacity;
     opacity.tip=opacity.demoPalm=opacity.key=100;
     captureTest=true;render();
     if(hands.colors.empty())throw runtime_error("missing demo hand");
     for(size_t v=3;v<hands.colors.size();v+=4)
      if(hands.colors[v]!=255)throw runtime_error("translucent demo");
     log<<"solid demo vertices "<<hands.colors.size()/4<<" ";
     opacity=savedOpacity;
     auto highlighted=tutorBeat().fingers();
     for(int d=0;d<10;++d){
      int v=song->tipVertex[d];
      if((v>=0)!=bool(highlighted[d/5]&(1u<<(d%5))))throw runtime_error("demo finger mask");
      if(v>=0){
       if(hands.colors.at(4*v)<220||hands.colors.at(4*v+1)<170||hands.colors.at(4*v+2)>100)
        throw runtime_error("expected gold demo fingertip");
      }
     }
     fs::copy_file(root/"PianoNative.ppm",root/"DemoTips.ppm",fs::copy_options::overwrite_existing);
     sheet=false;captureTest=true;render();
     fs::copy_file(root/"PianoNative.ppm",root/"DemoRails.ppm",fs::copy_options::overwrite_existing);
     follow=true;sheet=false;
    }
    total+=song->mesh;log<<"ok\n";
   }
   if(fs::exists(root/"Czerny")){
    for(int i=0;i<int(course::route.size());i++){
     int id=menu[course::route[i].index].id;
     if(id!=5000&&id!=5100&&id!=5130)continue;
     SendMessage(host,WM_COMMAND,10000+i-1,0);
     if(courseStep!=i-1||!follow)throw runtime_error("course warmup");
     SendMessage(host,WM_COMMAND,29,0);
     if(courseStep!=i||menu[selection].id!=id||!song->clip.paused||song->judge.completed())throw runtime_error("next lesson");
     for(int hand:{1,2,0})if(!song->selectPart(hand))throw runtime_error("course hands");
     follow=false;sheet=true;render();sheet=false;follow=true;
    }
    log<<"course navigation and split OK"<<endl;
    courseStep=-1;selection=0;
   }
   imports::testImport(log);
   song=make_unique<Song>();song->load(0);auto& j=song->judge;auto& c=song->clip;
   c.paused=false;
   for(int i=0;i<50000&&!j.done();i++){
    vector<practice::Change> changes;
    for(int k=28;k<=100;k++)if(held[k])changes.push_back({k,false});
    held.reset();
    if(j.waiting(c.cursor)){held=j.missing();for(int k=28;k<=100;k++)if(held[k])changes.push_back({k,true});}
    j.update(c,.05,true,false,changes);
   }
   sheet=true;render();
   if(menu.size()!=99+imports::library.size()+localScores.size()+count_if(menu.begin(),menu.end(),[](auto& r){return r.id>=5000&&r.id<6000;})||total!=70||j.completed()!=MoonParts::total(MoonParts::Both)||j.review.wrong||glGetError())throw runtime_error("practice");
   const auto completed=j.completed();
   for(int part:{1,2}){
    if(!song->selectPart(part)||j.count()!=MoonParts::total(MoonParts::Part(part)))throw runtime_error("split");
    c.cursor=240;sheet=false;render();
   }
   log<<"PASS "<<menu.size()<<" entries, "<<total<<" meshes, "<<completed<<" groups"<<endl;return 0;
  }
  if(wcsstr(cmd,L"--preview"))seek(240);
  if(wcsstr(cmd,L"--practice")&&!localScores.empty()){
   for(int i=0;i<int(menu.size());++i)if(menu[i].id==4000){
    loadChoice(i);follow=!wcsstr(cmd,L"--demo");jumpGroup(0);break;
   }
  }else if(wcsstr(cmd,L"--chord")){follow=true;song->judge.seekPractice(song->clip,53);}
  else if(wcsstr(cmd,L"--focus")){follow=true;seek(0);song->clip.cursor=song->judge.stop();}
  int piece,part,group,percent;
  if(swscanf(cmd,L"--resume %d %d %d %d",&piece,&part,&group,&percent)==4){
   for(int i=0;i<int(menu.size());i++)if(menu[i].id==piece){
    loadChoice(i);follow=true;speed=std::clamp(percent,20,100);
    if(part>=0&&part<=2)song->selectPart(part);
    jumpGroup(max(1,group)-1);setRun(!wcsstr(cmd,L"--paused"));break;
   }
  }
  if(wcsstr(cmd,L"--trace-midi"))midiTrace.open(root/"PracticeMidi.log");
  ShowWindow(host,SW_SHOWMAXIMIZED);
  if(!wcsstr(cmd,L"--desk"))connect();
  if(wcsstr(cmd,L"--front")&&!wcsstr(cmd,L"--desk"))camera.start();
  WAVEFORMATEX wave{WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
  openAudio(wave);
  log<<"MIDI="<<bool(midi)<<" audio="<<bool(audio)<<" GL="<<glGetString(GL_RENDERER)<<endl;
  desk::mode.take.enabled=wcsstr(cmd,L"--desk-collect")!=nullptr;
  desk::mode.dual=wcsstr(cmd,L"--desk-dual")!=nullptr;
  if(wcsstr(cmd,L"--desk-glove")){desk::mode.port.enabled=true;desk::mode.port.next();desk::mode.dual=false;desk::mode.take.enabled=false;}
  if(wcsstr(cmd,L"--desk-sim")){
   auto& m=desk::mode;m.port.enabled=true;m.dual=true;m.take.enabled=false;
   m.requestSurface=wcsstr(cmd,L"--desk-surface")!=nullptr;
   if(wcsstr(cmd,L"--desk-secondary-first"))m.index=1;
   m.sim.select(m.port.gate,wcsstr(cmd,L"--desk-space")?glove::Simulator::Manual:glove::Simulator::CameraTap);
  }
  desk::mode.front=wcsstr(cmd,L"--desk-front")!=nullptr;
  if(desk::mode.front)desk::mode.playerView=false;
  desk::mode.metricLive=wcsstr(cmd,L"--desk-metric")!=nullptr;
  desk::mode.nativeHD=wcsstr(cmd,L"--desk-hd")!=nullptr;
  desk::mode.sbs=wcsstr(cmd,L"--desk-sbs")!=nullptr;
  desk::mode.heightGate=wcsstr(cmd,L"--desk-height-gate")!=nullptr;
  bool paperStart=desk::mode.front&&desk::mode.sim.enabled&&wcsstr(cmd,L"--desk-a4");
  if(paperStart)desk::mode.metricLive=true;
  if(wcsstr(cmd,L"--desk-trace"))desk::mode.startTrace();
  if(wcsstr(cmd,L"--desk"))desk::mode.enter();
  if(desk::mode.port.enabled)SetWindowTextW(host,desk::mode.front?L"piARno · 前置双摄桌面琴":desk::mode.sim.enabled?L"piARno · 虚拟手套模拟器":L"piARno · 右手食指手套联调");
  if(paperStart){desk::mode.beginPaper();SetWindowTextW(host,L"piARno · 双目 A4 屏幕钢琴");}
  if(wcsstr(cmd,L"--desk-learn"))desk::mode.engine.lesson.step=0;
  if(wcsstr(cmd,L"--tune"))desk::mode.tuningOpen=true;
  auto last=chrono::steady_clock::now();bool run=true;
  while(run){
   MSG msg;while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
    if(msg.message==WM_QUIT){run=false;break;}
    if(!desk::mode.active&&msg.message==WM_KEYDOWN&&msg.wParam==VK_SPACE){SendMessage(host,WM_COMMAND,2,0);continue;}
    TranslateMessage(&msg);DispatchMessage(&msg);
   }
   auto now=chrono::steady_clock::now();double dt=chrono::duration<double>(now-last).count();
   if(dt>=.015){last=now;update(min(.1,dt));}else{
    // Consume new landmarks between renders in camera tap mode only.
    auto& m=desk::mode;
    HANDLE event=m.active&&m.cameraTap()&&!m.background&&!m.pausedInput?m.live.resultReady:nullptr;
    if(event){
     if(MsgWaitForMultipleObjects(1,&event,FALSE,5,QS_ALLINPUT)==WAIT_OBJECT_0)m.poll();
    }else MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);
   }
  }
  desk::mode.leave(false);
  if(midi){midiInStop(midi);midiInReset(midi);midiInClose(midi);}
  if(audio){waveOutReset(audio);for(auto& b:blocks)waveOutUnprepareHeader(audio,&b.header,sizeof b.header);}closeAudio();
  wglMakeCurrent(nullptr,nullptr);wglDeleteContext(rc);ReleaseDC(view,dc);DestroyWindow(host);
 }catch(exception& e){
  log<<"FAIL "<<e.what()<<endl;if(!test)MessageBoxW(nullptr,wide(e.what()).c_str(),L"piARno",MB_OK);return 1;
 }
 return 0;
}
