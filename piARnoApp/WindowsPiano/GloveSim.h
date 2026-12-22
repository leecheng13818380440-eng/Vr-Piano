#pragma once
#include "GloveInput.h"
#include <array>
namespace glove {
struct Simulator {
 enum Pattern {Normal,Fast,Light,Heavy,Air,Wrist,Jitter,Manual,CameraTap};
 bool enabled=false,held=false;
 int pattern=Normal,position=0,cursor=0;
 int64_t next=-1;
 uint32_t seq=0;
 std::array<int,200> history{};
 void reset(){
  next=-1;held=false;position=cursor=0;history.fill(0);
 }
 void select(Gate& g,int choice){
  reset();pattern=choice;enabled=true;
  int threshold=g.threshold;
  g=Gate{};g.threshold=threshold;g.up=2000;g.touch=3000;
 }
 int sample(){
  if(pattern==Manual)return held?100:0;
  int period=pattern==Fast?20:100;
  int k=position++%period;
  position%=200;
  if(pattern==Jitter)return 16+(k*37%21);
  if(pattern==Wrist)return 10+std::min(k,100-k)/2;
  int peak=pattern==Light?74:pattern==Air?93:100;
  int edge=pattern==Fast?3:pattern==Heavy?2:8;
  int width=pattern==Fast?6:pattern==Heavy?28:14;
  k-=period/4;
  int ramp=std::clamp(std::min(k,2*edge+width-k),0,edge);
  return peak*ramp/edge;
 }
 void tick(Gate& g,int64_t now,int key){
  if(next<0||now-next>150){g.reset();next=now;}
  while(next<=now){
   Frame f{seq++,uint32_t(next),unsigned(2000+10*sample()),1};
   g.input(f,next,key);
   history[cursor]=g.level;cursor=(cursor+1)%200;
   next+=10;
  }
  g.check(now,key);
 }
};
}
