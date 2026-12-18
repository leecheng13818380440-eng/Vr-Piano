#define NOMINMAX
#define UNICODE
#include "Duet.h"
#include "RecordedLessons.h"
#include "Repertoire.h"
#include "RecitalSkin.h"
#include "PerformanceScore.h"
#include "GrandPiano.h"
#include <windows.h>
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
void catalog(){
 for(int i=0;i<repertoire::count;i++)if(!repertoire::study(i))
  menu.push_back({i,L"曲目   "+wide(repertoire::list[i].title)});
 for(int i=0;i<int(desktop::E::Count);i++)menu.push_back({2000+i,L"基础   "+wide(desktop::basics[i])});
 for(int i=0;i<recorded::count;i++)menu.push_back({1000+i,L"真人课   "+to_wstring(i+1)+L"   "+wide(recorded::list[i].title)});
 for(int i=0;i<coordination::count;i++)menu.push_back({3000+i,L"双手   "+wide(coordination::pieces[i].title)});
}
struct Song {
 Mapping file,adapted;
 RecitalSkin skin;
 recorded::Session session;
 PianoLeap full,clip;
 MoonPractice judge;
 Timeline timeline;
 int stride=1,part=0;
 bool mesh=false;
 void load(int id){
  PianoLeap src;
  const auto* lesson=id>=1000&&id<2000?&recorded::list[id-1000]:nullptr;
  int i=lesson?recorded::asset(lesson->source):id;
  size_t offset=0,samples=0;
  bool ok=true;
  if(id>=3000)coordination::build(src,id-3000);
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
  if(!selectPart(part))throw runtime_error("empty part");
 }
 bool selectPart(int p){
  PianoLeap next;MoonParts::select(next,full,MoonParts::Part(p));
  MoonPractice trial;trial.start(next);if(!trial.count())return false;
  clip=move(next);judge=move(trial);part=p;
  timeline.capture(clip);timeline.meter(clip.sixteenths);clip.paused=true;
  return true;
 }
 void hands(HandSurface& out){
  out.clear();auto& f=clip.frames[clip.index()];
  double sample=session.sourceFrames.empty()?clip.cursor:session.sourceTime(clip.cursor);
  for(int h=0;h<2;h++)if(!part||part==h+1){
   OVR::Vector3f eye{0,.65f,.24f};
   if(mesh)skin.draw(out,h,sample/stride,OVR::Matrix4f::Identity(),eye,f.mask[h],clip.fingerLight(h));
   else if(f.hand[h][1].LengthSq()>.000001f)skin.draw(out,h,0,OVR::Matrix4f::Identity(),eye,f.mask[h],clip.fingerLight(h),f.hand[h].data());
  }
 }
};

