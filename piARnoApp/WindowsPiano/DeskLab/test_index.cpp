#include "../DeskIndexTap.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <cassert>
using namespace desk;
// Replay in arrival order. No future side samples, ON labels, or previous
// gesture decisions enter the detector. Raw/selected pitch is the recorded
// tracker output, which may itself have been influenced by a held note.
static bool replay(const char* path,bool dual){
 std::ifstream f(path);
 if(!f){std::cerr<<"cannot open "<<path<<"\n";return false;}
 std::string line,tag;
 IndexTap tap;
 HoldClock timing;
 int timeouts=0,predictions=0;
 SideReturn side;
 bool clipped=false,any=false;
 int slot=-1,raw=-1,key=-1,pending=-1,nHands=0;
 int64_t stamp=-1,start=-1,lift=-1,sideStamp=-1,sidePose=-1;
 IndexPose pose;
 float sideY=-1;
 int frames=0,hits=0,paired=0,cycles=0,c4=0,reference=0,blocked=0;
 auto summary=[&](){
  if(frames)std::cout<<"segment "<<start<<" frames="<<frames<<" logged="<<reference<<" hits="<<hits
    <<" C4="<<c4<<" cycles="<<cycles<<" timeouts="<<timeouts<<" predicted="<<predictions<<" blocked="<<blocked<<" paired="<<paired<<"\n";
  timing={};timeouts=predictions=0;blocked=reference=paired=c4=cycles=hits=frames=0;start=-1;
 };
 std::cout<<path<<(dual?" dual":" primary")<<"\n";
 while(std::getline(f,line)){
  std::istringstream row(line);
  int64_t ms;
  if(!(row>>tag>>ms))continue;
  if(tag=="RESET"||tag=="PAUSE"){
   summary();tap.reset();side.reset();slot=-1;lift=stamp=sideStamp=sidePose=-1;continue;
  }
  if(tag=="F"){
   int age;if(row>>age)timing.observe(ms,ms+age);
  }else if(tag=="R2S"){
   int ready,visible;float x;
   if(row>>ready>>visible>>x>>sideY)sideStamp=ms;
  }else if(tag=="SIDEPOSE"&&dual){
   IndexPose p;int id;
   if(row>>id>>p.y>>p.z){
    side.observe(p,id,ms,sideStamp==ms?sideY:-1);sidePose=ms;
   }
  }else if(tag=="S"&&sidePose!=ms){
   side.reset();
  }else if(tag=="INDEX"){
   int s,follow;std::string state;
   if(!(row>>nHands>>s>>follow>>state))continue;
   if(slot>=0&&s>=0&&slot!=s){tap.reset();side.reset();}
   clipped=state=="TIP_OUT"&&nHands==1;
   slot=s;
  }else if(tag=="KEY"){
   if(row>>raw>>key>>pending)stamp=ms;
  }else if(tag=="LIFT"&&stamp==ms){
   if(row>>pose.y>>pose.z)lift=ms;
  }else if(tag=="R2P"&&stamp==ms){
   int ready,seen;float x,y;
   if(lift!=ms||!(row>>ready>>seen>>x>>y)||!seen){
    if(clipped)tap.missTip(ms);else tap.interrupt();
    side.reset();continue;
   }
   any=true;
   if(!frames++)start=ms;
   bool held=tap.down();
   tap.frame(pose,pending>=0&&raw==pending?raw:key,ms,x,y,dual&&nHands==1&&side.fresh(ms));
   if(tap.rejected){++blocked;std::cout<<"blocked "<<ms<<"\n";}
   if(!held&&tap.down()){
    predictions+=tap.motion.forecast;
    std::cout<<"on "<<ms<<" "<<tap.stroke.down<<(tap.dynamic?" arc":" short+depth")<<(tap.paired?" paired":"")<<"\n";
    ++hits;c4+=tap.stroke.down==60;cycles+=tap.dynamic;paired+=tap.paired;
    side.evidence=-1;
   }
   // The live dispatch calls play() after updateTap. Losing the projected
   // key while sounding cancels the stroke before the next observation.
   if(tap.down()&&raw<0){tap.interrupt();side.reset();}
  }else if(tag=="SIM"&&tap.down()&&ms-stamp>timing.limit()){
   ++timeouts;
   // The UI also calls play() between frames. Use the recorded clock
   // only, never the previous key, VISION events or stroke counters.
   tap.interrupt();side.reset();
  }else if(tag=="ON")++reference;
 }
 summary();
 return any&&f.eof();
}
static void regression(){
 IndexTap tap;
 int64_t t=0;
 auto frame=[&](float y,int note=60,float z=0,bool side=false){
  tap.sample({y,z},note,t+=50,side);
 };
 auto rest=[&](int key){
  for(int i=0;i<15;++i)frame((i%3-1)*.006f,key);
  assert(tap.state==IndexTap::Learn&&!tap.down());
 };
 rest(59);
 // Moving from B3 to C4 during calibration cannot teach a sideways lift.
 frame(0,59,.12f);frame(0,60,.16f);frame(0,60,.20f);
 assert(!tap.confirmed&&!tap.stroke.armed&&!tap.down());
 rest(60);
 frame(-.35f,-1);frame(-.4f,-1);frame(-.45f,-1);
 assert(tap.stroke.armed&&!tap.confirmed);
 frame(-.05f);
 assert(tap.down()&&tap.confirmed&&tap.stroke.down==60);
 for(int i=0;i<7;++i)frame(0,64);
 assert(tap.stroke.down==60);
 frame(-.4f);assert(!tap.down());
 frame(-.4f);
 for(int i=0;i<24;++i)frame(-.4f);
 // A slow, continuous drift back to rest is not an impact.
 for(int i=39;i>=0;--i){frame(-.01f*i);assert(!tap.down());}
 // Stationary posture change should replace a stale reference, not fire.
 for(int i=0;i<16;++i){frame(0,60,.36f);assert(!tap.down());}
 assert(tap.state==IndexTap::Learn);
 frame(.20f,60,.36f);frame(.20f,60,.36f);frame(0,60,.36f);
 assert(tap.down());
 tap.reset();rest(60);
 frame(.2f);frame(.2f);
 frame(.059f);assert(!tap.down());
 frame(.062f);assert(tap.down()); // local minimum between samples
 tap.reset();rest(60);
 frame(.20f);frame(.20f);
 auto solo=tap;
 SideReturn side;
 side.observe({0,0},0,t-220);
 side.observe({.2f,0},0,t-100);
 side.observe({.01f,0},0,t+20);
 assert(side.fresh(t+50)&&!side.fresh(t+121));
 frame(.082f,60,0,side.fresh(t+50));
 solo.sample({.082f,0},60,t,false);
 assert(tap.down()&&tap.paired&&!solo.down());
 solo.sample({0,0},60,t+50,false);
 assert(solo.down()&&!solo.paired);
 side.observe({0,0},1,t+70);
 assert(!side.fresh(t+70));
 side.observe({.2f,0},1,t+160);
 side.observe({0,0},1,t+600);
 assert(!side.fresh(t+600));
 tap.reset();rest(60);
 for(int i=0;i<12;++i){frame(0,60,0,true);assert(!tap.down());}
 std::cout<<"PASS cross-key calibration, return, drift, posture, rebound, dual evidence, stale and solo\n";
}
static void motionRegression(){
 IndexTap tap;
 int64_t ms=0;
 int hits=0;
 auto feed=[&](float y,float reach,int key=60,float x=.45f,bool witness=false,float z=0){
  bool held=tap.down();
  tap.frame({reach,z},key,ms+=45,x,y,witness);
  if(!held&&tap.down())++hits;
 };
 feed(.60f,.75f);feed(.60f,.85f);
 for(int i=0;i<10;++i){
  feed(.54f,.50f);feed(.42f,.20f,-1);feed(.46f,.28f,-1);
  assert(tap.motion.raised&&!tap.down());
  feed(.60f,.8f);
  assert(tap.down()&&tap.dynamic&&tap.stroke.down==60&&hits==i+1);
  feed(.60f,.76f);
 }
 feed(.60f,.78f,62,.51f);
 assert(tap.stroke.down==60);
 tap.interrupt();assert(!tap.down());
 for(int i=0;i<30;++i)feed(.61f,.8f,60+i/3,.2f+i*.012f);
 for(int i=0;i<4;++i){
  feed(.60f,.8f);feed(.60f,.8f);
  feed(.40f,.8f,-1);feed(.40f,.8f,-1);feed(.60f,.8f); // wrist
  feed(.40f,.25f,-1);feed(.60f,.8f); // one bad frame
 }
 assert(hits==10);
 tap.reset();feed(.6f,.5f);feed(.6f,.5f);
 feed(.50f,.5f,-1,.45f,false,-.2f);feed(.42f,.5f,-1,.45f,false,-.3f);
 feed(.60f,.5f);assert(tap.down()&&hits==11);
 tap.reset();feed(.60f,.8f);feed(.60f,.8f);
 feed(.54f,.5f);feed(.46f,.3f,-1);
 tap.missTip(ms+=40);feed(.45f,.25f,-1);feed(.60f,.8f);
 assert(tap.down()&&hits==12);
 tap.missTip(ms+=40);assert(!tap.down());
 tap.reset();feed(.6f,.8f);feed(.6f,.8f);
 feed(.54f,.5f);feed(.46f,.3f,-1);
 tap.missTip(ms+=40);tap.missTip(ms+=40);feed(.6f,.8f);
 assert(!tap.down()&&hits==12);
 SideReturn side;
 side.observe({.2f,0},1,ms-120,.42f);
 side.observe({.7f,0},1,ms,.62f);
 assert(side.fresh(ms)&&!side.fresh(ms+101));
 tap.reset();feed(.60f,.8f);feed(.6f,.8f);
 feed(.56f,.55f);feed(.54f,.4f);
 auto solo=tap;
 feed(.575f,.70f,60,.45f,true);
 solo.frame({.70f,0},60,ms,.45f,.575f,false);
 assert(tap.down()&&tap.paired&&!solo.down());
 tap.reset();feed(.60f,.80f);feed(.60f,.80f);
 feed(.51f,.55f);feed(.40f,.3f);feed(.46f,.42f);feed(.55f,.73f);
 assert(tap.motion.forecast&&tap.down()&&tap.stroke.down==60);
 int predictedHits=hits;feed(.60f,.8f);assert(hits==predictedHits);
 ShortArc path;
 for(int i=0;i<5;++i)assert(!path.observe(.4f,.6f,60,ms+=40));
 path.observe(.45f,.57f,60,ms+=40);path.observe(.46f,.56f,60,ms+=40);
 assert(!path.observe(.4f,.6f,60,ms+=40));
 path.observe(.4f,.58f,60,ms+=40);path.observe(.4f,.58f,60,ms+=40);
 assert(path.observe(.4f,.6f,60,ms+=40));
 tap.reset();
 for(int i=0;i<18;++i)feed(.60f,.7f);
 feed(.6f,.7f,60,.45f,false,-.25f);feed(.6f,.7f,60,.45f,false,-.25f);
 feed(.6f,.7f,60,.45f,true);assert(tap.rejected&&!tap.down());
 tap.reset();
 feed(.6f,.8f);feed(.6f,.8f);feed(.54f,.45f);feed(.51f,.35f,60,.53f);
 feed(.60f,.8f);assert(!tap.down()); // out and back, zero net X
 std::cout<<"PASS ten uncalibrated arcs, pitch lock, wrist, spike, Z return, clipping and dual landing\n";
}
int main(int argc,char** argv){
 HoldClock timing;
 for(int i=0;i<20;i++)timing.observe(i*90,i*90+110);
 assert(timing.limit()>220&&timing.limit()<=330);
 for(int i=20;i<60;i++)timing.observe(1800+(i-20)*33,1840+(i-20)*33);
 assert(timing.limit()==180);
 for(int test=0;test<5;++test){
  IndexTap tap;tap.motion.last=100;tap.last=100;
  tap.motion.prev={.5f,.5f,{}};tap.candidate={60,100,.5f,.5f,1.f,test!=3};
  int raw=test==3?62:60;
  tap.fusedFrame({},raw,raw,140,test==3?.54f:.5f,.5f,false,true,test!=1,
   test==2?50:110,test==4);
  assert(tap.down()==(test==0));
 }
 std::cout<<"PASS verified return, missing/stale pair, horizontal glide and hover\n";
 motionRegression();
 regression();
 for(int i=1;i<argc;++i)if(!replay(argv[i],false)||!replay(argv[i],true))return 1;
}
