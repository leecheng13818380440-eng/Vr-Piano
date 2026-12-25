// Exercise the actual Win32 window procedure with controlled camera samples.
// Link against the same MIDI objects and libraries as WindowsPiano/main.cpp.
#include "main.cpp"

int wmain(int argc,wchar_t** argv){
 if(argc!=2)return 2;
 root=argv[1];
 auto pcm=readSmall("grand.pcm");
 assert(piano.load(pcm.data(),pcm.size()));
 initWindow(GetModuleHandle(nullptr)); // hidden, no camera or audio device required
 auto& m=desk::mode;
 m.active=m.port.enabled=true;
 m.sim.select(m.port.gate,glove::Simulator::Manual);
 m.live.status=1;camera.state=2;
 m.tracePath=root/"space-test.log";
 m.trace.open(m.tracePath);
 assert(m.trace);
 auto point=[&](double u,double v){
  auto& e=m.engine;
  e.now=desk::clockMs();e.visible=1;e.palms[1].seen=e.now;
  auto p=m.plane.keyPoint(desk::Plane::Projection(m.plane),u,v);
  auto& f=e.palms[1].tips[1];f.x=float(p.x);f.y=float(p.y);
  m.selection.reset();
  m.selection.update(m.plane,e.now,f.x,f.y,-1);
 };
 auto space=[](bool down,bool repeat=false){
  SendMessageW(host,down?WM_KEYDOWN:WM_KEYUP,VK_SPACE,repeat?1L<<30:0);
 };
 auto white=m.engine.base,black=white+1;
 point(.5,.8);
 space(true);space(true,true);space(false); // both edges before a single poll
 assert(m.sent.none()&&m.pressId==1&&m.port.gate.hits==1);
 float samples[4800];piano.render(samples,4800);
 assert(any_of(begin(samples),end(samples),[](float v){return abs(v)>.0001f;}));
 point(1,.2);space(true);
 assert(m.sent[black]);
 point(.5,.8);m.play();assert(m.sent[black]&&m.sent.count()==1);
 space(false);space(false);assert(m.sent.none());
 m.engine.visible=0;space(true);point(.5,.8);m.play();
 assert(m.sent.none());space(false);
 space(true);assert(m.sent[white]);m.engine.visible=0;m.play();assert(m.sent.none());
 point(.5,.8);m.play();assert(m.sent.none());space(false);
 point(.5,.8);space(true);
 SendMessageW(host,WM_ACTIVATEAPP,FALSE,0);
 assert(m.sent.none()&&!m.sim.held);
 SendMessageW(host,WM_ACTIVATEAPP,TRUE,0);
 space(false);
 point(1,.2);m.engine.now-=200;m.engine.palms[1].seen=m.engine.now;
 space(true);space(false);assert(m.sent.none());
 point(.5,.8);space(true);space(false);
 point(.5,.8);space(true);space(false);
 assert(m.pressId==8&&m.port.gate.hits==6&&m.sent.none());
 m.trace.close();

 // Feed landmarks into the actual tracker assignment and projection together.
 auto& e=m.engine;
 e=desk::Engine{};m.selection.reset();
 desk::Observation obs;
 obs.ms=desk::clockMs()-30;obs.count=1;
 auto hand=[&](int i,float x,double u){
  auto& h=obs.hands[i];
  h.p.fill({x,.6f,0});h.p[0].y=.8f;
  auto tip=m.plane.keyPoint(desk::Plane::Projection(m.plane),u,.8);
  h.p[8]={float(tip.x),float(tip.y),0};
 };
 auto frame=[&](){
  ++obs.ms;e.update(obs,false,false);m.updateIndex(obs.ms);m.play();
 };
 hand(0,.2f,.5);frame();
 assert(e.palms[0].seen==e.now&&m.indexSlot(e)==0&&m.visionKey(e.now)==white);
 m.sim.enabled=false;assert(m.indexSlot(e)==1&&m.visionKey(e.now)<0);m.sim.enabled=true;
 m.command(desk::FollowSingle);frame();
 assert(string_view(m.indexReason(e.now))=="NO_RIGHT"&&m.visionKey(e.now)<0);
 m.command(desk::FollowSingle);frame();
 space(true);assert(m.sent[white]);
 hand(1,.8f,7.5);obs.count=2;frame();
 assert(m.sent.none()&&m.port.gate.down<0&&m.indexSlot(e)==1&&m.visionKey(e.now)==white+12);
 space(false);space(true);assert(m.sent[white+12]);
 obs.count=1;frame();assert(m.sent.none());space(false);
 obs.hands[0].p[8]={.5f,.12f,0};frame();
 assert(string_view(m.indexReason(e.now))=="OUTSIDE"&&m.visionKey(e.now)<0);
 obs.hands[0].p[8].x=-.1f;frame();
 assert(string_view(m.indexReason(e.now))=="TIP_OUT");
 obs.count=0;frame();assert(string_view(m.indexReason(e.now))=="NO_HAND");
 m.reverse=false;assert(m.indexSlot(m.witness)==1);
 m.reverse=true;assert(m.indexSlot(m.witness)==0);
 puts("PASS single-hand selection, strict mode, dual hand, release on switch, outside, real glove and side routing");

 // Keep synthetic trial files out of the user's live log directory.
 root/="DeskLabTests";
 auto& g=m.guide;
 auto click=[&](int id){
  m.renderPage();
  for(auto& b:studio::buttons)if(b.id==id){
   auto pos=MAKELPARAM(int((b.x+b.w/2)*studio::unit),int((b.y+b.h/2)*studio::unit));
   assert(studio::hit(pos)==id);
   SendMessageW(host,WM_LBUTTONDOWN,MK_LBUTTON,pos);
   SendMessageW(host,WM_LBUTTONUP,0,pos);
   return;
  }
  assert(false);
 };
 auto begin=[&](){
  click(desk::TestStart);
  assert(g.stage==desk::DeskGuide::Seek&&m.trace.is_open()&&!m.cameraTap()&&m.directMode());
  point(7.5,.8);m.updateIndex(e.now);
  assert(g.stage==desk::DeskGuide::Sweep&&g.valid==1);
  g.tick(1000,m.trace);g.tick(2000,m.trace);
  click(desk::Pause);assert(m.pausedInput);
  space(true);space(false);assert(!m.pressId);
  click(desk::Pause);g.tick(99999,m.trace);
  assert(g.remaining==19000);
  g.tick(118999,m.trace);
  assert(g.stage==desk::DeskGuide::Repeat);
 };
 e.base=36;
 begin();
 m.traceEnd=0;m.poll();assert(m.trace.is_open());
 auto completed=m.tracePath;
 for(int i=0;i<23;i++){
  const int seq[]={60,61,62,61,60};
  int key=i>=10&&i<20?seq[i%5]:60;
  assert(g.target()==key);
  if(key==61)point(8,.2);else point(key==60?7.5:8.5,.8);
  space(true);space(true,true);assert(m.sent[key]);
  if(i>=20){
   for(int j=0;j<2;j++){
    Sleep(3);point(9.5+j,.8);m.updateIndex(e.now);m.play();
    assert(m.sent[key]&&m.sent.count()==1);
   }
  }
  space(false);assert(!m.sent.any());
 }
 assert(g.complete&&!g.writeError&&!m.trace.is_open()&&g.attempts==23&&m.pressId==23);
 assert(g.correct[0]==10&&g.correct[1]==10&&g.slides==3&&g.delays.size()==23);
 assert(g.on==23&&g.off==23&&!g.missed&&!g.extra&&!g.changed&&!g.early&&e.base==36);
 ifstream input(completed);string contents((istreambuf_iterator<char>(input)),{});
 assert(contents.find("TEST_RESULT COMPLETE attempts=23")!=string::npos);
 click(desk::TestClose);assert(!g.visible());
 begin();assert(m.tracePath!=completed);
 point(7.5,.8);space(true);
 SendMessageW(host,WM_ACTIVATEAPP,FALSE,0);
 SendMessageW(host,WM_ACTIVATEAPP,TRUE,0);
 assert(!m.sent.any()&&g.cancelled==1&&g.step==0);
 point(8,.2);space(true);space(false);assert(g.wrong==1);
 e.visible=0;space(true);space(false);assert(g.rejected==1&&g.missed==0);
 point(7.5,.8);space(true);e.visible=0;m.play();space(false);assert(g.early==1);
 g.frame(10,60,60,false,m.trace);g.frame(50,61,61,false,m.trace);g.frame(90,60,60,false,m.trace);
 assert(g.bounces==1);
 g.frame(120,-1,-1,false,m.trace);g.frame(145,61,61,false,m.trace);assert(g.bounces==1);
 click(desk::TestStop);assert(!g.complete&&g.attempts==3&&!m.trace.is_open()&&g.visible());
 click(desk::TestClose);
 desk::DeskGuide faulty;
 ostringstream out;
 faulty.next(desk::DeskGuide::Repeat,out,0);
 faulty.down(1,60,100);faulty.release(false,200,out);assert(faulty.missed==1);
 faulty.output(1,true,60,300);assert(faulty.extra==1);
 faulty.down(2,60,400);faulty.output(2,true,60,500);faulty.release(false,600,out);
 assert(faulty.noOff==1&&faulty.latency().first==100);
 puts("PASS guided test UI, full 23 presses, slide, focus, timing, rejected/wrong, missing, extra and partial save");

 // Camera mode starts with a static single hand. Only landmarks change;
 // neither an artificial glove frame nor a key message can count as a tap.
 click(desk::TapMode);assert(m.cameraTap());
 click(desk::TestStart);assert(m.cameraTap());
 space(true);space(false);assert(!m.pressId);
 e=desk::Engine{};
 obs.count=1;obs.aspect=1;obs.ms=desk::clockMs()-50;
 hand(0,.3f,7.5);
 auto cameraFrame=[&](float lift,bool visibleArc=true){
  Sleep(35);
  obs.ms=desk::clockMs()-10;
  auto& tip=obs.hands[0].p[8];
  float baseline=tip.y;
  tip.z=lift;
  if(visibleArc)tip.y+=lift*.625f;
  e.update(obs,false,false);m.dispatchFrame(desk::clockMs());
  tip.y=baseline;
 };
 for(int i=0;i<3;i++)cameraFrame(i==1?-.04f:0);
 assert(g.stage==desk::DeskGuide::Sweep&&m.tap.state==desk::IndexTap::Rest&&!m.pressId);
 auto oldY=obs.hands[0].p[8].y;
 for(float dy:{0.f,0.f,.075f,.15f,0.f}){
  obs.hands[0].p[8].y=oldY-dy;cameraFrame(0);
 }
 assert(g.probed>=5&&g.wouldSound==1&&!m.pressId&&m.sent.none()&&!m.tap.down()&&!m.sim.held);
 puts("PASS sweep observes a would-be tap without audio, trial, or live detector state");
 g.tick(100,m.trace);g.tick(20100,m.trace);
 for(int i=0;i<17;i++)cameraFrame(0);
 assert(m.tap.state==desk::IndexTap::Learn&&!m.sim.held);
 cameraFrame(-.04f,false);cameraFrame(-.04f,false);cameraFrame(0,false);
 assert(!m.pressId&&m.tap.rejected&&m.sent.none());
 for(int i=0;i<4;i++)cameraFrame(0);
 cameraFrame(-.04f);cameraFrame(0);assert(!m.pressId);
 cameraFrame(-.04f);cameraFrame(-.04f);
 assert(m.tap.stroke.armed&&m.tap.state==desk::IndexTap::Ready);
 // A slow, separately timestamped side view corroborates a marginal
 // landing. It may not generate a note or choose the primary pitch.
 m.dual=true;m.second.state=2;m.side.status=1;
 auto aux=obs;
 auto sideFrame=[&](int64_t time,float z){
  aux.ms=time;aux.hands[0].p[8].z=z;
  aux.hands[0].p[8].x=.20f;
  m.witness.update(aux,false,false);m.observeSideTap(time);
 };
 auto now=desk::clockMs();
 sideFrame(now-240,0);sideFrame(now-120,-.035f);sideFrame(now,0);
 assert(m.sideReturn.fresh(now)&&m.sent.none());
 cameraFrame(-.015f);assert(m.sent[60]&&m.sim.held&&m.pressId==1);
 assert(m.lastPaired&&m.sideReturn.evidence<0);
 assert(m.waitingForFrame(m.engine.now+m.timing.limit()));
 assert(!m.waitingForFrame(m.engine.now+m.timing.limit()+1));
 assert(m.rawIndexKey(m.engine.now+181)<0);
 desk::HandScan scan;
 auto single=obs;single.ms=1000;single.count=1;
 scan.observe(single);assert(scan.local(1070)&&!scan.local(1200));
 single.singleGraph=true;single.ms=1540;scan.observe(single);
 assert(!scan.local(1600));
 single.singleGraph=false;single.count=2;single.ms=1600;scan.observe(single);
 assert(!scan.local(1630));
 m.dual=false;m.second.state=0;m.side.status=0;
 cameraFrame(0);cameraFrame(0);assert(m.pressId==1);
 cameraFrame(-.04f);assert(!m.sim.held&&m.sent.none()&&g.correct[0]==1);
 cameraFrame(-.04f);cameraFrame(0);assert(m.sent[60]&&!m.lastPaired);
 obs.count=0;cameraFrame(0);assert(m.sent.none()&&!m.sim.held&&g.cancelled==1&&g.step==1);
 obs.count=1;cameraFrame(0);cameraFrame(0);assert(m.pressId==2);
 // After reacquisition, a full arc starts without a half-second rest.
 float contactY=obs.hands[0].p[8].y;
 auto arc=[&](float dy){obs.hands[0].p[8].y=contactY-dy;cameraFrame(0);};
 arc(0);arc(.075f);arc(.15f);arc(0);
 assert(m.tap.dynamic&&m.sent[60]&&m.sim.held&&m.pressId==3);
 arc(.075f);arc(.15f);
 assert(!m.sim.held&&m.sent.none());
 obs.hands[0].p[8].y=contactY;
 click(desk::TestStop);
 ifstream visionFile(m.tracePath);string vision((istreambuf_iterator<char>(visionFile)),{});
 assert(vision.find("\nSPACE ")==string::npos&&vision.find("\nVISION ")!=string::npos);
 assert(vision.find("\nCYCLE ")!=string::npos);
 assert(vision.find("\nSIDEPOSE ")!=string::npos&&vision.find("\nCONTACT ")!=string::npos);
 puts("PASS synchronized side support, single consumption, primary pitch and camera fallback");
 // Translate all landmarks together to each projected target. Only the
 // index moves in depth and a short visible arc. The camera alone must advance all 23 trials.
 click(desk::TestStart);assert(m.cameraTap());
 auto moveHand=[&](double u,double v){
  auto pt=m.plane.keyPoint(desk::Plane::Projection(m.plane),u,v);
  auto& pts=obs.hands[0].p;
  float dx=float(pt.x)-pts[8].x,dy=float(pt.y)-pts[8].y;
  for(auto& p:pts){p.x+=dx;p.y+=dy;}
 };
 cameraFrame(0);g.tick(100,m.trace);g.tick(20100,m.trace);
 for(int j=0;j<17;j++)cameraFrame(0);
 for(int i=0;i<23;i++){
  const int keys[]={60,61,62,61,60};
  int key=i>=10&&i<20?keys[i%5]:60;
  moveHand(key==61?8:key==62?8.5:7.5,key==61?.2:.8);
  cameraFrame(0);cameraFrame(0);
  cameraFrame(-.04f);cameraFrame(-.04f);cameraFrame(-.04f);
  cameraFrame(0);assert(m.sim.held&&m.sent[key]);
  if(i>=20){
   moveHand(8.5,.8);cameraFrame(0);moveHand(9.5,.8);cameraFrame(0);
   assert(m.sent[60]&&m.sent.count()==1);
  }
  cameraFrame(-.04f);assert(!m.sim.held&&m.sent.none());
 }
 assert(g.complete&&g.on==23&&g.off==23&&g.attempts==23&&g.slides==3);
 assert(g.correct[0]==10&&g.correct[1]==10&&!g.cancelled);
 click(desk::TestClose);click(desk::SimFirst+glove::Simulator::Manual);
 assert(m.directMode()&&!m.cameraTap());
 for(float sign:{-1.f,1.f}){
  desk::IndexTap tap;int64_t ms=0;
  auto feed=[&](float value,int key=60){tap.sample({sign*value,0},key,ms+=40);};
  for(int i=0;i<18;i++)feed(.005f*(i%2));
  feed(.2f);feed(.25f);feed(0,-1);assert(!tap.down());
  feed(.2f);feed(.2f);feed(0);assert(tap.down());
  feed(0,64);assert(tap.stroke.down==60);
  feed(.2f);assert(!tap.down());feed(.2f);ms+=200;feed(0);assert(!tap.down());
 }
 puts("PASS camera-only onset, hold, lift, loss, both directions, no SPACE, guide accounting and source switch");
 // Exercise the real WM_COMMAND route, including IDs added after Skip.
 camera.deviceName=L"Test_Main";m.second.deviceName=L"Test_Aux";
 m.dual=true;m.second.state=2;m.side.status=1;m.live.status=1;
 fs::create_directories(root);
 click(desk::PlaneEdit);assert(m.editing);
 click(desk::PlaneFit);assert(m.fitStatus==-1);
 click(desk::SurfaceFit);assert(m.surface.step==0);
 for(Camera* cam:{&camera,&m.second}){
  cam->w=320;cam->h=240;cam->pixels.assign(320*240*4,100);cam->dirty=true;
 }
 m.renderPage();
 assert(camera.tex&&m.second.tex&&camera.tex!=m.second.tex);
 assert(!camera.dirty&&!m.second.dirty&&m.px+m.pwImage<932);
 assert(glGetError()==GL_NO_ERROR);
 puts("PASS simultaneous calibration previews with independent textures");
 desk::Plane src;
 for(int i=0;i<5;++i){
  auto x=i==4?desk::Plane::Projection(src).project(7,.5):src.p[i];
  auto now=desk::clockMs();
  for(int j=4;j>=0;--j){
   m.surface.push(false,now-120*j,x);m.surface.push(true,now-120*j,x);
  }
  space(true);space(false);
  assert(i==4?m.surface.ready:m.surface.step==i+1);
 }
 click(desk::PlaneSave);assert(!m.editing&&m.surface.ready);
 m.surface={};m.profile.clear();m.loadPlane();m.restoreSurface();
 assert(m.surface.ready&&m.surfaceState(desk::clockMs())==3);
 m.second.deviceName=L"Other";m.surface={};m.restorePending=true;m.restoreSurface();
 assert(!m.surface.ready);
 puts("PASS click both fit buttons, collect, save, restore and reject wrong camera");
 m.front=true;m.playerView=false;
 for(int view=0;view<2;view++){
  auto& src=view?m.side:m.live;src.status=1;
  auto& e=view?m.witness:m.engine;
  SendMessage(host,WM_KEYDOWN,view?VK_F9:VK_F8,0);
  assert(m.annotate==view&&src.capture);
  e.visible=1;e.now=desk::clockMs();auto& hand=e.palms[0];
  hand.seen=e.now;hand.tips[1].x=.4f;hand.tips[1].y=.6f;
  src.snapshotAt=e.now;src.sw=320;src.sh=240;src.snapshot.assign(320*240*4,80);
  m.trackCursor(e,view);
  assert(!m.frozen.empty()&&!src.capture);
  m.renderPage();assert(m.fwView>0&&glGetError()==GL_NO_ERROR);
  SendMessage(host,WM_KEYDOWN,VK_ESCAPE,0);
  assert(m.frozen.empty()&&m.annotate<0);
 }
 puts("PASS independent F8/F9 frozen annotation and cancel");
 auto weights=root/"DeskHands"/"position.txt";
 auto old=m.posModel;
 ofstream(weights)<<"1 2";m.nextModel=0;m.refreshPosition(false);assert(old==m.posModel);
 ofstream(weights)<<"1 2 3 4 5 6";
 m.sim.held=true;m.nextModel=0;m.refreshPosition(false);assert(old==m.posModel);
 m.sim.held=false;m.editing=true;m.refreshPosition(false);assert(old==m.posModel);
 m.editing=false;m.refreshPosition(false);assert(m.posModel[5]==6);
 for(int i=0;i<5;i++){
  auto& src=m.live;src.snapshotAt=10000+2000*i;src.sw=320;src.sh=240;
  src.snapshot.assign(320*240*4,40+i);
  desk::FrontTrack item;item.accepted=false;
  m.candidate(item,0,src.snapshotAt-1);assert(!src.snapshot.empty());
  m.candidate(item,0,src.snapshotAt);
 }
 assert(m.reviews.size()==3);
 SendMessage(host,WM_SYSKEYDOWN,VK_F10,0);
 assert(m.annotate==0&&m.frozen.front()==42&&m.reviews.size()==2);
 m.renderPage();assert(glGetError()==GL_NO_ERROR);
 SendMessage(host,WM_KEYDOWN,VK_ESCAPE,0);
 assert(m.annotate==-1&&m.frozen.empty());
 puts("PASS model validation and defer, candidate identity, capacity, F10 review and cancel");
 m.second.state=0;
 m.active=false;camera.state=0;
 puts("PASS Win32 short tap, PCM, repeat, lock, no hand, loss, focus, stale, same-key retrigger");
}
