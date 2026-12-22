#include "GloveSim.h"
#include <cassert>
#include <iostream>
using namespace glove;
int main(){
 Frame f{};
 assert(decode("R2,0,4294967295,16383,1\r",f));
 for(auto s:{"R1,0,10,2,1","R2,0,1,-1,1","R2,0,1,16384,1","R2,0,1,2,2","R2,1,4,4,1,","R2,,1,1,1"})assert(!decode(s,f));
 Stream stream;int lines=0;
 auto cb=[&](bool ok,Frame frame){assert(ok==(lines!=1));if(ok)assert(frame.raw==123);lines++;};
 std::string s="R2,0,1,123,1\r\n"+std::string(70,'1')+"\nR2,1,11,123,1\n";
 for(char c:s)stream.feed(&c,1,cb);
 assert(lines==3);
 for(int direction:{-1,1}){
  Gate g;uint32_t seq=0,ms=0;
  auto send=[&](int value,int key=60,bool ok=true){
   ms+=10;g.input({seq++,ms,unsigned((16300+direction*value+16384)%16384),unsigned(ok)},ms,key);
  };
  g.mark(1,0);for(int i=0;i<240;i++)send(0);
  g.mark(2,ms);for(int i=0;i<240;i++)send(1000);
  assert(g.ready());
  send(1000);send(1000);assert(g.down<0);
  for(int i=0;i<10;i++){
   send(0);send(810);assert(g.down<0);
   send(900);assert(g.down==60);
   send(700,62);send(810,62);assert(g.down==60);
   send(600);assert(g.down<0);
  }
  assert(g.hits==10);
  send(850,-1);send(900,-1);send(900);send(900);assert(g.down<0);
  send(0);send(900);send(900);assert(g.down==60);
  g.check(ms+151,60);assert(g.down<0&&!g.valid);
  send(0);send(900);send(900);send(900,60,false);assert(g.down<0);
  send(0);send(900);send(900);g.check(ms,-1);assert(g.down<0);
  send(0);send(900);seq--;send(900);assert(g.down<0);
 }
 Simulator sim;
 Gate gate;
 int expected[]={10,50,0,10,10,0,0};
 for(int mode=0;mode<7;++mode){
  sim.select(gate,mode);
  for(int t=0;t<10000;t+=17)sim.tick(gate,t,62);
  assert(gate.hits==expected[mode]&&!gate.errors);
  for(int t=10000;t<12000;t+=17)sim.tick(gate,t,-1);
  assert(gate.hits==expected[mode]&&gate.down<0);
 }
 gate.threshold=70;sim.select(gate,Simulator::Light);
 for(int t=0;t<1000;t+=10)sim.tick(gate,t,60);
 assert(gate.hits==1);
 sim.select(gate,Simulator::Manual);
 sim.tick(gate,0,61);sim.held=true;sim.tick(gate,30,61);
 assert(gate.down==61);
 sim.tick(gate,60,72);assert(gate.down==61);
 sim.held=false;sim.tick(gate,90,72);assert(gate.down<0);
 std::cout<<"PASS simulator 7 loops, no tracking, light threshold and manual hold/release"<<std::endl;
 std::cout<<"PASS R2 parser, split frames, wrap, reverse, calibration, 10 taps, lock, release, loss and faults\n";
}
