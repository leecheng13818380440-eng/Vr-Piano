// Offline, no camera or audio. Pass a prior taps-*.log to replay primary
// observations without using old lift decisions, note events, or prompts.
#include "../DeskIndexTap.h"
#include <iostream>
#include <sstream>
#include <fstream>
#include <cassert>
using namespace desk;
static void replay(const char* path){
 std::ifstream f(path);
 assert(f);
 std::string line,tag;
 IndexTap tap;
 int slot=-1,raw=-1,key=-1,pending=-1;
 int64_t stamp=-1,start=-1;
 int frames=0,hits=0;
 auto summary=[&](){
  if(frames)std::cout<<"segment "<<start<<" frames="<<frames<<" hits="<<hits<<"\n";
  hits=frames=0;start=-1;
 };
 while(std::getline(f,line)){
  std::istringstream row(line);
  if(!(row>>tag))continue;
  if(tag=="RESET"||tag=="PAUSE"){summary();tap.reset();slot=-1;continue;}
  int64_t ms;
  if(!(row>>ms))continue;
  if(tag=="INDEX"){
   int hands,s,follow;std::string state;
   if(!(row>>hands>>s>>follow>>state))continue;
   if(slot>=0&&s>=0&&slot!=s)tap.reset();
   if(state!="OK"&&state!="OUTSIDE")tap.interrupt();
   slot=s;
  }else if(tag=="KEY"){
   if(row>>raw>>key>>pending)stamp=ms;
  }else if(tag=="LIFT"&&stamp==ms){
   IndexPose p;
   if(!(row>>p.y>>p.z))continue;
   if(!frames++)start=ms;
   bool held=tap.down();
   tap.sample(p,pending>=0&&raw==pending?raw:key,ms);
   if(!held&&tap.down()){
    std::cout<<"on "<<ms<<" "<<tap.stroke.down<<"\n";++hits;
   }
  }
 }
 summary();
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
int main(int argc,char** argv){
 regression();
 if(argc>1)replay(argv[1]);
}
