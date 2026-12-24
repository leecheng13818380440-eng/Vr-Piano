#pragma once
#include "DeskPlane.h"
#include <deque>

namespace desk {
// Four corresponding desk contacts define the mapping between two cameras.
// The residual is in white-key widths. It is not a metric Z measurement.
struct DeskSurface {
 using XY=Plane::XY;
 struct Sample {int64_t t;XY p;};
 std::deque<Sample> main,side;
 Plane a,b;
 bool ready=false,hover=false;
 int step=-1;
 int64_t checked=-1,confirmed=-1;
 double residual=-1;
 int high=0;
 static double distance(XY x,XY y){return std::hypot(x.x-y.x,x.y-y.y);}
 void flush(){
  main.clear();side.clear();checked=confirmed=-1;hover=false;high=0;residual=-1;
 }
 void begin(bool flipped){flush();ready=false;step=0;a.playerAbove=flipped;}
 int corner()const{return a.playerAbove?step:3-step;}
 void push(bool aux,int64_t t,XY p){
  auto& q=aux?side:main;
  if(!(p.x>0&&p.y>0&&p.x<1&&p.y<1)){flush();return;}
  if(!q.empty()&&t<=q.back().t)return;
  q.push_back({t,p});
  while(t-q.front().t>550)q.pop_front();
 }
 static bool stable(const std::deque<Sample>& q,int64_t now,XY& p){
  if(q.size()<3||now-q.back().t>270||q.back().t-q.front().t<230)return false;
  p={};
  for(auto s:q){p.x+=s.p.x/q.size();p.y+=s.p.y/q.size();}
  for(auto s:q)if(distance(s.p,p)>.022)return false;
  return true;
 }
 double error(XY x,XY y)const{
  auto u=Plane::Projection(a).inverse(x),v=Plane::Projection(b).inverse(y);
  if(u.x<-.5||u.x>14.5||u.y<-.1||u.y>1.1)return -1;
  return std::hypot(u.x-v.x,4*(u.y-v.y));
 }
 // Return 0 if still moving, -1 for invalid geometry, 1 for accepted.
 int capture(int64_t now){
  XY x,y;
  if(step<0||!stable(main,now,x)||!stable(side,now,y)||
     std::abs(main.back().t-side.back().t)>210)return 0;
  flush();
  if(step<4){
   a.p[corner()]=x;b.p[corner()]=y;
   if(++step<4)return 1;
   if(a.valid()&&b.valid()&&a.p[0].x<a.p[1].x&&a.p[0].y<a.p[3].y)return 1;
  }else{
   auto u=Plane::Projection(a).inverse(x);
   double e=error(x,y);
   if(std::abs(u.x-7)<2.5&&std::abs(u.y-.5)<.28&&e>=0&&e<.5){
    ready=true;step=-1;return 1;
   }
  }
  step=0;return -1;
 }
 // Never wait for a second frame. Compare against the closest historical
 // main sample, not the current fingertip during a rapid move.
 void check(int64_t now){
  if(!ready||main.empty()||side.empty())return;
  auto s=side.back();
  if(s.t==checked||now-s.t>230)return;
  Sample m=main.back();
  for(auto q:main)if(std::abs(q.t-s.t)<std::abs(m.t-s.t))m=q;
  if(std::abs(m.t-s.t)>45)return;
  if(s.t-checked>320)high=0;
  checked=s.t;residual=error(m.p,s.p);
  if(residual>.75)++high;else high=0;
  hover=high>=2;
  if(hover)confirmed=m.t;
 }
 bool above(int64_t now)const{
  if(!ready||!hover||now-confirmed>230||main.empty())return false;
  for(auto q:main)if(q.t>=confirmed&&distance(q.p,main.back().p)>.018)return false;
  return true;
 }
};
}