unique_ptr<Song> song;
GrandPiano piano;
HMIDIIN midi;
HWAVEOUT audio;
HWND host,view,works,transport,modeBtn,partBtn,tempo,progress,status;
HDC dc;HGLRC rc;
bool follow=false,sheet=false,scrub=false,showHand=true;
bool captureTest=false; int speed=50,selection=0;
vector<practice::Change> events;
Keys held;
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
void connect(){
 if(midi){midiInStop(midi);midiInReset(midi);midiInClose(midi);midi=nullptr;}
 events.clear();held.reset();song->judge.resetInput();
 for(UINT i=0;i<midiInGetNumDevs();i++){
  MIDIINCAPSW caps{};
  if(midiInGetDevCapsW(i,&caps,sizeof caps))continue;
  wstring n=caps.szPname;
  if(n.find(L"Piano")==wstring::npos&&n.find(L"YAMAHA")==wstring::npos&&n.find(L"P-121")==wstring::npos)continue;
  if(!midiInOpen(&midi,i,(DWORD_PTR)host,0,CALLBACK_WINDOW)){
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
GLuint fontBase;
string pitch(int k){
 static const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
 return names[k%12]+to_string(k/12-1);
}
void label(float x,float y,string v){
 glColor4ub(248,252,255,255);glRasterPos2f(x,y);glListBase(fontBase);glCallLists(GLsizei(v.size()),GL_UNSIGNED_BYTE,v.data());
}
struct Tag{float x,y;string text;};
void render(){
 RECT r;GetClientRect(view,&r);if(!r.right||!r.bottom)return;
 auto& c=song->clip;auto& j=song->judge;
 const double t=c.cursor/c.fps;
 glViewport(0,0,r.right,r.bottom);
 glClearColor(.035f,.069f,.12f,1);glClear(GL_COLOR_BUFFER_BIT|GL_DEPTH_BUFFER_BIT);
 glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
 glEnableClientState(GL_VERTEX_ARRAY);glEnableClientState(GL_COLOR_ARRAY);
 glMatrixMode(GL_PROJECTION);glLoadIdentity();
 glOrtho(lane(28)-23,lane(100)+23,-250,332,-1000,1000);
 glMatrixMode(GL_MODELVIEW);glLoadIdentity();glScalef(1000,1000,1000);
 Cues cues;Keys hits;
 if(follow){
  cues.follow(j,c.cursor,c.fps,c.speed(),j.count());
  hits=j.target()&~j.missing();cues.partial=hits;
  if(j.wrong>=0)cues.wrong.set(j.wrong);
 }
 auto& pose=c.frames[c.index()];
 vector<Tag> tags;
 draw.waterfall(song->timeline,t,lane,[&](const Note& n,float x,float y,float,bool digit){
  string v=digit?to_string(n.finger):pitch(n.midi);
  tags.push_back({x-3.f*v.size(),y-4,v});
 },follow?&hits:nullptr,cues);
 triangles(draw);
 glLoadIdentity();
 bool live=camera.draw();
 for(auto& a:tags)label(a.x,a.y,a.text);
 glScalef(1000,1000,1000);
 draw.clear();
 for(int b=0;b<2;b++)for(int k=28;k<=100;k++)if(sharp(k)==bool(b)){
  Ink col=b?Ink{21,33,52,255}:Ink{218,231,244,255};
  if(live)col[3]=0;
  if(follow?cues.targets[k]:pose.keys[k])col=accent(int(pose.finger[k])?int(pose.finger[k]-1)/5:-1);
  if(held[k])col=mint;
  if(cues.wrong[k])col=rose;
  if(live&&!col[3])continue;
  if(live)col[3]=165;
  draw.box(lane(k),b?-43:-68,b?13:22.6f,b?84:134,col);
 }
 triangles(draw);glLoadIdentity();
 for(int k=36;k<=96;k+=12){glColor3ub(52,72,98);glRasterPos2f(lane(k)-6,-128);auto s=pitch(k);glCallLists(2,GL_UNSIGNED_BYTE,s.data());}
 glScalef(1000,1000,1000);
 if(follow){draw.landing(cues,lane);triangles(draw);}
 if(showHand){
  song->hands(hands);
  // Project the piano plane, with elevation visible and only the nearest skin blended.
  glLoadIdentity();glTranslatef(0,-68,0);glScalef(1000,1000,1000);
  glRotatef(72,1,0,0);
  glEnable(GL_DEPTH_TEST);glDepthFunc(GL_LESS);glColorMask(0,0,0,0);triangles(hands);
  glColorMask(1,1,1,1);glDepthFunc(GL_EQUAL);triangles(hands);glDisable(GL_DEPTH_TEST);
 }
 if(sheet){
  draw.staff(song->timeline,t);
  glLoadIdentity();glTranslatef(0,166,0);glScalef(900,900,900);triangles(draw);
 }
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
 SetWindowTextW(transport,run?L"暂停":follow?L"开始跟练":L"播放示范");
}
void seek(double where){
 auto& c=song->clip;auto& j=song->judge;
 where=std::clamp(where,0.,double(c.frames.size()-1));
 size_t n=0;while(n+1<j.count()&&j.onset(n+1)<=where)n++;
 if(j.onset(n)<where&&n+1<j.count()){
  j.seekPractice(c,n);
  if(j.stop()<where)n++;
 }
 j.seekPractice(c,n);c.cursor=follow?min(where,double(j.stop())):where;
 piano.silence();events.clear();
}
void update(double dt){
 auto& c=song->clip;auto& j=song->judge;
 c.fineSpeed=speed*.01f;
 if(follow&&!scrub){
  j.update(c,dt,midi!=nullptr,false,events);
  if(j.done()&&!c.paused)setRun(false);
 }else if(!scrub&&!c.paused){
  c.advance(dt);
  if(c.cursor>=c.frames.size()-1){c.cursor=c.frames.size()-1;setRun(false);}
  else piano.keys(c.frames[c.index()].keys);
 }
 events.clear();sound();
 if(!scrub)SendMessage(progress,TBM_SETPOS,TRUE,LPARAM(10000*c.cursor/(c.frames.size()-1)));
 wstring info=midi?L"钢琴已连接    ":L"未连接 MIDI    ";
 if(camera.state==1)info+=L"相机启动中    ";
 if(camera.state==2)info+=L"寻找琴键 · 露出两端    ";
 if(camera.state==3)info+=L"73 键已定位    ";
 if(camera.state==4)info+=L"相机不可用 · 关闭其他相机窗口后重试    ";
 if(!audio)info+=L"无音频输出    ";
 info+=to_wstring(int(c.cursor/c.fps))+L" / "+to_wstring(int(c.frames.size()/c.fps))+L" 秒     ";
 if(follow){
  info+=to_wstring(j.completed())+L" / "+to_wstring(j.count())+L" 组    "+wide(j.review.score())+L"    错键 "+to_wstring(j.review.wrong);
  if(j.waiting(c.cursor)){
   info+=j.retryChord()?L"    请松手重弹 ":L"    请弹 ";
   for(int k=28;k<=100;k++)if(j.missing()[k])info+=wide(pitch(k))+L" ";
  }
  if(j.done())info+=L"    已完成";
 }else info+=song->mesh?L"真人动作示范":L"模拟示范";
 static wstring prev;if(info!=prev){SetWindowTextW(status,info.c_str());InvalidateRect(status,nullptr,TRUE);prev=info;}
 render();
}
void syncButtons(){
 SetWindowTextW(partBtn,song->part==0?L"双手":song->part==1?L"左手":L"右手");
 SetWindowTextW(modeBtn,follow?L"切到示范":L"切到跟练");
 SetWindowTextW(tempo,(to_wstring(speed)+L"%").c_str());
 SendMessage(works,CB_SETCURSEL,selection,0);
}
void loadChoice(int ix){
 setRun(false);
 try{
  auto next=make_unique<Song>();next->load(menu.at(ix).id);
  song=move(next);selection=ix;events.clear();
 }catch(exception& e){MessageBoxW(host,wide(e.what()).c_str(),L"曲目加载失败",MB_OK);}
 syncButtons();
}
LRESULT CALLBACK proc(HWND win,UINT msg,WPARAM wp,LPARAM lp){
 switch(msg){
 case WM_GETMINMAXINFO:((MINMAXINFO*)lp)->ptMinTrackSize={1180,620};return 0;
 case WM_SIZE:if(view&&wp!=SIZE_MINIMIZED){
  int w=LOWORD(lp),h=HIWORD(lp);MoveWindow(view,0,56,w,h-130,TRUE);
  MoveWindow(progress,15,h-72,w-30,29,TRUE);MoveWindow(status,25,h-39,w-50,31,TRUE);
 }return 0;
 case MM_MIM_DATA:if(HMIDIIN(wp)==midi){
  int key=(lp>>8)&127,type=lp&240;
  if(type==144||type==128){
   bool down=type==144&&((lp>>16)&127);held[key]=down;
   events.push_back({key,down,GetTickCount64()*.001});
  }
 }return 0;
 case WM_HSCROLL:if(HWND(lp)==progress){
  scrub=LOWORD(wp)==TB_THUMBTRACK;
  if(scrub)piano.silence();
  else if(LOWORD(wp)!=TB_ENDTRACK)seek(SendMessage(progress,TBM_GETPOS,0,0)*.0001*(song->clip.frames.size()-1));
 }return 0;
 case WM_COMMAND:
  if(LOWORD(wp)==1&&HIWORD(wp)==CBN_SELCHANGE)loadChoice(int(SendMessage(works,CB_GETCURSEL,0,0)));
  if(HIWORD(wp)!=BN_CLICKED)return 0;
  switch(LOWORD(wp)){
   case 2:
    if(follow&&!midi){connect();if(!midi){MessageBoxW(win,L"请连接 Digital Piano 再点 MIDI 重连。",L"跟练",MB_OK);break;}}
    if((follow&&song->judge.done())||song->clip.cursor>=song->clip.frames.size()-1)seek(0);
    setRun(song->clip.paused);break;
   case 3:follow=!follow;setRun(false);seek(song->clip.cursor);break;
   case 4:{
    setRun(false);auto pos=song->clip.cursor;
    if(!song->selectPart((song->part+1)%3))song->selectPart((song->part+2)%3);
    seek(pos);break;
   }
   case 5:speed=max(20,speed-5);break;
   case 6:speed=min(100,speed+5);break;
   case 7:seek(0);break;
   case 8:sheet=!sheet;SetWindowTextW(HWND(lp),sheet?L"瀑布流":L"五线谱");break;
   case 9:showHand=!showHand;SetWindowTextW(HWND(lp),showHand?L"隐藏手":L"显示手");break;
   case 10:connect();break;
   case 15:if(camera.state&&camera.state!=4){camera.shutdown();SetWindowTextW(HWND(lp),L"正面对拍");}else{camera.start();SetWindowTextW(HWND(lp),L"关相机");}break;
   case 11:loadChoice((selection+1)%menu.size());break;
  }
  syncButtons();return 0;
 case WM_CTLCOLORSTATIC:SetTextColor(HDC(wp),RGB(137,238,222));SetBkMode(HDC(wp),TRANSPARENT);return (LRESULT)GetClassLongPtr(win,GCLP_HBRBACKGROUND);
 case WM_CLOSE:PostQuitMessage(0);return 0;
 }
 return DefWindowProcW(win,msg,wp,lp);
}
void initWindow(HINSTANCE inst){
 InitCommonControls();SetProcessDPIAware();
 WNDCLASSW wc{};wc.lpfnWndProc=proc;wc.lpszClassName=L"NativePiano";wc.hInstance=inst;
 wc.hCursor=LoadCursor(nullptr,IDC_ARROW);wc.hbrBackground=CreateSolidBrush(RGB(12,24,41));RegisterClassW(&wc);
 wc.style=CS_OWNDC;wc.lpfnWndProc=DefWindowProcW;wc.lpszClassName=L"PianoGL";RegisterClassW(&wc);
 host=CreateWindowW(L"NativePiano",L"piARno   /   Windows 钢琴练习室",WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,CW_USEDEFAULT,CW_USEDEFAULT,1360,850,nullptr,nullptr,inst,nullptr);
 HFONT ui=CreateFontW(-17,0,0,0,FW_MEDIUM,0,0,0,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Microsoft YaHei UI");
 int x=14;
 auto add=[&](int id,int width,const wchar_t* text,const wchar_t* cls=L"BUTTON",DWORD style=0){
  auto handle=CreateWindowW(cls,text,WS_CHILD|WS_VISIBLE|style,x,10,width,id==1?650:36,host,HMENU(INT_PTR(id)),inst,nullptr);
  x+=width+7;SendMessage(handle,WM_SETFONT,WPARAM(ui),TRUE);return handle;
 };
 works=add(1,230,L"",L"COMBOBOX",CBS_DROPDOWNLIST|WS_VSCROLL);
 for(auto& row:menu)SendMessageW(works,CB_ADDSTRING,0,LPARAM(row.title.c_str()));
 transport=add(2,94,L"播放示范");modeBtn=add(3,94,L"切到跟练");partBtn=add(4,62,L"双手");
 add(5,36,L"−");tempo=add(0,52,L"50%",L"STATIC",SS_CENTER|SS_CENTERIMAGE);add(6,36,L"+");
 add(7,62,L"从头");add(8,76,L"五线谱");add(9,76,L"隐藏手");add(10,92,L"MIDI 重连");add(11,68,L"下一首");add(15,92,L"正面对拍");
 progress=add(12,400,L"",TRACKBAR_CLASSW,TBS_NOTICKS);SendMessage(progress,TBM_SETRANGE,FALSE,MAKELONG(0,10000));
 status=add(13,500,L"",L"STATIC",SS_CENTERIMAGE);
 view=add(14,500,L"",L"PianoGL");
 dc=GetDC(view);PIXELFORMATDESCRIPTOR fmt{};fmt.nSize=sizeof fmt;fmt.nVersion=1;
 fmt.dwFlags=PFD_DRAW_TO_WINDOW|PFD_SUPPORT_OPENGL|PFD_DOUBLEBUFFER;fmt.iPixelType=PFD_TYPE_RGBA;fmt.cColorBits=32;fmt.cDepthBits=24;
 if(!SetPixelFormat(dc,ChoosePixelFormat(dc,&fmt),&fmt)||!(rc=wglCreateContext(dc))||!wglMakeCurrent(dc,rc))throw runtime_error("OpenGL");
 fontBase=glGenLists(128);SelectObject(dc,CreateFontW(-13,0,0,0,FW_BOLD,0,0,0,ANSI_CHARSET,0,0,0,0,L"Arial"));
 wglUseFontBitmapsW(dc,0,128,fontBase);
 RECT r;GetClientRect(host,&r);SendMessage(host,WM_SIZE,0,MAKELPARAM(r.right,r.bottom));syncButtons();
}
int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR cmd,int){
 wchar_t path[MAX_PATH];GetModuleFileNameW(nullptr,path,MAX_PATH);root=fs::path(path).parent_path();
 bool test=wcsstr(cmd,L"--test")!=nullptr;
 ofstream log(root/(test?"NativeTest.log":"Native.log"));
 try{
  catalog();song=make_unique<Song>();song->load(0);
  auto pcm=readSmall("grand.pcm");if(!piano.load(pcm.data(),pcm.size()))throw runtime_error("audio");
  initWindow(inst);
  if(wcsstr(cmd,L"--probe-camera")){
   camera.start();
   for(int iteration=0;iteration<150&&camera.state<3;iteration++)Sleep(100);
   log<<"state "<<camera.state.load()<<endl;
   render();log<<"size "<<camera.w<<" "<<camera.h<<" gl "<<glGetError()<<endl;
   camera.shutdown();return 0;
  }
  if(test){
   if(fs::exists(root/"sleeve.raw")){
    vector<unsigned char> gray(640*360);ifstream input(root/"sleeve.raw",ios::binary);
    if(!input.read((char*)gray.data(),gray.size())||!camera.detect(gray))throw runtime_error("detector");
    log<<"camera fixture OK"<<endl;
   }
   captureTest=true;song->clip.cursor=240;render();int total=0;
   for(auto& row:menu){
    log<<row.id<<" "<<flush; song=make_unique<Song>();song->load(row.id);
    if(!song->judge.count())throw runtime_error("groups");
    song->clip.cursor=song->judge.stop();follow=true;sheet=false;render();
    if(hands.indices.empty()||glGetError()!=GL_NO_ERROR)throw runtime_error("render");
    total+=song->mesh;log<<"ok\n";
   }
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
   if(menu.size()!=99||total!=70||j.completed()!=MoonParts::total(MoonParts::Both)||j.review.wrong||glGetError())throw runtime_error("practice");
   const auto completed=j.completed();
   for(int part:{1,2}){
    if(!song->selectPart(part)||j.count()!=MoonParts::total(MoonParts::Part(part)))throw runtime_error("split");
    c.cursor=240;sheet=false;render();
   }
   log<<"PASS "<<menu.size()<<" entries, "<<total<<" meshes, "<<completed<<" groups"<<endl;return 0;
  }
  ShowWindow(host,SW_SHOWMAXIMIZED);connect();
  WAVEFORMATEX wave{WAVE_FORMAT_PCM,1,48000,96000,2,16,0};
  waveOutOpen(&audio,WAVE_MAPPER,&wave,0,0,CALLBACK_NULL);
  log<<"MIDI="<<bool(midi)<<" audio="<<bool(audio)<<" GL="<<glGetString(GL_RENDERER)<<endl;
  auto last=chrono::steady_clock::now();bool run=true;
  while(run){
   MSG msg;while(PeekMessage(&msg,nullptr,0,0,PM_REMOVE)){
    if(msg.message==WM_QUIT){run=false;break;}
    if(msg.message==WM_KEYDOWN&&msg.wParam==VK_SPACE){SendMessage(host,WM_COMMAND,2,0);continue;}
    TranslateMessage(&msg);DispatchMessage(&msg);
   }
   auto now=chrono::steady_clock::now();double dt=chrono::duration<double>(now-last).count();
   if(dt>=.015){last=now;update(min(.1,dt));}else MsgWaitForMultipleObjects(0,nullptr,FALSE,5,QS_ALLINPUT);
  }
  if(midi){midiInStop(midi);midiInReset(midi);midiInClose(midi);}
  if(audio){waveOutReset(audio);for(auto& b:blocks)waveOutUnprepareHeader(audio,&b.header,sizeof b.header);waveOutClose(audio);}
  wglMakeCurrent(nullptr,nullptr);wglDeleteContext(rc);ReleaseDC(view,dc);DestroyWindow(host);
 }catch(exception& e){
  log<<"FAIL "<<e.what()<<endl;if(!test)MessageBoxW(nullptr,wide(e.what()).c_str(),L"piARno",MB_OK);return 1;
 }
 return 0;
}
