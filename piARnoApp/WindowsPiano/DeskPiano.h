#pragma once
#include "GlovePort.h"
#include "GloveSim.h"
#include "DeskPair.h"
#include "DeskRecognition.h"
#include "DeskIndexTap.h"
#include "DeskMic.h"
#include "FrontTrack.h"
#include "DeskShadow.h"
#include "FrontMotion.h"
#include "AirAim.h"
#include "StablePointer.h"
#include "DeskPaper.h"
#include "VisionProbe.h"
#include <deque>
#include <string_view>
namespace desk {
inline int64_t clockMs(){
 return chrono::duration_cast<chrono::milliseconds>(chrono::steady_clock::now().time_since_epoch()).count();
}
struct Live {
 atomic<bool> quit{false},fast{false},idle{false};
 atomic<bool> capture{false},retain{false};
 int64_t snapshotAt=0;int sw=0,sh=0;
 vector<BYTE> snapshot;
 atomic<int> cost{0};
 atomic<int> status{0},fps{0}; // booting, ready, inference error
 thread worker;
 mutex gate;
 deque<Observation> queue;
 HANDLE resultReady=CreateEventW(nullptr,FALSE,FALSE,nullptr);
 void start(Camera& source=camera,Live* primary=nullptr){
  quit=false;idle=false;cost=0;status=0;fps=0;
  if(resultReady)ResetEvent(resultReady);
  worker=thread([this,&source,primary]{
   auto& camera=source;
   ofstream info(root/"DeskHands"/(&source==&::camera?"tracker.log":"tracker2.log"));
   try{
    VisionProbe probe(primary!=nullptr);
    Tracker tracker;tracker.open(root/"DeskHands");
    Tracker local;HandScan scan;
    bool tried=false,available=false,lowered=false;
    info<<"model OK"<<endl;status=1;
    vector<BYTE> frame;int64_t last=0,epoch=0;int count=0;
    while(!quit){
     if(idle.load()){
      fps=0;epoch=0;count=0;scan={};cost=0;
      Sleep(12);continue;
     }
     bool priority=primary&&primary->fast.load();
     if(priority!=lowered){
      SetThreadPriority(GetCurrentThread(),priority?THREAD_PRIORITY_BELOW_NORMAL:THREAD_PRIORITY_NORMAL);
      lowered=priority;
     }
     // Yield only when the main worker cannot keep up with 30 Hz.
     int spacing=priority?std::clamp((primary->cost.load()-32)*2,0,100):0;
     bool focus=primary?priority:fast.load();
     if(focus&&!tried){
      tried=true;
      try{local.open(root/"DeskHands",1);available=true;info<<"single graph OK"<<endl;}
      catch(const exception& e){info<<"full fallback "<<e.what()<<endl;}
     }
     int w=0,h=0;int64_t stamp=0,arrival=0;
     if(camera.state==2){
      lock_guard<mutex> guard(camera.lock);
      if(camera.frameTime>last&&camera.frameTime-last>=spacing){
       frame=camera.pixels;stamp=camera.frameTime;arrival=camera.arrivalTime;w=camera.w;h=camera.h;
      }
     }
     if(!stamp){
      if(camera.frameReady)WaitForSingleObject(camera.frameReady,40);
      else Sleep(3);
      continue;
     }
     int samples=0,white=0;long long sum=0;
     if(count==0){
      for(int y=0;y<h;y+=6)for(int x=0;x<w;x+=6){
       auto px=frame.data()+4*(y*w+x);
       int lum=(px[0]+2*px[1]+px[2])/4;
       sum+=lum;samples++;white+=lum>=248;
      }
     }
     auto begin=clockMs();
     Observation data;
     // Average native 720p down unless full resolution was requested.
     int limit=w>640?(camera.nativeHD?1280:640):0;
     if(focus&&available&&scan.local(stamp)){
      try{data=local.infer(frame,w,h,stamp,limit?limit:scan.width(stamp));data.singleGraph=true;}
      catch(const exception& e){available=false;info<<"full fallback "<<e.what()<<endl;}
     }
     if(!data.singleGraph)data=tracker.infer(frame,w,h,stamp,limit?limit:704);
     scan.observe(data);
     int64_t t=clockMs();
     // Smooth the budget so an occasional full scan does not stall the other camera.
     int prior=cost.load();
     cost=prior?(3*prior+int(t-begin)+2)/4:int(t-begin);
     data.arrival=arrival;data.inferStart=begin;data.inferEnd=t;
     probe.offer(frame,w,h,data);
     {
      lock_guard<mutex> guard(gate);
      if(queue.size()==4)queue.pop_front();
      if((capture||retain)&&data.count==1){
       // Swap the completed input into the review buffer after metering.
       // The next acquisition reuses the previous allocation.
       snapshot.swap(frame);snapshotAt=stamp;sw=w;sh=h;
      }
      queue.push_back(data);
     }
     if(resultReady)SetEvent(resultReady);
     // Publish the observation before file I/O.
     if(!last)info<<"camera "<<w<<" x "<<h<<" device "<<camera.deviceIndex<<endl;
     last=stamp;
     if(count==0){
      auto v=camera.tuning.snapshot()[0];
      wofstream meter(root/"DeskHands"/(&source==&::camera?"primary.txt":"secondary.txt"));
      meter<<camera.deviceName<<" mean "<<sum/max(1,samples)
           <<" white_pct "<<100.*white/max(1,samples)<<" exposure "<<v.value<<" auto "<<v.automatic
           <<" range "<<v.lo<<" "<<v.hi<<" failed "<<v.failed<<" capture_fps "<<camera.captureFps.load()<<" fps "<<fps.load()<<endl;
     }
     if(!epoch)epoch=t;
     else ++count;
     if(t-epoch>=1000){
      fps=int((count*1000+(t-epoch)/2)/(t-epoch));
      if(epoch&&count&&info.tellp()<160)info<<"fps "<<fps.load()<<" processing ms "<<t-stamp<<endl;
      count=0;epoch=t;
     }
    }
   }catch(const exception& e){info<<"error "<<e.what()<<endl;status=2;}
  });
 }
 void end(){
  quit=true;if(worker.joinable())worker.join();
  queue.clear();snapshot.clear();snapshotAt=0;capture=false;retain=false;status=0;fps=0;
 }
 ~Live(){end();if(resultReady)CloseHandle(resultReady);}
};
// Keep a 5 x 5 ms queue fed even during a slow render or model invocation.
// GrandPiano already publishes play/release commands atomically.
struct Monitor {
 atomic<unsigned> empty{0};
 atomic<bool> stop{false},error{false};
 thread output;
 void start(){
  error=false;if(!audio){error=true;return;}
  waveOutReset(audio);stop=false;empty=0;
  output=thread([this]{
   Block buffers[5]{};
   bool started=false;
   while(!stop&&!error){
    if(started&&std::none_of(std::begin(buffers),std::end(buffers),
       [](const Block& b){return (b.header.dwFlags&WHDR_INQUEUE)!=0;}))++empty;
    for(auto& b:buffers){
     auto& h=b.header;
     if(h.dwFlags&WHDR_INQUEUE)continue;
     if(!h.lpData){
      h.lpData=(char*)b.pcm;h.dwBufferLength=240*sizeof(short);
      if(waveOutPrepareHeader(audio,&h,sizeof h)!=MMSYSERR_NOERROR){error=true;break;}
     }
     float pcm[240];piano.render(pcm,240);
     for(int i=0;i<240;i++)b.pcm[i]=short(std::clamp(pcm[i],-1.f,1.f)*32767);
     if(waveOutWrite(audio,&h,sizeof h)!=MMSYSERR_NOERROR){error=true;break;}
    }
    started=true;
    if(audioReady)WaitForSingleObject(audioReady,10);
    else Sleep(1);
   }
   waveOutReset(audio);
   for(auto& b:buffers)if(b.header.dwFlags&WHDR_PREPARED)waveOutUnprepareHeader(audio,&b.header,sizeof b.header);
  });
 }
 void end(){stop=true;if(output.joinable())output.join();}
 ~Monitor(){end();}
};
enum Command {Open=32,Back,Retry,Mirror,Turn,Calibrate,Sensitivity,Visual,Lower,Higher,Switch,Fusion,Fixed,Debug,Pause,Tune,ResetImage,ExposureAuto,BalanceAuto,ExposureLess,ExposureMore,BalanceLess,BalanceMore,ExposureBar,BalanceBar,Dual,FlipSide,Learn,TuneAux,PrevTask,NextTask,ArmTake,SaveTake,DiscardTake,PortNext,PortToggle,UpMark,TouchMark,ThresholdDown,ThresholdUp,SimFirst,SimReset=SimFirst+8,PlaneEdit,PlaneSave,PlaneUndo,PlaneReset,PlaneFlip,ViewToggle,Report,RecordTrace,FollowSingle,TapMode,TestRest,TestStart,TestStop,TestClose,Skip,PlaneFit,SurfaceFit,PaperOpen,PaperCancel,PaperUndoMain,PaperUndoSide,PaperReuse,PaperNext,PaperRetryZero,PaperRetryFix,CommandEnd};
constexpr int KeyId=300;
#include "DeskLab/DesktopTake.h"
#include "DeskGuide.h"
struct Mode {
 DeskGuide guide;
 IndexTap tap,hoverProbe;
 tapmodel::Shadow shadow;
 HoldClock timing;
 SideReturn sideReturn;
 bool lastPaired=false;
 int64_t pairedAt=-10000;
 bool front=false,pointerEnabled=true,pointerReverse=false;
 MotionPointer pointer,bonePointer,freePointer;
 StablePointer stablePointer;
 AirAim aim;
 AirAim::Pose sidePose;
 int aimMask=AirAim::All,aimNote=-1;
 void aimSettings(){
  int config;
  if(ifstream(root/"DeskHands"/"aim-mask.txt")>>config&&config>=0&&config<=15)aimMask=config;
 }
 PianoPointer originalPointer;
 FrontMotion motion,boneMotion;
 bool pointing()const{return front&&pointerEnabled&&cameraTap()&&!editing;}
 int frontFrames[2]{};
 void frontFrame(int view,const Observation& obs){
  if(!front||!cameraTap()||!trace.is_open()||!guide.running()||obs.count!=1)return;
  auto& h=obs.hands[0];
  auto u=h.p[8];
  if(u.x<=0||u.x>=1||u.y<=0||u.y>=1)return;
  trace<<"FRONT "<<obs.ms<<' '<<view<<' '<<obs.aspect;
  for(auto p:h.p)trace<<' '<<p.x<<' '<<p.y<<' '<<p.z;
  trace<<'\n';++frontFrames[view];
 }
 #include "DeskGuideUI.inl"
 DesktopTake take;
 glove::Port port;
 glove::Simulator sim;
 #include "FrontLabel.inl"
 #include "DeskPlaneUI.inl"
 #include "DeskPaperUI.inl"
 #include "GloveSimPanel.inl"
 // Camera and SPACE have separate input edges but share note locking,
 // release, and scoring. Only the selected source can generate attacks.
 static int64_t clockUs(){
  return chrono::duration_cast<chrono::microseconds>(chrono::steady_clock::now().time_since_epoch()).count();
 }
 unsigned pressId=0;
 int pressedKey=-1;
 int64_t pressUs=0;
 wstring spaceStatus;
 bool cameraTap()const{return sim.enabled&&sim.pattern==glove::Simulator::CameraTap;}
 bool directMode()const{return cameraTap()||(sim.enabled&&sim.pattern==glove::Simulator::Manual);}
 wstring tapHint()const{
  if(background||pausedInput)return L"已暂停";
  if(sim.held)return lastPaired?L"副摄佐证 · 抬指停音":L"已触发 · 抬起食指停音";
  if(tap.state==IndexTap::Rest)return L"食指自然落在键上，再抬起敲下";
  if(tap.stroke.armed)return L"已抬起 · 敲桌发声";
  if(tap.state==IndexTap::Learn)return L"在同一键上抬指，再落回桌面";
  return L"抬起食指再敲桌";
 }
 void triggerEvent(const char* edge,const char* why,int64_t us){
  if(trace.is_open())trace<<(cameraTap()?"VISION ":"SPACE ")<<us/1000<<' '<<pressedKey<<' '<<engine.now<<' '
    <<edge<<' '<<pressId<<' '<<why<<' '<<us<<'\n';
 }
 void triggerOutput(int key,const char* reason){
  auto& g=port.gate;
  if(key==g.down)return;
  const bool on=key>=0;
  int note=on?key:g.down;
  g.down=key;
  sent.reset();
  if(on){sent.set(key);++g.hits;}
  piano.keys(sent);
  auto us=clockUs();
  if(guide.running()){
   guide.output(pressId,on,note,us);
   if(!on&&sim.held)guide.trial.early=true;
  }
  if(trace.is_open()){
   trace<<(on?"ON ":"OFF ")<<us/1000<<' '<<note<<" 0 "<<engine.now<<' '
        <<pressId<<' '<<us<<' '<<reason<<'\n';
   trace.flush();
  }
  if(on)spaceStatus=wide(pitch(key))+L" 已起音  ·  "+to_wstring(us-pressUs)+L" μs";
  else if(sim.held)spaceStatus=L"已停音  ·  松开空格再按";
 }
 void manual(bool pressed){
  if(editing){
   if(pressed&&surface.step>=0&&!background&&!pausedInput){
    sampleSurface(false);
   }
   return;
  }
  if(!cameraTap())trigger(pressed,clockUs());
 }
 void trigger(bool pressed,int64_t us){
  if(guide.visible()&&(!guide.running()||pausedInput||background))return;
  if(pressed==sim.held)return;
  if(pressed){
   if(!directMode()&&!editing&&!pausedInput&&!background){
    // End any automatic voice without clearing the current fingertip.
    if(sent.any()){
     piano.silence();
     if(trace.is_open())for(int k=0;k<128;k++)if(sent[k])trace<<"OFF "<<us/1000<<' '<<k<<" 0 "<<engine.now<<'\n';
     sent.reset();
    }
    sim.select(port.gate,glove::Simulator::Manual);
   }
   ++pressId;pressUs=us;sim.held=true;
   pressedKey=cameraTap()?tap.stroke.down:visionKey(us/1000);
   const char* why=pressedKey>=0?"OK":rawIndexKey(us/1000)>=0?"PENDING":indexReason(us/1000);
   triggerEvent("DOWN",why,us);
   guide.down(pressId,pressedKey,us);
   if(pressedKey>=0)triggerOutput(pressedKey,cameraTap()?"CAMERA":"PRESS");
   else spaceStatus=editing||pausedInput||background?L"感应暂停":L"空格已收到  ·  未选中琴键";
  }else finishTrigger("UP",us);
  if(trace.is_open())trace.flush();
 }
 void finishTrigger(const char* edge,int64_t us){
  if(!sim.held)return;
  triggerEvent(edge,"END",us);
  sim.held=false;
  if(directMode())triggerOutput(-1,"RELEASE");
  pressedKey=-1;
  if(guide.running()){
   guide.release(string_view(edge)!="UP",us,trace);
   if(guide.complete&&!cameraTap())endGuide();
  }
 }
 void report(){
  if(trace.is_open())trace.flush();
  const auto& best=tracePath;
  if(best.empty()){MessageBoxW(host,L"请点「开始记录」后再试弹。",L"日志分析",MB_OK);return;}
  ifstream in(best);
  if(!in){MessageBoxW(host,L"无法读取本轮日志。",L"日志分析",MB_OK);return;}
  int paired=0,contacts=0,visual=0,downs=0,invalid=0,misses=0,extra=0,manualOff=0;
  unsigned current=0;
  int target=-1;
  int64_t startedUs=0;
  vector<int64_t> delays;
  string line;long long frames=0,raw=0,filtered=0,on=0,off=0;int ageSum=0,ageCount=0;
  while(getline(in,line)){
   istringstream s(line);string tag;s>>tag;
   if(tag=="KEY"){long long t,r,selected,candidate,held;if(s>>t>>r>>selected>>candidate>>held){frames++;if(r>=0)raw++;if(r>=0&&selected>=0&&r!=selected)filtered++;}}
   else if(tag=="CONTACT"){
    int64_t t,secondary;int key,match;
    if(s>>t>>key>>secondary>>match){++contacts;paired+=match;}
   }
   else if(tag=="SPACE"||tag=="VISION"){
    int64_t t,frame,us;int key;unsigned id;string edge,why;
    if(s>>t>>key>>frame>>edge>>id>>why>>us){
     if(edge=="DOWN"){
      if(tag=="VISION")++visual;
      ++downs;current=id;startedUs=us;target=key;
      if(key<0)++invalid;else ++misses;
     }else current=0;
    }
   }else if(tag=="ON"||tag=="OFF"){
    if(tag=="ON")++on;else ++off;
    int64_t t,frame,us;int key,m;unsigned id;
    if(s>>t>>key>>m>>frame>>id>>us){
     if(tag=="OFF")++manualOff;
     else if(current==id&&target>=0&&target==key&&us>=startedUs){
      delays.push_back(us-startedUs);--misses;target=-1;
     }else ++extra;
    }
   }
   else if(tag=="F"){long long t,age;if(s>>t>>age&&age>=0){ageSum+=int(age);ageCount++;}}
  }
  wstring text=L"日志："+best.filename().wstring()+L"\n选键帧 "+to_wstring(frames)+L"  · 有效原始 "+to_wstring(raw)+L"\n滤波改变 "+to_wstring(filtered)+L"\n软件指令 ON/OFF "+to_wstring(on)+L"/"+to_wstring(off);
  if(guide.visible())text+=L"\n包含跟踪和中断时的按键，评分以测试结果页为准。";
  if(contacts)text+=L"\n副摄佐证 "+to_wstring(paired)+L"  ·  主摄独立 "+to_wstring(contacts-paired);
  if(ageCount)text+=L"\n帧龄平均 "+to_wstring(ageSum/ageCount)+L" ms";
  if(downs){
   text+=L"\n视觉 "+to_wstring(visual)+L"  ·  空格 "+to_wstring(downs-visual)+L"  ·  无有效键 "+to_wstring(invalid)+L"  ·  匹配起音 "+to_wstring(delays.size())+L"  ·  停音 "+to_wstring(manualOff);
   text+=L"\n有效键漏响 "+to_wstring(misses)+L"  ·  额外起音 "+to_wstring(extra);
   if(visual&&visual!=downs)text+=L"\n混合输入请按来源分别分析延迟。";
   else if(!delays.empty()){
    sort(delays.begin(),delays.end());size_t n=delays.size();
    text+=wstring(visual?L"\n触发帧到软件 ON 中位数 / P95   ":L"\n空格到软件 ON 中位数 / P95   ")+to_wstring((delays[(n-1)/2]+delays[n/2])/2)+L" / "+to_wstring(delays[(95*n-1)/100])+L" μs";
   }
  }else text+=L"\n未记录触发，无法判断漏响和延迟。";
  MessageBoxW(host,text.c_str(),L"当前日志分析",MB_OK|MB_ICONINFORMATION);
 }
 // The generic two-hand tracker assigns a new lone hand by screen position.
 // For simulation only, accept either slot when exactly one hand is visible.
 bool followSingle=true;
 int lastSlot=-1;
 int indexSlot(const Engine& source)const{
  if(&source==&witness){
   if(cameraTap()&&followSingle&&source.visible==1)
    return source.palms[0].seen==source.now?0:1;
   return reverse?0:1;
  }
  if(sim.enabled&&followSingle&&source.visible==1&&source.palms[0].seen==source.now
     &&source.palms[1].seen!=source.now)return 0;
  return 1;
 }
 const char* indexReason(int64_t t,int* key=nullptr)const{
  if(key)*key=-1;
  if(editing)return "EDIT";
  if(annotate>=0)return "LABEL";
  if(front&&!pointing()&&!frontLocated)return "NO_DESK";
  if(front&&(engine.visible>1||(engine.visible==1&&!tracks[0].accepted)))return "UNSURE";
  if(background)return "BACKGROUND";
  if(pausedInput)return "PAUSED";
  if(camera.state!=2||live.status!=1)return "NOT_READY";
  if(t-engine.now>180)return "STALE";
  if(!engine.visible)return "NO_HAND";
  const auto& palm=engine.palms[indexSlot(engine)];
  if(palm.seen!=engine.now)return "NO_RIGHT";
  const auto& f=palm.tips[1];
  if(f.x<=0||f.x>=1||f.y<=0||f.y>=1)return "TIP_OUT";
  if(pointing()){
   if(outsideDesk&&!sim.held)return "OUTSIDE";
   if(pointer.stamp!=engine.now||pointer.key<0)return "UNSURE";
   if(key)*key=engine.base+pointer.key;
   return "OK";
  }
  auto location=DeskLocation::project(plane,surface,{engine.now,f.x,f.y,palm.indexPose},
   engine.base,cameraTap()&&pairedDevices()&&!sim.held);
  if(location.raw<0)return "OUTSIDE";
  if(key)*key=location.raw;
  return "OK";
 }
 const wchar_t* indexStatus(int64_t t)const{
  if(airborne(t))return L"双摄 · 指尖悬空";
  string_view why=indexReason(t);
  if(why=="UNSURE")return L"指尖位置不确定 · 请露出食指关节";
  if(why=="NO_DESK")return L"请露出桌面，或点调整琴区";
  if(why=="NOT_READY")return L"主摄或模型未就绪";
  if(why=="STALE")return L"主摄画面延迟";
  if(why=="NO_HAND")return L"未检测到手 · 请露出手掌和手指";
  if(why=="NO_RIGHT")return L"未匹配右手 · 可切换单手跟随";
  if(why=="TIP_OUT")return L"食指尖超出画面";
  if(why=="OUTSIDE")return L"已找到食指 · 请移入琴区";
  if(why!="OK")return L"感应暂停";
  return followSingle&&engine.visible==1?L"单手食指已跟踪":L"右食指已跟踪";
 }
 IndexSelection selection;
 int jumpPrev=-1; int64_t jumpPrevMs=-1; int64_t jumpUntil=-1;
 int rawIndexKey(int64_t t)const{
  int key;indexReason(t,&key);return key;
 }
 int visionKey(int64_t t)const{
  if(rawIndexKey(t)<0||(!pointing()&&airborne(t)))return -1;
  if(port.gate.down>=0)return port.gate.down;
  return selection.stamp==engine.now&&selection.stable>=0?engine.base+selection.stable:-1;
 }
 void glovePanel(float y){
  using namespace studio;
  auto& g=port.gate;auto now=clockMs();int key=visionKey(now);
  text(798,106,L"右手食指  /  R2",19,studio::white,0);
  text(1380,106,g.valid?L"数据正常":port.status,15,g.valid?green:0xffc364,1,360);
  button(PortNext,798,149,166,port.number?L"切换 · COM"+to_wstring(port.number):L"扫描串口");
  button(PortToggle,975,149,120,port.open()?L"断开":L"连接",false,!port.open());
  button(UpMark,1110,149,125,L"① 抬起",g.up>=0);
  button(TouchMark,1246,149,132,L"② 触桌",g.ready());
  wstring msg=!port.open()?L"选择 ESP32 的 COM 口后连接":!g.valid?L"等待有效数据 · 115200 / 8N1":
    g.calibration?wstring(g.calibration==1?L"保持食指抬起":L"保持食指轻触桌面")+L"  "+to_wstring(max<int64_t>(0,g.deadline-now)/100+1)+L" × 0.1 秒":
    !g.message.empty()?g.message:L"点击抬起，2 秒后自动取样";
  text(798,193,msg,16,green,0,400);
  text(1380,193,g.valid?L"原值 "+to_wstring(g.prev.raw):L"—",15,muted,1);
  float bar=231;
  box(798,bar,580,10,4,0x30445b);
  if(g.valid&&g.ready()&&g.level)box(798,bar,g.level*5.8f,10,4,green);
  for(int a:{g.threshold-20,g.threshold})box(798+5.8f*a,bar-5,2,20,1,0xffc364);
  text(798,267,L"行程 "+(g.valid&&g.ready()?to_wstring(g.level)+L"%":wstring(L"—"))+L"    触发 "+to_wstring(g.threshold)+L"%   松开 "+to_wstring(g.threshold-20)+L"%",15,studio::white,0);
  button(ThresholdDown,1250,270,58,L"−");button(ThresholdUp,1320,270,58,L"+");
  if(y>351)text(798,309,L"有效按下 "+to_wstring(g.hits)+L" 次      数据异常 "+to_wstring(g.errors)+L" 次",15,muted,0);
 }

