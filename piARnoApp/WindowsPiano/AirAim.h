#pragma once
#include "DeskKeys.h"
#include <deque>
namespace desk {
// Coordinates are local to each camera. Compare movement magnitudes only,
// never average uncalibrated positions across cameras.
struct AirAim {
 enum {Predict=1, Bones=2, Stereo=4, Lock=8, All=15};
 struct Pose {
  int64_t t=-1;
  double palm=0,tip=0,q=0;
  static Pose read(int64_t t,const Hand& h,double confidence){
   auto& p=h.p;
   double scale=std::hypot(p[5].x-p[17].x,p[5].y-p[17].y);
   if(scale<.025||p[8].x<=0||p[8].x>=1)return {};
   return {t,(p[5].x*2+p[9].x+p[13].x)*4.375,p[8].x*17.5,confidence};
  }
 };
 struct Kalman {
  double x=0,v=0,a=.04,b=0,c=9;
  void step(double z,double dt,double q){
   if(dt<=0){*this={};x=z;return;}
   x+=dt*v;
   a+=dt*(2*b+dt*c)+.001;b+=dt*c;c+=dt*36;
   double s=a+.012/std::max(.2,q),kx=a/s,kv=b/s;
   v+=kv*(z-x);x+=kx*(z-x);
   c-=kv*b;b*=1-kx;a*=1-kx;
  }
 } filter;
 struct Sample {Pose main,side;double x,y;int key;};
 std::deque<Sample> samples;
 struct Latch {int key=-1,prior=-1;int64_t until=-1;};
 std::array<Latch,16> latch{};
 int paired=0;
 double predicted=0,movement=0;
 void reset(){samples.clear();filter={};latch={};paired=0;}
 void step(Pose p,Pose s,double x,double y,int key,bool held){
  paired=0;movement=0;
  if(held||p.t<0||key<0){reset();return;}
  if(!samples.empty()&&(p.t<=samples.back().main.t||p.t-samples.back().main.t>100))reset();
  if(s.t<0||s.t>p.t||p.t-s.t>50||s.q<.55)s={};
  while(!samples.empty()&&p.t-samples.front().main.t>180)samples.pop_front();
  filter.step(x,samples.empty()?0:(p.t-samples.back().main.t)*.001,p.q);
  predicted=filter.x+.025*filter.v;
  samples.push_back({p,s,x,y,key});
 }
 int choose(int current,int mask=All){
  if(!(mask&Lock)||samples.empty())return current;
  // Decide once per boundary crossing. Re-evaluating the same transition
  // on each frame can create an artificial A-B-A during a steady sweep.
  auto& state=latch[mask&15];
  auto& sample=samples.back();
  if(state.key!=current){
   int k=propose(current,mask);
   state={current,k,sample.main.t+120};
  }
  return sample.main.t<=state.until?state.prior:current;
 }
 int propose(int current,int mask){
  if(samples.size()<4)return current;
  auto& now=samples.back();
  if(now.key!=current||now.main.q<.5)return current;
  auto it=samples.rbegin();
  while(it!=samples.rend()&&it->key==current)++it;
  if(it==samples.rend()||now.main.t-it->main.t>100)return current;
  int prior=it->key;
  auto end=it;
  int count=0;
  while(it!=samples.rend()&&it->key==prior){++count;++it;}
  auto& start=*std::prev(it);
  if(count<3||end->main.t-start.main.t<65||std::abs(prior-current)>2)return current;
  // Limit corrections to a seam. A deep, deliberate crossing wins.
  // A flat lateral sweep has no pointing-depth evidence for a click slip.
  if(std::abs(now.y-start.y)<.10||std::abs(now.x-end->x)>.75||
     std::abs(now.y-end->y)>.50)return current;
  double seam=std::abs(now.x-std::round(now.x));
  if(seam>.28&&std::abs(now.y-.59)>.13)return current;
  if((mask&Predict)&&std::abs(predicted-start.x)>.72)return current;
  if(mask&Bones){
   movement=std::abs(now.main.palm-start.main.palm);
   if(std::abs(now.main.tip-start.main.tip)>1.)return current;
   if((mask&Stereo)&&start.side.t>=0&&now.side.t>start.side.t){
    paired=1;
    double w=std::min(start.side.q,now.side.q)/(now.main.q+std::min(start.side.q,now.side.q));
    double other=std::abs(now.side.palm-start.side.palm);
    if(std::abs(other-movement)>.55)return current;
    movement+=w*(other-movement);
   }
   if(movement>.48)return current;
  }
  return prior;
 }
};
}
