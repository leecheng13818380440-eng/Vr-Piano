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
 m.active=false;camera.state=0;
 puts("PASS Win32 short tap, PCM, repeat, lock, no hand, loss, focus, stale, same-key retrigger");
}