 Camera second;
 Live live,side;
 Engine witness;
 PairGate pairGate;
 bool dual=false,reverse=false,started=false;
 int64_t retrySide=0,nextRate=0;
 void stopSide(){
  restorePending=true;surface={};savedSurface={};metric={};loggedMetric=-1;
  frontPair={};sideReturn.reset();side.end();second.shutdown();started=false;retrySide=0;
 }
 void observeSideTap(int64_t ms){
  int id=indexSlot(witness);
  const auto& p=witness.palms[id];
  auto tip=p.tips[1];
  // One unambiguous index in both views. Never infer identity from a
  // mirrored left/right label across different camera positions.
  if(witness.visible!=1||p.seen!=ms||tip.x<=0||tip.x>=1||tip.y<=0||tip.y>=1)
   sideReturn.reset();
  else{
   if(p.reacquired)sideReturn.reset();
   sideReturn.observe(p.indexPose,id,ms,tip.y);
   if(trace.is_open())trace<<"SIDEPOSE "<<ms<<' '<<id<<' '<<p.indexPose.y<<' '
     <<p.indexPose.z<<' '<<sideReturn.evidence<<'\n';
  }
 }
 void pollSide(){
  if(!dual)return;
  if(started&&second.state==4){
   stopSide();retrySide=clockMs()+4000;
   ofstream(root/"DeskHands"/"secondary.txt")<<"waiting for external camera"<<endl;
   witness.reset();pairGate.reset();
   if(take.busy())take.cancel(L"副摄断开，请重录");
  }
  if(!started&&camera.state==2&&clockMs()>=retrySide){
   started=true;
   // One synchronized module already delivers the second view.
   if(!camera.stereo)second.start(true,-1,camera.deviceId,L"",front,true);
  }
  if(second.state==2&&!side.worker.joinable())side.start(second,&live);
  deque<Observation> frames;
  {lock_guard<mutex> guard(side.gate);frames.swap(side.queue);}
  auto t=clockMs();
  for(auto& obs:frames)if(obs.ms>accept&&t-obs.ms<180){
   if(front&&trace.is_open())trace<<"INFER "<<obs.ms<<" 1 "<<obs.inferenceWidth<<' '<<obs.singleGraph<<' '<<obs.inferEnd-obs.inferStart<<' '<<obs.arrival<<'\n';
   frontFrame(1,obs);take.observe(1,obs);
   witness.update(obs,mirror,turn);trackCursor(witness,true);
   if(front)sidePose=obs.count==1&&tracks[1].accepted&&!tracks[1].outlier?
    AirAim::Pose::read(obs.ms,obs.hands[0],tracks[1].quality):AirAim::Pose{};
   if(front)frontPair.push(tracks[1]);traceIndex(witness,true);
   surfaceFrame(witness,true);
   if(cameraTap()&&(!front||tracks[1].accepted))observeSideTap(obs.ms);
   else if(front)sideReturn.reset();
   if(witness.ready&&engine.ready)pairGate.observe(witness,reverse);
   if(trace.is_open()){
    int valid=0;
    for(auto& palm:witness.palms)for(auto& f:palm.tips)valid+=f.measured==obs.ms;
    trace<<"S "<<obs.ms<<' '<<t-obs.ms<<' '<<witness.visible<<' '<<witness.ready<<' '<<reverse<<' '<<valid<<' '<<int(witness.reason)<<' '<<witness.samples<<'\n';
   }
  }
  witness.expire(t);
 }
 Monitor monitor;
 Engine engine;
 Microphone mic;
 bool tuneAux=false;
 Camera& adjusted(){return tuneAux&&dual?second:camera;}
 bool debug=true,tuningOpen=false;
 bool tuningSlider(int id)const{return id==ExposureBar||id==BalanceBar;}
 void dragTuning(int id,LPARAM lp){
  for(auto& b:studio::buttons)if(b.id==id)
   adjusted().tuning.change(id==BalanceBar,CameraTuning::Slide,std::clamp((GET_X_LPARAM(lp)/studio::unit-b.x)/b.w,0.f,1.f));
 }
 void syncMic(){
  bool want=active&&engine.requireSound&&!background&&!pausedInput&&camera.state==2&&live.status==1;
  if(!want){if(mic.device||mic.failed)mic.close();return;}
  auto t=clockMs();
  if(!mic.device&&!mic.failed)mic.open(t);
  mic.poll(t);
 }
 bool active=false,mirror=true,turn=false,restoreFront=false,pausedInput=false,background=false;
 int mouse=-1,index=-1;
 int64_t accept=0;
 Chord sent;
 // Opt-in, ten-minute local diagnostic. No images or audio.
 fs::path tracePath;
 ofstream trace;
 int64_t traceEnd=0,flushAt=0;
 bool suspended=false;
 void startTrace(){
  if(trace.is_open())return;
  auto stamp=clockMs();
  auto folder=root/"DeskHands";
  error_code err;fs::create_directories(folder,err);
  do{
   tracePath=folder/("taps-"+to_string(stamp++)+"-"+to_string(GetCurrentProcessId())+".log");
  }while(fs::exists(tracePath,err));
  loggedMetric=-1;lastSurfaceState=-1;trace.clear();trace.open(tracePath,ios::app);
  if(!trace)return;
  shadow.load(folder/"tapnet-v1.txt");
  trace<<"# TAPNET "<<(shadow.ready?shadow.tag:"DISABLED")<<' '<<shadow.cut<<" SHADOW_ONLY\n"
       <<"# NET frame_ms slot selected five_reach[5] score edge proxy_score proxy_edge window\n";
  pressId=0;spaceStatus.clear();
  trace<<"# SPACE ms key frame_ms edge id reason us\n# Manual ON/OFF append id us reason\n";
  trace<<"# VISION frame_ms key frame_ms edge id reason frame_us\n# LIFT frame_ms y z phase level armed held threshold\n";
  trace<<"# PIPE frame_ms pickup_ms inference_ms dispatch_ms\n# CYCLE frame_ms dynamic rest_y raised velocity side_fresh\n";
  trace<<"# SIDEPOSE frame_ms slot y z return_ms\n# CONTACT frame_ms key secondary_ms paired return_speed\n";
  traceEnd=clockMs()+600000;
  trace<<"# INDEX frame_ms hands slot single_follow state\n";
  trace<<"# METRICCAL ms valid live fov depth baseline camera[2](x y height depth skew)\n# METRIC pair_ms height residual x y\n"
       <<"# DESKKEY frame_ms enabled applied_midi desk_midi white_key_x depth relative_height source screen_midi age_ms base\n"
       <<"# INFER sample_ms view width single_graph inference_ms arrival_ms\n# STREAM ms view input_w input_h format rate output_w output_h\n";
  logMetric(clockMs());
  if(paper.live)paperLog();
  if(pointing())trace<<"# POINTER frame_ms white_key_x depth key held\n";
  trace<<"# KEY frame_ms raw selected candidate held\n";
  trace<<"# F frame_ms age_ms visible ready sensitivity fusion exposure wb autoExp autoWB audioError fixed queueEmptyTotal\n"
       <<"# T frame_ms finger(0..4L,5..9R) height_pct key armed pending down rejected_ms\n"
       <<"# ON/OFF dispatch_ms key mouse frame_ms"<<endl;
 }
 void traceIndex(Engine& e,bool aux){
  if(!sim.enabled||!trace.is_open())return;
  auto& palm=e.palms[indexSlot(e)];
  auto& f=palm.tips[1];
  bool seen=e.visible&&palm.seen==e.now&&f.x>0&&f.x<1&&f.y>0&&f.y<1;
  trace<<(aux?"R2S ":"R2P ")<<e.now<<' '<<e.ready<<' '<<seen<<' '<<(seen?f.x:-1)<<' '<<(seen?f.y:-1)<<' '<<(seen&&!aux?visionKey(clockMs()):-1)<<' '<<reverse<<'\n';
 }
 void traceFrame(int64_t t){
  if(!trace.is_open())return;
  auto v=camera.tuning.snapshot();
  trace<<"F "<<engine.now<<' '<<t-engine.now<<' '<<engine.visible<<' '<<engine.ready
       <<' '<<engine.sensitivity<<' '<<engine.requireSound<<' '<<v[0].value<<' '<<v[1].value
       <<' '<<v[0].automatic<<' '<<v[1].automatic<<' '<<monitor.error<<' '<<engine.fixed<<' '<<monitor.empty.load()<<'\n';
  if(engine.ready)for(int i=0;i<10;i++){
   auto& f=engine.palms[i/5].tips[i%5];
   if(f.measured==engine.now)
    trace<<"T "<<engine.now<<' '<<i<<' '<<int(f.height*100)<<' '<<f.key<<' '<<f.armed
         <<' '<<f.pending<<' '<<f.down<<' '<<f.ignored<<'\n';
  }
  if(engine.ready){
   trace<<"M "<<engine.now<<' '<<engine.lesson.target();
   for(int i=0;i<10;i++)trace<<' '<<(engine.palms[i/5].seen==engine.now?int(engine.motion[i]*1000):-9999);
   trace<<'\n';
  }
  if(t>=flushAt){trace.flush();flushAt=t+500;}
 }
 bool waitingForFrame(int64_t t)const{
  return cameraTap()&&sim.held&&!editing&&!background&&!pausedInput&&camera.state==2&&live.status==1
   &&t>=engine.now&&t-engine.now<=timing.limit()&&rawIndexKey(engine.now)>=0;
 }
 void play(){
  if(take.enabled||engine.lesson.active())return;
  if(directMode()){
   auto now=clockMs();
   if(port.gate.down>=0&&rawIndexKey(now)<0&&!waitingForFrame(now)){
    if(cameraTap()&&trace.is_open()&&now-engine.now>timing.limit())
     trace<<"TIMEOUT "<<now<<' '<<engine.now<<' '<<timing.limit()<<'\n';
    if(cameraTap()){finishTrigger("CANCEL",clockUs());tap.interrupt();sideReturn.reset();}
    else triggerOutput(-1,"TRACK_LOST");
   }
   return;
  }
  if(dual&&!pausedInput&&!background){
   if(engine.ready)pairGate.update(engine,clockMs(),trace.is_open()?&trace:nullptr);
   else pairGate.output.reset();
  }
  auto next=pausedInput||background?Chord{}:(dual?pairGate.output:engine.chord);
  if(port.enabled){
   next.reset();
   port.gate.check(clockMs(),visionKey(clockMs()));
   if(port.gate.down>=0)next.set(port.gate.down);
  }else if(mouse>=0)next.set(mouse);
  if(next==sent)return;
  if(mic.device&&(next&~sent).any())mic.signal.blockUntil=clockMs()+85;
  auto changed=sent^next;
  sent=next;piano.keys(next);
  if(trace.is_open())for(int k=0;k<128;k++)if(changed[k])
   trace<<(next[k]?"ON ":"OFF ")<<clockMs()<<' '<<k<<' '<<(mouse==k)<<' '<<engine.now<<'\n';
 }
 void clear(){
  if(guide.running())guide.suspend();
  finishTrigger("CANCEL",clockUs());
  palmOrder={};aim.reset();stablePointer={};sidePose={};freePointer={};aimNote=-1;aimSettings();
   motion={};boneMotion={};pointer={};originalPointer={};bonePointer={};frontPair={};tracks[0]={};tracks[1]={};stereo={};stereoUsedFrames=0;stereoFallbackFrames=0;cursors[0]={};cursors[1]={};
  resetPair(false);metricSlot[1]=-1;paper.dwell={};
  shadow.reset();surface.flush();timing={};handFrame={};selection.reset();jumpPrev=-1;jumpPrevMs=-1;jumpUntil=-1;lastSlot=-1;tap.reset();hoverProbe.reset();sideReturn.reset();lastPaired=false;pairedAt=-10000;
  if(sim.enabled)sim.reset();
  if(port.enabled)port.flush();
  if(trace.is_open()){
   for(int k=0;k<128;k++)if(sent[k])trace<<"OFF "<<clockMs()<<' '<<k<<" 0 "<<engine.now<<'\n';
   trace<<"RESET "<<clockMs()<<endl;
  }
  engine.lesson.restartStroke();
  mouse=-1;sent.reset();engine.cancel();witness.cancel();pairGate.reset();piano.silence();
  accept=clockMs();
  mic.signal.tap=-10000;
 }
 void calibrate(){clear();engine.reset();witness.reset();witness.auxiliary=true;witness.fixed=true;witness.sensitivity=2;pausedInput=false;}
 void startCamera(){
  if(!trace.is_open())shadow.load(root/"DeskHands"/"tapnet-v1.txt");
  calibrate();live.end();camera.shutdown();stopSide();metricSettings();
  camera.twin=front&&sbs?&second:nullptr;camera.nativeHD=second.nativeHD=front&&nativeHD;
  camera.start(true,index,L"",sim.enabled?L"obsbot":L"",front);live.start();
 }
 void enter(){
  if(active)return;
  setRun(false);studio::settings=false;studio::buttons.clear();
  restoreFront=camera.state!=0&&camera.state!=4;
  if(midi)midiInStop(midi);
  if(front)refreshPosition(true);
  active=true;background=false;startCamera();monitor.start();
  SetWindowTextW(host,L"piARno    /    十指桌面琴   ·   相机输入");
 }
 void leave(bool restore=true){
  if(!active)return;
  if(guide.running())endGuide();
  cancelLabel();reviews.clear();
  guide={};
  editing=false;corner=-1;profile.clear();port.close();port.enabled=false;sim.enabled=false;
  take.cancel(L"");take.enabled=false;
  clear();mic.close();live.end();camera.shutdown();stopSide();paper={};camera.twin=nullptr;camera.nativeHD=false;monitor.end();active=false;
  engine.fixed=engine.requireSound=false;
  studio::buttons.clear();studio::hovered=0;
  if(restore){
   // Resume the lesson paused, with no stale hardware input from free play.
   connect();
   if(restoreFront)camera.start();
   SetWindowTextW(host,midi?L"piARno  /  Windows 钢琴练习室  ·  MIDI 已连接":L"piARno  /  Windows 钢琴练习室  ·  MIDI 未连接");
  }
 }
 void command(int id){
  if(paper.active()){paperCommand(id);return;}
  if(id==PaperOpen&&front&&sim.enabled&&!guide.visible()){beginPaper();return;}
  if(paper.enabled&&id==ViewToggle){beginPaper();return;}
  if(sim.enabled&&id==TestStart&&!editing){
   if(front&&!pointing()&&cameraTap()&&(!frontLocated||!pairedDevices())){
    command(PlaneEdit);if(editing&&pairedDevices())command(SurfaceFit);return;
   }
   startGuide();return;
  }
  if(guide.visible()){
   if(id==TestRest&&guide.running()&&cameraTap()){clear();return;}
   if(id==TestStop&&guide.running()){endGuide();return;}
   if(id==TestClose&&!guide.running()){guide={};clear();if(front)startTrace();return;}
   if(id!=Back&&!(id==Report&&!guide.running())&&!(id==Pause&&guide.running()))return;
  }
  if(id==TapMode&&sim.enabled&&!editing){
   clear();sim.select(port.gate,glove::Simulator::CameraTap);return;
  }
  if(id==FollowSingle&&sim.enabled){clear();followSingle=!followSingle;return;}
  if(id==RecordTrace){
   if(!sim.held&&!trace.is_open())startTrace();
   if(!trace)MessageBoxW(host,L"无法写入日志，请检查 DeskHands 目录。",L"日志",MB_OK);
   return;
  }
  if(id==Report){if(sim.held)finishTrigger("CANCEL",clockUs());report();return;}
  if(port.enabled){
   auto& g=port.gate;
   if(id==PlaneFlip&&pointing()){clear();pointerReverse=!pointerReverse;return;}
   if(id==ViewToggle){if(front&&cameraTap()){clear();pointerEnabled=!pointerEnabled;}
    else if(front)overlayFront=!overlayFront;else playerView=!playerView;return;}
   if(id==PlaneEdit&&camera.state==2){
    clear();loadPlane();savedPlane=plane;savedSurface=surface;fitStatus=0;editing=true;tuningOpen=false;corner=-1;pwImage=0;return;
   }
   if(editing){
    if(id==SurfaceFit&&sim.enabled){
     surface.robust=front;surface.begin(front?plane.playerAbove:playerView);fitStatus=0;corner=-1;sampleAfter=clockMs()+600;
     if(trace.is_open())trace<<"CALIB "<<clockMs()<<" START"<<endl;
     return;
    }
    if(id==PlaneFit){
     vector<BYTE> pixels;int w=0,h=0;
     {lock_guard<mutex> guard(camera.lock);
      if(camera.state==2&&camera.frameTime>0&&clockMs()-camera.frameTime<350){
       pixels=camera.pixels;w=camera.w;h=camera.h;
      }
     }
     fitStatus=(front?frontDesk:fitDesk)(plane,pixels,w,h,mirror!=turn,turn)?1:-1;
     if(fitStatus>0)surface={};
     return;
    }
    fitStatus=0;
    if(id==PlaneFlip){plane.playerAbove=!plane.playerAbove;return;}
    if(id==PlaneReset){surface={};plane=front?frontSeed():Plane{};return;}
    if(id==PlaneSave){
     if(surface.step>=0)return;
     if(surface.ready&&!pairedDevices()){fitStatus=-2;return;}
     auto filePath=root/profile;
     auto tmp=filePath;tmp+=L".tmp";
     ofstream file(tmp);
     file.precision(15);
     for(auto a:plane.p)file<<a.x<<' '<<a.y<<'\n';
     file<<plane.playerAbove<<'\n';
     if(surface.ready){
      file<<cameraPair()<<'\n';
      for(auto a:surface.b.p)file<<a.x<<' '<<a.y<<'\n';
     }
     file.close();
     if(!file||!MoveFileExW(tmp.c_str(),filePath.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)){MessageBoxW(host,L"无法保存琴区，请检查目录权限。",L"琴区",MB_OK);return;}
     restorePending=false;if(front)frontLocated=true;
     if(trace.is_open())trace<<"CALIB "<<clockMs()<<" SAVED "<<surface.ready<<endl;
    }else{plane=savedPlane;surface=savedSurface;}
    editing=false;corner=-1;clear();return;
   }
   if(sim.enabled&&id>=SimFirst&&id<=SimReset){
    clear();sim.select(g,id==SimReset?sim.pattern:id-SimFirst);return;
   }
   switch(id){
    case PortNext:clear();port.next();return;
    case PortToggle:clear();port.connect();return;
    case UpMark:case TouchMark:
     if(g.valid&&(id==UpMark||g.up>=0))g.mark(id==UpMark?1:2,clockMs());
     else if(g.valid)g.message=L"请先标定抬起";
     play();return;
    case ThresholdDown:case ThresholdUp:
     clear();g.threshold=std::clamp(g.threshold+(id==ThresholdDown?-5:5),35,100);return;
    case Dual:case Debug:case Fixed:case Fusion:case Learn:case Visual:return;
   }
  }
  if(take.enabled){
   if(id==DiscardTake){take.cancel(L"已取消");return;}
   if(id==SaveTake){take.save();return;}
   if(take.state!=DesktopTake::Idle&&id!=Back)return;
   if(id==PrevTask||id==NextTask){
    take.task=(take.task+(id==NextTask?1:13))%14;take.msg.clear();return;
   }
   if(id==ArmTake){
    if(camera.state!=2||(dual&&second.state!=2)){take.msg=L"等待相机就绪，也可关闭双摄后单摄采集";return;}
    pausedInput=false;tuningOpen=false;take.arm(dual,camera.deviceIndex,second.deviceIndex,mirror,turn,reverse);return;
   }
   if(id==Learn||id==Fusion||id==Fixed)return;
  }
  switch(id){
   case Learn:
    if(engine.lesson.active()){engine.lesson.step=-1;clear();}
    else{calibrate();engine.lesson.step=0;tuningOpen=false;}
    break;
   case Skip:
    if(engine.lesson.active()){engine.lesson.advance();clear();}
    break;
   case Back:leave();break;
   case Dual:
    dual=!dual;tuneAux=false;tuningOpen=false;calibrate();if(!dual)stopSide();break;
   case FlipSide:reverse=!reverse;calibrate();break;
   case Switch:
    if(camera.state>=2&&camera.deviceCount>0)index=(camera.deviceIndex+1)%camera.deviceCount;
    startCamera();break;
   case Retry:startCamera();break;
   case Turn:turn=!turn;calibrate();break;
   case Mirror:mirror=!mirror;calibrate();break;
   case Calibrate:calibrate();break;
   case Sensitivity:clear();engine.sensitivity=(engine.sensitivity+1)%3;break;
   case Visual:case Fixed:case Fusion:
    clear();mic.close();engine.fixed=id==Fixed;engine.requireSound=id==Fusion;
    if(engine.requireSound)debug=true;
    break;
   case TuneAux:case Tune:{
    bool aux=id==TuneAux;
    tuningOpen=!tuningOpen||tuneAux!=aux;tuneAux=aux;break;
   }
   case ResetImage:for(int i:{0,1})adjusted().tuning.change(i,CameraTuning::Restore);break;
   case ExposureAuto:case BalanceAuto:adjusted().tuning.change(id==BalanceAuto,CameraTuning::Toggle);break;
   case ExposureLess:case BalanceLess:adjusted().tuning.change(id==BalanceLess,CameraTuning::Less);break;
   case ExposureMore:case BalanceMore:adjusted().tuning.change(id==BalanceMore,CameraTuning::More);break;
   case Debug:debug=tuningOpen||!debug;tuningOpen=false;break;
   case Higher:case Lower:clear();engine.base=std::clamp(engine.base+(id==Lower?-12:12),36,72);break;
   case Pause:clear();pausedInput=!pausedInput;break;
  }
 }
 void updateTap(int slot,int raw,int selected,string_view reason){
  bool probe=guide.stage==DeskGuide::Sweep;
  if(!cameraTap()||(guide.visible()&&(!guide.running()||guide.stage==DeskGuide::Seek)))return;
  auto& detector=probe?hoverProbe:tap;
  const auto& palm=engine.palms[slot];
  const auto ms=engine.now;
  // The fingertip can leave the projected plane while raised. Keep tracking
  // the lift but never fire without a current in-plane contact.
  if((reason!="OK"&&reason!="OUTSIDE")||palm.reacquired||
     (detector.last>=0&&ms-detector.last>180)||clockMs()-ms>180){
   if(!probe)finishTrigger("CANCEL",clockUs());
   if(reason=="TIP_OUT"&&engine.visible==1&&!palm.reacquired&&clockMs()-ms<=180)detector.missTip(ms);
   else detector.interrupt();
   shadow.reset();sideReturn.reset();return;
  }
  if(ms<=detector.last)return;
  bool matched=dual&&second.state==2&&side.status==1&&engine.visible==1&&
   witness.visible==1&&sideReturn.fresh(ms);
  const auto& tip=palm.tips[1];
  bool fused=!metricOn()&&surface.ready&&pairedDevices()&&engine.visible==1;
  IndexObservation f{ms,tip.x,tip.y,palm.indexPose};
  auto decision=recognize(detector,f,raw,selected,front||selection.pending<0?-1:engine.base+selection.pending,
                          surface,fused,matched,airborne(clockMs()));
  if(pointing()&&decision.onset){
   if(selected<0){detector.interrupt();return;}
   if(!probe&&aimNote>=0&&aimNote!=selected){
    if(trace.is_open())trace<<"AIM_LOCK "<<ms<<' '<<selected<<' '<<aimNote<<'\n';
    selected=aimNote;
    pointer.key=selected-engine.base;
    pointer.pending=-1;
    for(auto it=aim.samples.rbegin();it!=aim.samples.rend();++it)
     if(it->key==selected){pointer.pos={it->x,it->y};break;}
   }
   detector.stroke.down=decision.note=selected;
   if(detector.motion.held)detector.motion.locked=selected;
  }
  if(shadow.ready){
   shadow.step(ms,slot,palm.reach);
   if(trace.is_open()){
    trace<<"NET "<<ms<<' '<<slot<<' '<<selected;
    auto precision=trace.precision(9);
    for(float reach:palm.reach)trace<<' '<<reach;
    trace<<' '<<shadow.full.score<<' '<<shadow.full.edge<<' '<<shadow.proxy.score
         <<' '<<shadow.proxy.edge<<' '<<shadow.full.count<<'\n';
    trace.precision(precision);
   }
  }
  if(probe){
   ++guide.probed;
   if(decision.onset){++guide.wouldSound;sideReturn.evidence=-1;}
   if(trace.is_open())trace<<"PROBE "<<ms<<' '<<f.pose.y<<' '<<f.pose.z<<' '
      <<decision.note<<' '<<decision.onset<<' '<<decision.blocked<<'\n';
   if(raw<0&&detector.down())detector.interrupt();
   return;
  }
  if(trace.is_open()&&decision.wait)trace<<"REVIEW_WAIT "<<ms<<' '<<decision.wait<<'\n';
  if(trace.is_open()&&tap.intent!=IndexTap::Normal)
   trace<<"INTENT "<<ms<<' '<<int(tap.intent)<<' '<<raw<<' '<<tap.stroke.down<<'\n';
  if(trace.is_open())trace<<"CYCLE "<<ms<<' '<<tap.dynamic<<' '<<tap.motion.rest.y<<' '
    <<tap.motion.raised<<' '<<tap.motion.velocity<<' '<<matched<<'\n';
  if(trace.is_open()&&tap.rejected)trace<<"BLOCK "<<ms<<" DEPTH_UNCONFIRMED\n";
  if(trace.is_open())trace<<"LIFT "<<ms<<' '<<palm.indexPose.y<<' '<<palm.indexPose.z<<' '
    <<int(tap.state)<<' '<<tap.level<<' '<<tap.stroke.armed<<' '<<tap.down()<<' '<<tap.threshold<<'\n';
  if(decision.blocked){
   if(trace.is_open())trace<<"BLOCK "<<ms<<" ABOVE_PLANE\n";
   return;
  }
  if(decision.onset){
   if(trace.is_open()&&tap.motion.forecast)trace<<"FORECAST "<<ms<<' '<<tap.stroke.down<<'\n';
   if(surface.ready)surface.landed(ms);
   lastPaired=tap.paired;pairedAt=tap.paired?clockMs():-10000;
   if(trace.is_open())trace<<"CONTACT "<<ms<<' '<<tap.stroke.down<<' '
     <<(tap.intent==IndexTap::Confirmed?surface.checked:tap.paired?sideReturn.evidence:-1)<<' '<<tap.paired<<' '<<tap.speed<<'\n';
   sideReturn.evidence=-1;
  }
  if(tap.down()!=sim.held)trigger(tap.down(),ms*1000);
 }
 void updateIndex(int64_t t){
  if(paper.active())return;
  surfaceFrame(engine,false);
  if(editing&&surface.step>=0&&t>=sampleAfter&&pairedDevices()){
   int m=tipState(engine,t),s=tipState(witness,t);
   bool moved=surface.adapt(plane,t,m==4,s==4);
   if(trace.is_open()){
    auto g=surface.goal(plane);
    trace<<"CALVIEW "<<t<<' '<<surface.step+1<<' '<<m<<' '<<s<<' '<<g.x<<' '<<g.y<<' '<<moved<<'\n';
   }
   if(m==4&&s==4&&surface.dwell(plane,t))sampleSurface(true);
  }
  if(surface.ready&&cameraTap()&&!editing){
   surface.check(t);
   auto pair=frontPair.nearest(engine.now);
   if(front&&pairedDevices()&&pair&&tracks[0].stamp==engine.now&&stereo.solve(tracks[0],*pair,surface.a,surface.b)){
    if(trace.is_open())trace<<"PAIR_MS "<<engine.now<<' '<<pair->stamp<<'\n';
    if(trace.is_open())trace<<"STEREO "<<stereo.at<<' '<<stereo.x<<' '<<stereo.y<<' '<<stereo.z<<' '<<stereo.error<<'\n';
   }else stereo.at=-1;
   if(trace.is_open())trace<<"HEIGHT "<<engine.now<<' '<<surface.checked<<' '<<surface.interpolated
     <<' '<<surface.height(t)<<' '<<surface.nearLanding(t)<<'\n';
   if(trace.is_open())trace<<"SURFACE "<<engine.now<<' '<<surface.checked<<' '<<surface.residual<<' '<<airborne(t)<<' '<<surface.weight
    <<' '<<surface.zones[0].samples<<' '<<surface.zones[1].samples<<' '<<surface.zones[2].samples<<'\n';
  }
  if(trace.is_open()&&cameraTap()&&lastSurfaceState!=surfaceState(t)){
   lastSurfaceState=surfaceState(t);
   trace<<"CALSTATE "<<t<<' '<<lastSurfaceState<<'\n';
  }
  int slot=indexSlot(engine);
  bool changed=engine.visible&&lastSlot>=0&&slot!=lastSlot;
  if(changed){
   // Never transfer an active press or the previous filter to another slot.
   selection.reset();
   if(cameraTap()){finishTrigger("CANCEL",clockUs());tap.reset();hoverProbe.reset();sideReturn.reset();}
   else if(directMode())triggerOutput(-1,"HAND_CHANGED");
   else port.gate.silence();
  }
  if(pointing()){
   if(changed||engine.visible!=1){aim.reset();stablePointer={};freePointer={};pointer={};originalPointer={};bonePointer={};deskPointer={};}
    if(engine.visible==1&&tracks[0].accepted&&cursors[0].stamp==engine.now){
    auto ms=engine.now;
    originalPointer.update(ms,cursors[0].pos,pointerReverse,sim.held);
    Plane::XY pointerInput=motion.euro.pos,deskXY;
    bool inside=deskInput(ms,deskXY),byDesk=metricOn();
    outsideDesk=byDesk&&!inside;
    appliedAt=ms;
    applied=motion.blocked?Blocked:sim.held?Held:!byDesk?Screen:!inside?Outside:metric.fresh(ms)?Stereo:Single;
    if(byDesk)pointerInput=deskXY;
    if(!motion.blocked){
     screenPointer.follow(ms,motion.euro.pos,pointerReverse,sim.held);
     if(!outsideDesk||sim.held)pointer.follow(ms,pointerInput,pointerReverse,sim.held);
     if(!outsideDesk)freePointer.follow(ms,pointerInput,pointerReverse,false);
     if(inside)deskPointer.follow(ms,deskXY,pointerReverse,sim.held);
    }
    if(trace.is_open()&&surface.ready){
     auto midi=[&](const MotionPointer& p){return p.stamp==ms&&p.key>=0?engine.base+p.key:-1;};
     const char* sources[]={"NONE","SCREEN","SINGLE","STEREO","OUTSIDE","HELD","BLOCKED"};
     trace<<"DESKKEY "<<ms<<' '<<byDesk<<' '<<midi(pointer)<<' '<<midi(deskPointer)<<' '
      <<(deskPointer.stamp==ms?deskPointer.pos.x:-1)<<' '<<(deskPointer.stamp==ms?deskPointer.pos.y:-1)<<' '
      <<(metric.fresh(ms)?relativeHeight():-9.)<<' '<<sources[applied]<<' '<<midi(screenPointer)<<' '
      <<(metric.at>=0?ms-metric.at:-1)<<' '<<engine.base<<'\n';
    }
    if(!boneMotion.blocked)bonePointer.follow(ms,boneMotion.euro.pos,pointerReverse,sim.held);
    if(trace.is_open())trace<<"MOTION "<<ms<<' '<<originalPointer.key<<' '<<pointer.key<<' '<<bonePointer.key
       <<' '<<motion.euro.pos.x<<' '<<motion.euro.pos.y<<' '<<boneMotion.bone.held<<' '<<boneMotion.blocked<<'\n';
   }
  }
  lastSlot=engine.visible?slot:-1;
  int raw;auto reason=indexReason(t,&raw);
  if(sim.enabled&&trace.is_open())trace<<"INDEX "<<engine.now<<' '<<engine.visible<<' '
    <<(engine.visible&&engine.palms[slot].seen==engine.now?slot:-1)<<' '<<followSingle<<' '<<reason<<'\n';
  auto& tip=engine.palms[slot].tips[1];
  DeskLocation location{keyPosition(tip.x,tip.y),raw};
  int selected=raw;
  if(pointing()){
   selection.reset();
   if(raw>=0){
    selection.stamp=engine.now;selection.stable=pointer.key;selection.pending=pointer.pending;
    if(trace.is_open())trace<<"POINTER "<<engine.now<<' '<<pointer.pos.x<<' '<<pointer.pos.y<<' '<<raw<<' '<<sim.held<<'\n';
   }
  }else selected=location.track(selection,plane,engine.base,engine.now,port.gate.down,airborne(t),front);
  int travel=raw;
  aimNote=raw;
  if(pointing()){
   travel=freePointer.stamp==engine.now&&freePointer.key>=0?engine.base+freePointer.key:-1;
   auto pose=raw>=0&&handFrame.count==1&&handFrame.ms==engine.now?
    AirAim::Pose::read(engine.now,handFrame.hands[0],tracks[0].quality):AirAim::Pose{};
   aim.step(pose,sidePose,pointer.pos.x,pointer.pos.y,raw,sim.held);
   // The seam latch reasons in image-mapped units. Desk units do not need it.
   aimNote=metricOn()?raw:aim.choose(raw,aimMask);
   if(trace.is_open()&&raw>=0){
    auto full=aim.choose(raw,AirAim::All);
    trace<<"AIM "<<engine.now<<' '<<raw<<' '<<full<<' '<<aim.paired<<' '<<aim.predicted<<' '<<aim.movement;
    for(int mask:{8,9,11})trace<<' '<<aim.choose(raw,mask);
    trace<<' '<<travel<<' '<<aimMask<<'\n';
   }
  }
  if(guide.running())guide.frame(engine.now,travel,selected,changed,trace);
  if(trace.is_open())trace<<"KEY "<<engine.now<<' '<<raw<<' '<<selected<<' '
    <<(selection.pending<0?-1:engine.base+selection.pending)<<' '<<port.gate.down<<'\n';
  if(trace.is_open()&&jumpUntil>=0&&engine.now>jumpUntil){
   trace<<"JUMP_END "<<engine.now<<'\n';jumpUntil=-1;
  }
  if(trace.is_open()&&raw>=0){
   auto dt=jumpPrevMs<0?9999:engine.now-jumpPrevMs;
   if(jumpPrev>=0&&raw!=jumpPrev&&dt<=90){
    if(jumpUntil<engine.now)trace<<"JUMP_BEGIN "<<engine.now<<' '<<jumpPrev<<' '<<raw<<' '<<dt<<'\n';
    trace<<"JUMP_FRAME "<<engine.now<<' '<<jumpPrev<<' '<<raw<<' '<<selected<<' '<<dt<<' '<<reason<<'\n';
    jumpUntil=engine.now+500;
   }
   jumpPrev=raw;jumpPrevMs=engine.now;
  }
   bool pointerMode=pointing()&&surface.ready;
   if(pointerMode && (!guide.running() || guide.stage!=DeskGuide::Sweep))updateTap(slot,raw,selected,reason);
   else updateTap(slot,raw,selected,reason);
 }
 void dispatchFrame(int64_t t){
  if(port.enabled)updateIndex(t);
  traceIndex(engine,false);play();traceFrame(t);
  // The last camera release also needs its KEY, R2P and F rows.
  if(cameraTap()&&guide.complete&&trace.is_open())endGuide();
 }
 void poll(){
  live.idle=side.idle=front&&(background||pausedInput||!frozen.empty());
  live.retain=front&&!background&&!pausedInput&&annotate<0;side.retain=live.retain.load();
  if(front)refreshPosition(false);
  if(annotate>=0){
   if(!frozen.empty())return;
   if(clockMs()>labelEnd)cancelLabel();
  }
  if(take.busy()&&(background||pausedInput))take.cancel(L"已暂停，本次未保存");
  syncMic();
  if(guide.running()&&!trace)endGuide();
  if(trace.is_open()){
   if(!guide.running()&&clockMs()>=traceEnd&&!sim.held){
    trace.close();
    if(front)startTrace();
   }
   else if(suspended!=(pausedInput||background)){
    suspended=!suspended;
    trace<<(suspended?"PAUSE ":"RESUME ")<<clockMs()<<endl;
   }
  }
  if(pausedInput||background){
   engine.cancel();witness.cancel();pairGate.reset();
   lock_guard<mutex> guard(live.gate);live.queue.clear();return;
  }
  if(guide.running())guide.tick(clockMs(),trace);
  if(port.enabled&&!paper.enabled)loadPlane();
  if(front&&trace.is_open()&&clockMs()>=nextRate){
   nextRate=clockMs()+1000;
   trace<<"RATES "<<clockMs()<<' '<<camera.captureFps.load()<<' '<<live.fps.load()
        <<' '<<second.captureFps.load()<<' '<<side.fps.load()<<'\n';
   for(int i:{0,1}){
    auto& c=i?second:camera;
    if(c.state==2)trace<<"STREAM "<<clockMs()<<' '<<i<<' '<<c.nativeW<<' '<<c.nativeH<<' '<<c.formatCode<<' '<<c.formatRate<<' '<<c.w<<' '<<c.h<<'\n';
   }
   trace.flush();
  }
  live.fast=cameraTap()&&followSingle&&!editing;
  pollSide();
  if(!paper.enabled)restoreSurface();
  if(!paper.enabled&&!pointing())findFrontDesk(clockMs());
  paperPoll(clockMs());
  if(requestSurface&&!pointing()&&pairedDevices()&&!guide.visible()){
   requestSurface=false;
   if(!surface.ready&&!editing){command(PlaneEdit);command(SurfaceFit);}
  }
  {
   deque<Observation> frames;
   {lock_guard<mutex> guard(live.gate);frames.swap(live.queue);}
   auto t=clockMs();
   for(auto& obs:frames)if(obs.ms>accept&&t-obs.ms<180){
    if(trace.is_open()&&obs.inferEnd)trace<<"PIPE "<<obs.ms<<' '<<obs.inferStart-obs.ms<<' '
     <<obs.inferEnd-obs.inferStart<<' '<<t-obs.inferEnd<<'\n';
    int before=engine.lesson.target();
    timing.observe(obs.ms,t);
    if(trace.is_open()&&cameraTap())trace<<"TRACK "<<obs.ms<<' '<<obs.singleGraph<<' '<<timing.limit()<<'\n';
    if(front&&trace.is_open())trace<<"INFER "<<obs.ms<<" 0 "<<obs.inferenceWidth<<' '<<obs.singleGraph<<' '<<obs.inferEnd-obs.inferStart<<' '<<obs.arrival<<'\n';
    frontFrame(0,obs);take.observe(0,obs);
    if(port.enabled)handFrame=obs;
    engine.update(obs,mirror,turn);trackCursor(engine,false);
    if(before>=0&&before!=engine.lesson.target()){
     if(trace.is_open())trace<<"LEARN "<<obs.ms<<' '<<before<<' '<<engine.lesson.amplitude[before]<<'\n';
     engine.cancel();witness.cancel();pairGate.reset();
    }
    engine.confirm(mic.signal.tap,t);
    if(!paper.active())dispatchFrame(t);
   }
  }
  if(paper.active())return;
  if(sim.enabled){
   auto now=clockMs();
   if(!pausedInput&&!background){
    int key=visionKey(now);
    if(directMode()){
     auto& g=port.gate;
     g.level=sim.held?100:0;g.armed=!sim.held;
     sim.history[sim.cursor]=g.level;sim.cursor=(sim.cursor+1)%200;
    }else sim.tick(port.gate,now,key);
    if(trace.is_open())trace<<"SIM "<<now<<' '<<sim.pattern<<' '<<port.gate.level<<' '<<port.gate.threshold<<' '<<key<<' '<<port.gate.down<<' '<<port.gate.hits<<'\n';
   }
  }else if(port.enabled)port.poll(clockMs(),visionKey(clockMs()));
  if(take.busy())take.tick(clockMs());
  if(camera.state==4||live.status==2)engine.cancel();
  auto t=clockMs();if(!waitingForFrame(t))engine.expire(t);engine.confirm(mic.signal.tap,t);play();
 }
 void preview(float x,float y,float width,float height,Camera& camera,Engine& engine){
  using namespace studio;
  box(x,y,width,height,12,0x060f1d);
  if(camera.state!=2)return;
  if(!camera.tex)glGenTextures(1,&camera.tex);
  glBindTexture(GL_TEXTURE_2D,camera.tex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  {
   lock_guard<mutex> guard(camera.lock);
   if(!camera.w||!camera.h)return;
   float k=min(width/camera.w,height/camera.h);
   x+=(width-camera.w*k)/2;y+=(height-camera.h*k)/2;width=camera.w*k;height=camera.h*k;
   if(camera.dirty){
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,camera.w,camera.h,0,0x80E1,GL_UNSIGNED_BYTE,camera.pixels.data());camera.dirty=false;
   }
  }
  float u=mirror!=turn?1.f:0.f,v=(turn!=(port.enabled&&playerView))?1.f:0.f;
  glEnable(GL_TEXTURE_2D);color(studio::white);
  glBegin(GL_QUADS);
  glTexCoord2f(u,v);glVertex2f(x,y);glTexCoord2f(1-u,v);glVertex2f(x+width,y);
  glTexCoord2f(1-u,1-v);glVertex2f(x+width,y+height);glTexCoord2f(u,1-v);glVertex2f(x,y+height);
  glEnd();glDisable(GL_TEXTURE_2D);
  if(port.enabled&&!pointing() && &camera==&second&&surface.ready&&(!front||editing||overlayFront||guide.visible()))drawSideSurface(x,y,width,height);
  if(port.enabled){if(!pointing()&& &camera==&::camera){drawPlane(x,y,width,height);if(!editing)restoreHands(x,y,width,height);else if(!sim.enabled)return;}}
  else if(engine.ready&&!engine.fixed){
   for(int i=0;i<=14;i++){
    float pos=engine.left+i*engine.span/14;if(pos<0||pos>1)continue;
    bool edge=i==0||i==7||i==14;
    box(x+pos*width,y,edge?2.f:1.f,height,0,edge?green:studio::white,edge?.62f:.24f);
    if(hasBlack(i)){
     float kw=width*engine.span*.66f/14;
     box(x+pos*width-kw/2,y,kw,19,2,0x071323,.82f);
    }
   }
  }
  if(front&&port.enabled){
   if(pointing())return;
   auto& c=cursors[&camera==&second];
   bool fresh=c.visible(clockMs());
   if(fresh){
    float cx=x+c.pos.x*width,cy=y+viewY(c.pos.y,playerView)*height;
    bool uncertain=c.suspect||c.stamp!=engine.now;
    Color ink=uncertain?0x98aabb:editing||port.gate.down>=0?green:airborne(clockMs())?0x71cfff:0xffbd46;
    box(cx-7,cy-7,14,14,7,ground);box(cx-4,cy-4,8,8,4,ink);
   }
   return;
  }
  for(int s=0;s<2;s++){
   auto& palm=engine.palms[s];if(engine.now!=palm.seen||!engine.visible)continue;
   for(int i=0;i<5;i++){
    auto& f=palm.tips[i];
    if(port.enabled){
     if(editing&&(tipState(engine,clockMs())!=4||i!=1))continue;
     if(i!=1||(!editing&&s!=indexSlot(engine))||f.x<=0||f.x>=1||f.y<=0||f.y>=1)continue;
     float cx=x+f.x*width,cy=y+viewY(f.y,playerView)*height;
     if(editing){box(cx-7,cy-7,14,14,7,ground);box(cx-4,cy-4,8,8,4,green);continue;}
     Color ink=port.gate.down>=0?green:airborne(clockMs())?0x71cfff:0xffbd46;
     box(cx-5,cy-5,10,10,5,ground);box(cx-3,cy-3,6,6,3,ink);
     float ly=cy<y+30?cy+18:cy-18;
     box(cx-9,ly-9,18,18,9,ink);text(cx,ly,L"2",13,ground);continue;
    }
    float xx=x+std::clamp(f.x,0.f,1.f)*width,yy=y+std::clamp(f.y,0.f,1.f)*height;
    Color tone=f.down>=0&&(!dual||sent[f.down])?green:((s^(reverse && &engine==&witness))?0x74cdfc:0xff99bb);
    if(engine.lesson.active())tone=engine.lesson.target()==s*5+i?0xffc364:0x8195ab;

    float r=f.down>=0?15.f:12.f;
    yy=std::clamp(yy,y+r+9,y+height-r-2);
    box(xx-r-2,yy-r-2,2*r+4,2*r+4,r+2,ground);
    box(xx-r,yy-r,2*r,2*r,r,tone);
    text(xx,yy,to_wstring(i+1),15,ground);
    if(!port.enabled&&f.armed)box(xx-4,yy-r-9,8,5,2,0xffc364);
   }
  }
 }
 void keyboard(float y,float h){
  using namespace studio;
  const float w=98,x=34;
  auto key=[&](int offset,float xx,float width,bool black){
   int k=engine.base+offset;
   float height=black?h*float(Plane::depth):h;
   bool on=sent[k];auto bg=on?green:black?0x142239u:0xe1eaf4u;
   bool target=port.enabled&&visionKey(clockMs())==k;
   if(target&&!on)bg=0xffbd46;
   if(!port.enabled&&!on&&hovered==KeyId+k)bg=black?0x344e70:0xc1e3fa;
   box(xx,y,width,height,4,bg);
   if(black&&!on)box(xx+3,y+height-8,width-6,5,2,0x34445a);
   buttons.push_back({KeyId+k,xx,y,width,height});
   Color tc=(on||target)?ground:black?0xc5d6e9:0x36526c;
   text(xx+width/2,y+height-(black?18:19),wide(pitch(k)),black?13:16,tc);
   if(guide.target()==k){
    float cx=xx+width/2,cy=y+height-(black?42.f:45.f);
    box(cx-21,cy-10,42,20,6,0x6343b0);
    text(cx,cy,L"目标",13,studio::white);
   }
   if(port.enabled)return;
   int c=0;
   for(int side=0;side<2;side++)for(int i=0;i<5;i++){
    auto& palm=engine.palms[side];auto& f=palm.tips[i];
    if(!engine.visible||engine.now!=palm.seen||(f.down>=0?f.down:f.key)!=k)continue;
    float cy=y+height-(black?41:min(47.f,h*.30f));
    if(c>=2)continue;
    float cx=xx+width/2+(c++?17.f:-5.f);
    Color tint=on?ground:side?0x2480ba:0xc34376;
    box(cx-10,cy-10,20,20,10,tint);text(cx,cy,to_wstring(i+1),13,studio::white);
   }
  };
  // hit() checks in registration order, so black keys must be first.
  auto start=buttons.size();
  for(int i=0;i<14;i++)key(desk::white[i],x+w*i,w-2,false);
  for(int i=1;i<14;i++)if(hasBlack(i))key(desk::white[i]-1,x+w*i-.33f*w,.66f*w,true);
  std::reverse(buttons.begin()+start,buttons.end());
  if(pointing()&&pointer.key>=0&&pointer.stamp>=0&&clockMs()-pointer.stamp<=160&&!background&&!pausedInput){
   float cx=x+w*pointer.pos.x,cy=y+h*pointer.pos.y;
   bool press=port.gate.down>=0;
   float radius=press?10.f:13.f;
   box(cx-radius,cy-radius,2*radius,2*radius,radius,0x071323);
   radius-=3;
   box(cx-radius,cy-radius,2*radius,2*radius,radius,press?green:0x34d8ff);
   box(cx-3,cy-3,6,6,3,studio::white);
  }
 }
 void diagnostics(float ph,const wstring& state){
  using namespace studio;
  float line=std::clamp((ph-164)/6.f,22.f,35.f);
  auto now=clockMs();
  text(793,102,state,18,mic.failed?0xffbe71:studio::white,0,320);
  text(1383,102,to_wstring(engine.visible*5)+L" / 10 指     "+to_wstring(live.fps.load())+L" 帧/秒",14,green,1);
  wstring hint=!engine.ready?L"双手左右分开，十指轻贴桌面静止约 1 秒":L"抬高 100% 为触发准备线 · 下降速度按每秒跨过的准备线高度估算";
  if(monitor.error)hint=L"播放设备不可用，请检查系统音频";
  if(live.status==2)hint=L"请运行 SetupDesk.ps1 安装手部模型";
  text(793,126,hint,13,muted,0,585);
  box(793,141,590,3,1,0x30445c);
  if(engine.progress>.01f)box(793,141,590*engine.progress,3,1,green);
  for(int side=0;side<2;++side){
   float x=794+side*303.f;
   Color tint=side?0x74cdfc:0xff99bb;
   auto& palm=engine.palms[side];
   text(x,159,side?L"右手":L"左手",14,tint,0);
   text(x+85,159,L"抬高",13,muted);
   text(x+161,159,L"下降 / 秒",13,muted);
   text(x+241,159,L"触键",13,muted);
   static const wchar_t* names[]={L"1 拇",L"2 食",L"3 中",L"4 环",L"5 小"};
   for(int i=0;i<5;i++){
    float y=159+line*(i+1);
    auto& f=palm.tips[i];
    bool valid=engine.ready&&engine.visible&&palm.seen==engine.now&&!pausedInput&&!background&&f.measured;
    bool on=valid&&f.down>=0;
    if(i%2==0||on)box(x-5,y-line*.44f,289,line*.88f,4,on?0x134b45:0x182a40);
    text(x,y,names[i],14,tint,0);
    if(!valid){text(x+85,y,L"—",13,muted);text(x+161,y,L"—",13,muted);text(x+241,y,L"—",13,muted);continue;}
    int lift=int(min(999.f,f.height*100+.5f)),speed=int(min(999.f,f.fall+.5f));
    text(x+85,y,to_wstring(lift)+L"%",14,f.armed?0xffc36c:studio::white);
    text(x+161,y,to_wstring(speed),14,studio::white);
    wstring tag=on?L"按 "+wide(pitch(f.down)):f.pending>=0?L"等声音":f.armed?L"抬起":
       now-f.ignored<350?L"未确认":L"静放";
    text(x+241,y,tag,14,on?green:f.pending>=0||f.armed?0xffc36c:muted);
   }
  }
  float cy=79+ph-76;
  box(792,cy-18,590,36,6,0x0a182a);
  bool recent=now-mic.signal.tap<180;
  text(805,cy,mic.device?(recent?L"检测到敲击":L"麦克风波形"):mic.failed?L"无麦克风输入":L"麦克风已关",14,recent?green:muted,0);
  if(mic.device){
   box(914,cy,452,1,0,0x36536b);
   for(int j=0;j<100;j++){
    auto r=mic.signal.trace[(mic.signal.head+j)%100];
    float up=min(16.f,180.f*r.high),low=min(16.f,-180.f*r.low);
    box(914+4.52f*j,cy-up,3,max(1.f,up+low),0,recent?green:0x75c9ef);
   }
  }else text(1366,cy,mic.failed?L"检查录音权限或切回纯视觉":L"选择「视觉＋声音」开启波形",13,muted,1);
  text(793,79+ph-27,engine.fixed?L"每手 C D E F G":engine.requireSound?L"落指＋敲击确认":L"按位置弹奏",14,green,0);
 }
 void imagePanel(float ph,const wstring& state){
  using namespace studio;
  auto& camera=adjusted();
  auto pair=camera.tuning.snapshot();
  text(797,108,tuneAux?L"调副摄":L"调主摄",20,studio::white,0);
  text(906,109,camera.state==2?camera.deviceName:state,14,muted,0,247);
  if(camera.state==2&&(pair[0].manual()||pair[1].manual()))button(ResetImage,1173,108,114,L"恢复初始");
  button(tuneAux?TuneAux:Tune,1297,108,85,L"收起",true);
  float space=min(119.f,(ph-110)/2);
  for(int i=0;i<2;++i){
   auto v=pair[i];
   float y=149+i*space;
   Color ink=i?0xffc575:green;
   text(797,y,i?L"白平衡":L"曝光",16,studio::white,0);
   if(camera.state!=2||!v.manual()){
    text(887,y,camera.state!=2?L"等待相机连接":L"此相机不支持手动调节",14,muted,0);continue;
   }
   text(884,y,to_wstring(v.value)+(i?L" K":L""),17,ink,0);
   text(996,y,v.failed?L"调节失败，请重试":v.pending?L"正在应用":v.automatic?L"拖动切换到手动":L"手动调节",13,v.failed?0xff927d:muted,0);
   if(v.toggle())button(i?BalanceAuto:ExposureAuto,1270,y,112,v.automatic?L"自动 · 开":L"自动 · 关",v.automatic);
   y+=37;
   button(i?BalanceLess:ExposureLess,797,y,39,L"−");
   button(i?BalanceMore:ExposureMore,1343,y,39,L"+");
   float f=std::clamp(float(v.value-v.lo)/(v.hi-v.lo),0.f,1.f);
   box(857,y-3,465,6,3,0x354961);
   if(f>.013f)box(857,y-3,465*f,6,3,ink);
   box(848+465*f,y-9,18,18,9,ink);
   buttons.push_back({i?BalanceBar:ExposureBar,857,y-16,465,32});
   text(857,y+21,i?L"偏冷":L"更暗",12,muted,0);
   text(1322,y+21,i?L"偏暖":L"更亮",12,muted,1);
  }
 }
 void renderPage(){
  using namespace studio;
  RECT r;GetClientRect(view,&r);if(!r.right||!r.bottom)return;
  unit=min(r.right/1440.f,r.bottom/640.f);W=r.right/unit;H=r.bottom/unit;
  glViewport(0,0,r.right,r.bottom);glClearColor(.032f,.068f,.12f,1);glClear(GL_COLOR_BUFFER_BIT);
  glEnable(GL_BLEND);glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);ortho();buttons.clear();
  float dx=(W-1440)*.5f;
  glTranslatef(dx,0,0);
  if(paper.active()){drawPaper();for(auto& b:buttons)b.x+=dx;SwapBuffers(dc);return;}
  if(!frozen.empty()){drawLabel();SwapBuffers(dc);return;}
  box(0,0,1440,62,0,ground);box(0,61,1440,1,0,0x263950);
  for(int i=0;i<5;i++){float len=25-abs(2-i)*8.f;box(34+i*5,31-len*.5f,3,len,1.5f,green);}
  text(68,30,L"piARno",21,studio::white,0);
  text(180,30,pointing()?L"屏幕钢琴":front?L"前置双摄":take.enabled?L"桌面采集":L"十指桌面琴",19,studio::white,0);

