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
 m.active=false;camera.state=0;
 puts("PASS Win32 short tap, PCM, repeat, lock, no hand, loss, focus, stale, same-key retrigger");
}