  if(editing){
   if(sim.enabled)button(SurfaceFit,316,31,138,surface.step>=0?L"重新采点":L"双摄贴桌");
   if(!sim.enabled)text(720,76,fitStatus==2?L"双摄验证通过 · 请保存琴区":surface.step>=0?surfaceHint().c_str():fitStatus>0?L"已贴合桌沿 · 确认后保存":fitStatus<0?L"桌沿不清晰 · 请露出桌沿再试":L"适配桌面请移开手 · 双摄贴桌请用一根食指",16,fitStatus<0?0xffc364:green,.5f);
   button(PlaneFit,604,31,150,L"适配桌面",false,true);
   button(PlaneFlip,768,31,154,L"前后翻转");
   button(PlaneReset,936,31,120,L"恢复默认");
   button(PlaneUndo,1070,31,112,L"取消");
   if(surface.step>=0)text(523,31,to_wstring(surface.step+1)+L" / 5",16,green);
   if(surface.step<0)button(PlaneSave,1196,31,210,L"保存琴区",false,true);
   if(sim.enabled)calibrationViews();else preview(34,90,1372,H-122,camera,engine);
   for(auto& b:buttons)b.x+=dx;
   SwapBuffers(dc);return;
  }
  bool liveVideo=camera.state==2;
  wstring source=liveVideo?camera.deviceName:L"相机";
  if(guide.visible()){
   text(398,31,paper.live?metricStatus():cameraTap()?L"摄像头敲桌测试":L"食指与空格测试",17,green,0);
   text(1378,31,L"紫色为目标键     黄色为当前选键     绿色为发声键",15,studio::muted,1);
  }else{
  button(Tune,284,31,82,L"调主摄",tuningOpen&&!tuneAux);

  box(374,11,353,40,10,0x101f32);
  if(pointing())button(PlaneFlip,507,31,160,pointerReverse?L"前后已反转":L"前后反转",pointerReverse);
  else if(port.enabled)button(PlaneEdit,507,31,160,L"调整琴区",true);
  if(sim.enabled)button(TuneAux,379,31,115,L"调副摄",tuningOpen&&tuneAux);
  else if(dual&&take.enabled)button(TuneAux,495,31,109,L"调副摄",tuningOpen&&tuneAux);
  if(!port.enabled)tab(Visual,378,31,104,L"纯视觉",!engine.fixed&&!engine.requireSound);
  if(!port.enabled&&!take.enabled)tab(Fusion,483,31,131,L"视觉＋声音",engine.requireSound);
  if(!port.enabled&&!take.enabled)tab(Fixed,615,31,108,L"固定十指",engine.fixed);
  if(paper.enabled)button(PaperOpen,743,31,144,L"A4 标定",paper.live);
  else if(port.enabled)button(ViewToggle,743,31,144,front&&cameraTap()?(pointing()?L"食指鼠标":L"桌面投影"):front?L"显示琴区":playerView?L"演奏者视角":L"相机视角",front&&cameraTap()?pointing():front?overlayFront:playerView);
  else text(887,31,source,14,studio::muted,1,145);
  button(Switch,902,31,92,liveVideo&&camera.deviceCount>1?L"换摄像头":L"重连相机");
  button(Mirror,1003,31,86,L"左右镜像",mirror);
  button(Turn,1098,31,90,L"转 180°",turn);
  button(Back,1254,31,152,L"返回练习室   Esc",true);
  }
  float kh=pointing()?std::clamp(H*.32f,158.f,H-480.f):std::clamp(H*.255f,158.f,245.f),ky=H-kh-28,ph=ky-147;
  float pw=(debug||tuningOpen)?720.f:898.f;
  bool split=dual&&!tuningOpen&&!sim.enabled;
  if(split)pw=677;
  // Fit both full frames between the camera headers and the controls.
  const float videoTop=split?120.f:79.f;
  const float videoBottom=79+ph-(split?59.f:0.f);
  const float videoHeight=videoBottom-videoTop;
  if(tuningOpen&&tuneAux&&dual)preview(34,videoTop,pw,videoHeight,second,witness);
  else if(front&&sim.enabled&&!tuningOpen){
   auto feed=[&](float x,Camera& cam,Engine& e,Live& tracker,bool aux){
    bool online=cam.state==2&&tracker.status==1;
    box(x,79,350,ph,12,0x101f32);
    text(x+14,102,aux?L"副摄":L"主摄",16,studio::white,0);
    text(x+336,102,online?L"采集 "+to_wstring(cam.captureFps.load())+L"   识别 "+to_wstring(tracker.fps.load())+L" FPS":L"等待连接",14,online?green:0xffc364,1);
    preview(x+4,126,342,ph-96,cam,e);
    text(x+175,79+ph-24,tipState(e,clockMs())==4?L"食指已跟踪":L"请露出手掌和食指",15,studio::muted);
   };
   feed(34,camera,engine,live,false);feed(404,second,witness,side,true);
   if(!guide.visible()){
    wstring hint=L"F8 主摄   F9 副摄   F10 复核 "+to_wstring(reviews.size())+L" 帧";
    if(clockMs()<updatedUntil)hint=L"已加载 GEIST 新定位模型";
    if(annotate>=0)hint=L"等待单手入镜 · Esc 取消";
    text(394,79+ph-49,hint,14,studio::white);
   }
  }
  else if(sim.enabled&&!tuningOpen){
   bool linked=second.state==2;
   float w=720.f;
   auto feed=[&](float x,Camera& cam,Engine& e,Live& tracker,bool aux){
    auto now=clockMs();
    text(x,95,(aux?L"副摄  ·  ":L"主摄  ·  ")+cam.deviceName,15,studio::white,0,w-86);
    text(x+w,95,to_wstring(tracker.fps.load())+L" FPS",14,green,1);
    preview(x,117,w,ph-76,cam,e);
    text(x,79+ph-18,tracker.status==2?L"手部模型异常":cameraTap()?surfaceLabel(now):indexStatus(now),14,
     cameraTap()?(surfaceState(now)==4?green:0xffc364):(rawIndexKey(now)>=0?green:0xffc364),0,300);
   };
   feed(34,camera,engine,live,false);
   if(linked){
    // Keep the auxiliary feed below the projected keys in player view.
    float h=min(92.f,(ph-76)*.29f),aw=h*1.60f;
    float ax=750-aw,ay=playerView?79+ph-42-h:121;
    box(ax-2,ay-2,aw+4,h+4,6,ground);
    preview(ax,ay,aw,h,second,witness);
    text(754,79+ph-18,L"副摄  ·  "+second.deviceName+L"   "+to_wstring(side.fps.load())+L" FPS",14,studio::muted,1,390);
   }
   else text(754,79+ph-18,L"等待第二台外接相机 · 每 4 秒重试",15,0xffc364,1);
  }
  else preview(34,videoTop,pw,videoHeight,camera,engine);
  float mid=videoTop+videoHeight/2;
  if(!liveVideo)text(34+pw/2,mid,camera.state==4?L"相机未就绪，请检查占用和相机权限":L"正在打开摄像头…",19,studio::muted);
  if(camera.state==4)button(Retry,pw/2-36,mid+50,140,L"重试",false,true);
  if(!split)box(52+pw,79,1354-pw,ph,12,0x112135);
  wstring state=live.status==2?L"手部模型加载失败":camera.state==4?L"请检查相机":!liveVideo?L"连接相机中":
    live.status==0?L"正在启动手部识别":pausedInput?L"已暂停感应":engine.ready?L"自由弹奏":engine.visible==2?L"保持双手静止":L"双手平放，准备校准";
  if(background)state=L"已暂停 · 点击窗口恢复";
  if(mic.failed)state=L"麦克风不可用 · 点视觉＋声音重试";
  if(split){
   preview(729,videoTop,pw,videoHeight,second,witness);
   auto badge=[&](float x,const wstring& name,Engine& e,Live& tracker){
    box(x,78,677,34,8,ground);
    text(x+11,95,name,15,studio::white,0,340);
    text(x+666,95,to_wstring(tracker.fps.load())+L" FPS    "+to_wstring(e.visible)+L" / 2 手    "+(e.ready?L"已校准":L"待校准"),15,e.ready?green:0xffc36c,1);
   };
   badge(34,L"主摄 · 定琴键   "+source,engine,live);
   badge(729,L"副摄 · 核对手指   "+(second.state==2?second.deviceName:L"等待外接相机"),witness,side);
   bool both=engine.ready&&witness.ready&&engine.visible==2&&witness.visible==2;
   using Reason=Engine::Reason;
   wstring help=witness.reason==Reason::Hands?L"双手入镜":witness.reason==Reason::Edge?L"指尖移离边缘":
    witness.reason==Reason::Move?L"双手放稳":L"保持静止 "+to_wstring(int(witness.progress*100))+L"%";
   wstring msg=background||pausedInput||!liveVideo||live.status==2?state:
    !engine.ready?L"主摄校准 · 十指平放，双手分开约 1 秒":
    second.state!=2||side.status==2?L"等待第二台外接相机 · 正在重连":
    !witness.ready?L"主摄单指可用 · 副摄请"+help:
    !both?L"跟踪不完整 · 请让两边都看到双手":L"主摄识别 · 副摄辅助";
   box(34,79+ph-51,1372,48,9,ground);
   text(52,79+ph-27,msg,16,both?green:0xffc36c,0,454);
   text(518,79+ph-27,L"主摄 "+to_wstring(pairGate.candidates)+L"   双摄 "+to_wstring(pairGate.confirmed-pairGate.solo)+L"   单指 "+to_wstring(pairGate.solo)+L"   拦截 "+to_wstring(pairGate.blocked),16,studio::white,0,440);
  }else if(tuningOpen)imagePanel(ph,state);
  else if(guide.visible())guidePanel(79+ph-27);
  else if(sim.enabled)simulationPanel(79+ph-27);
  else if(port.enabled)glovePanel(79+ph-27);
  else if(debug)diagnostics(ph,state);
  else{
  box(976,104,8,8,4,engine.ready?green:0xffc36c);
  text(997,107,state,20,studio::white,0,274);
  text(1380,108,to_wstring(live.fps.load())+L" 帧/秒",13,studio::muted,1);
  text(976,145,L"已识别 "+to_wstring(engine.visible)+L" 只手     "+to_wstring(engine.visible*5)+L" / 10 指",15,green,0);
  text(1335,145,L"左手",14,0xff99bb,1);text(1380,145,L"右手",14,0x74cdfc,1);
  box(976,167,404,4,2,0x2c4057);
  if(engine.progress>.01f)box(976,167,404*engine.progress,4,2,green);
  bool error=live.status==2||monitor.error;
  wstring tip=live.status==2?L"请运行 SetupDesk.ps1 安装手部模型。":monitor.error?L"音频不可用，请检查播放设备。":
   !engine.ready?L"相机斜向下拍桌面，双手左右分开。":engine.fixed?L"每只手的五根手指对应 C D E F G。":L"左右移手换音，向前伸进黑键区。";
  text(976,198,tip,16,error?0xffc36c:studio::white,0,410);
  text(976,224,engine.ready?L"抬起一指再敲桌，黄色短线表示已抬起。":L"十指自然张开，指尖贴桌静止约 1 秒。",15,studio::muted,0,406);
  if(ph>292)text(976,254,mic.device?L"麦克风已开 · 敲击声确认落指":L"可点下方琴键试音。空格键重新校准。",14,studio::muted,0);
  }
  if(guide.visible()){
   text(720,ky-33,guide.running()?(cameraTap()?L"主摄识别食指抬落    ·    直接敲桌，无需空格":L"右手食指选键    ·    空格控制起音和停音"):L"本轮统计仅包含模拟器收到的输入和软件发声指令",16,studio::muted);
  }else{
  float cy=79+ph-27;
  button(Calibrate,973,cy,156,port.enabled?L"重置跟踪":L"重新校准",false,true);
  if(!port.enabled)button(Sensitivity,1138,cy,130,engine.sensitivity==0?L"灵敏度 低":engine.sensitivity==1?L"灵敏度 中":L"灵敏度 高",true);
  button(Pause,1279,cy,103,pausedInput?L"恢复感应":L"暂停感应",pausedInput);
  float line=ky-33;
  if(!port.enabled)button(Dual,1052,line,146,dual?L"双摄 · 开":L"双摄 · 关",dual);
  if(dual&&(!sim.enabled||second.state==2))button(FlipSide,1210,line,196,reverse?L"副摄左右已交换":L"交换副摄左右手",reverse);
  if(!port.enabled&&!dual)button(Debug,34,line,128,debug&&!tuningOpen?L"收起调试":L"调试面板",debug&&!tuningOpen);
  button(Lower,176,line,39,L"−");button(Higher,327,line,39,L"+");
  text(271,line,wide(pitch(engine.base))+L" – "+wide(pitch(engine.base+23)),15);
  wstring notes;
  for(int i=0;i<128;i++)if(sent[i])notes+=wide(pitch(i))+L"   ";
  auto& lesson=engine.lesson;
  if(!port.enabled&&!take.enabled)button(Learn,378,line,120,lesson.active()?L"结束并试弹":L"逐指校准",lesson.active());
  if(port.enabled){
   int key=visionKey(clockMs());
   wstring msg=background?L"窗口暂停":pausedInput?L"感应已暂停":airborne(clockMs())?L"双摄 · 指尖悬空":key<0&&pointing()?L"伸出食指，移动下方蓝色光标":key<0?L"食指移入琴区 · 点上方「调整琴区」拖动四角":
    wstring((key%12==1||key%12==3||key%12==6||key%12==8||key%12==10)?L"黑键  ":L"白键  ")+wide(pitch(key))+(port.gate.down>=0?L"    发声 "+wide(pitch(port.gate.down)):port.gate.armed?L"    已抬起":L"    等待抬指");
   text(698,line,msg,17,green,.5f,610);
   if(sim.enabled){
    button(Report,1048,line,150,L"分析当前日志");
   }
  }else if(take.enabled){text(720,line,L"采集期间静音 · 双手完整入镜即可",16,green);}
  else if(lesson.active()){
   button(Skip,958,line,82,L"跳过");
   int id=lesson.target();
   const wchar_t* fingers[]={L"拇指",L"食指",L"中指",L"无名指",L"小指"};
   wstring name=wstring(id>=5?L"右手":L"左手")+fingers[id%5];
   wstring action=lesson.high>=2?L"放回桌面":lesson.quiet<5?L"平放双手":L"单独抬起稍停";
   wstring prompt=!engine.ready?L"双手分开放平，校准期间静音":
     to_wstring(lesson.step+1)+L"/10  "+name+L"  "+to_wstring(lesson.attempt+1)+L"/2  "+(lesson.retry?L"重试 · ":L"")+action;
   text(728,line,prompt,16,0xffc364,.5f,441);
  }else{
   int count=0;for(float a:lesson.amplitude)if(a)++count;
   if(notes.empty())notes=count?L"已校准 "+to_wstring(count)+L" 指 · 请试弹":L"等待触键";
   text(772,line,notes,17,green,.5f,523);
  }
  if(sim.enabled)button(FollowSingle,34,line,128,followSingle?L"单手跟随":L"仅右手",followSingle);
  else if(dual)text(98,line,L"双视角",16,green);
  else text(1406,line,engine.fixed?L"五指位  ·  左右手各五个白键":L"双八度  ·  14 个白键  /  10 个黑键",14,studio::muted,1,196);
  }
  if(take.enabled)take.draw(ky,kh);else keyboard(ky,kh);
  for(auto& b:buttons)b.x+=dx;
  SwapBuffers(dc);
 }
} mode;
}
