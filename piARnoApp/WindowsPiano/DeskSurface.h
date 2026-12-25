#pragma once
#include "DeskPlane.h"
#include <deque>

namespace desk {
// Front preview only. Reject isolated excursions, but follow consecutive
// motion without waiting for a long averaging window. Never infer a touch.
struct FrontCursor {
 using XY=Plane::XY;
 XY pos{},last{};
 int64_t stamp=-1,trusted=-1;
 bool visible(int64_t now)const{return trusted>=0&&now>=trusted&&now-trusted<=160;}
 bool suspect=false;
 XY update(int64_t t,XY p){
  auto dist=[](XY a,XY b){return std::hypot(a.x-b.x,.65*(a.y-b.y));};
  auto dt=t-stamp;
  if(stamp<0||dt>200||dt<=0){
   stamp=trusted=t;last=pos=p;suspect=false;return pos;
  }
  stamp=t;
  double d=dist(p,pos);
  double alignment=(p.x-pos.x)*(last.x-pos.x)+.4225*(p.y-pos.y)*(last.y-pos.y);
  bool consistent=alignment>.55*d*dist(last,pos)&&dist(last,pos)>.014&&dist(last,p)<.85*d;
  suspect=d>.038&&!consistent;
  last=p;
  if(!suspect){
   double fast=consistent?std::clamp((d-.008)/.035,0.,1.):0;
   double alpha=1-std::exp(-dt/(145.-130.*fast));
   trusted=t;
   // Bound catch-up after a rejected sample, including a sustained fast move.
   alpha=std::min(alpha,std::clamp(.00165*dt,.025,.105)/std::max(d,1e-8));
   pos.x+=alpha*(p.x-pos.x);pos.y+=alpha*(p.y-pos.y);
  }
  return pos;
 }
};
// Absolute pointing within the on-screen keyboard. Coordinates are measured
// in white-key widths and fractions of key height, independent of desk fit.
struct PianoPointer {
 Plane::XY pos{};
 int key=-1,pending=-1;
 int64_t stamp=-1;
 void update(int64_t t,Plane::XY p,bool reverse,bool locked){
  if(t<=stamp)return;
  if(stamp>=0&&t-stamp>160)*this={};
  stamp=t;
  if(locked&&key>=0)return;
  double v=std::clamp((p.y-.34)/.50,.04,.96);
  Plane::XY q{std::clamp((p.x-.10)*17.5,.04,13.96),reverse?v:1-v};
  int next=locate(float(q.x),q.y<Plane::depth);
  if(key>=0&&next!=key){
   // Hold both pointer and pitch on the first crossing of a seam.
   if(next!=pending){pending=next;return;}
  }
  pending=-1;key=next;pos=q;
 }
};
// Four corresponding desk contacts define the mapping between two cameras.
// The residual is in white-key widths. It is not a metric Z measurement.
struct DeskSurface {
 using XY=Plane::XY;
 struct Sample {int64_t t;XY p;};
 std::deque<Sample> main,side;
 Plane a,b;
 bool ready=false,hover=false,robust=false;
 int step=-1;
 int64_t checked=-1,confirmed=-1;
 double residual=-1;
 bool interpolated=false;
 // Dimensionless parallax proxy. Propagate only short, mostly vertical
 // movements from the most recent anchor, never across lost tracking.
 double height(int64_t now)const{
  if(main.empty()||paired<0||residual<0||now-paired>180)return -1;
  auto pr=Plane::Projection(a);
  auto u=pr.inverse(anchor),v=pr.inverse(main.back().p);
  if(std::abs(u.x-v.x)>.7||v.y<-.4||v.y>1.4)return -1;
  double rise=(a.playerAbove?1:-1)*(u.y-v.y)*4;
  return std::max(0.,residual+rise);
 }
 bool nearLanding(int64_t t)const{
  double h=height(t);
  return h>=0&&h<.48&&residual<.5&&std::abs(t-checked)<=100&&
    std::abs(checked-paired)<=25&&distance(anchor,main.back().p)<.048;
 }
 int high=0;
 // Residual offsets in normalized keyboard coordinates, learned only
 // from low-disparity stationary pairs after a confirmed landing.
 struct Zone {XY bias{};int samples=0;};
 std::array<Zone,3> zones{};
 int64_t landing=-1,paired=-1;
 XY anchor{},delta{};
 double weight=0;
 void landed(int64_t t){landing=t;}
 XY bias(double u)const{
  double k=std::clamp((u-1)/6.,0.,2.);
  int i=k>=1?1:0;
  auto l=zones[i].bias,r=zones[i+1].bias;
  return {l.x+(r.x-l.x)*(k-i),l.y+(r.y-l.y)*(k-i)};
 }
 XY corrected(XY x,int64_t t)const{
  if(!ready||paired<0||t<paired||t-paired>110||hover||weight<=0||distance(anchor,x)>.009)return x;
  Plane::Projection pr(a);
  auto u=pr.inverse(x);
  return pr.project(u.x+weight*delta.x,u.y+weight*delta.y);
 }
 // Search in keyboard coordinates, so inward motion follows perspective.
 // Only a real, stable pair can become a corner. Do not extrapolate the
 // second camera from a single contact or shrink an already inset layout.
 double inset[2]={};
 int64_t missing=-1,nearAt=-1;
 int moves=0;
 int edge()const{return step==1||step==2?1:0;}
 XY goal(const Plane& target)const{
  if(step==4)return Plane::Projection(a).project(7,.5);
  auto c=target.p[corner()];
  double width=std::max(.1,std::abs(target.p[corner()^1].x-c.x));
  double margin=edge()?1-c.x:c.x;
  double f=std::clamp((.16-margin)/width,0.,.17);
  f=std::max(f,inset[edge()]);
  double v=corner()<2?0:1;
  double trim=std::clamp((.13-std::min(c.y,1-c.y))/.42,0.,.16);
  return Plane::Projection(target).project(14*(edge()?1-f:f),v?1-trim:trim);
 }
 bool adapt(const Plane& target,int64_t now,bool primary,bool aux){
  if(step<0||step==4)return false;
  auto g=goal(target);
  if(primary&&!main.empty()){
   auto p=main.back().p;
   bool outer=edge()?p.x>.90:p.x<.10;
   if((outer||std::abs(p.y-g.y)<.14)&&(edge()?p.x>g.x-.10:p.x<g.x+.10))nearAt=now;
   else nearAt=-1;
  }
  if(nearAt<0||now-nearAt>800||(primary&&aux)){missing=-1;return false;}
  if(missing<0)missing=now;
  if(now-missing<600||moves>=3)return false;
  auto pos=Plane::Projection(target).inverse(g);
  double f=edge()?1-pos.x/14:pos.x/14;
  if(f>=.29)return false;
  inset[edge()]=std::min(.30,f+.06);
  ++moves;missing=nearAt=-1;
  return true;
 }
 bool dwell(const Plane& target,int64_t now)const{
  if(step<0||main.empty()||side.empty())return false;
  XY x,y;
  if(!stable(main,now,x)||!stable(side,now,y)||main.back().t-main.front().t<430)return false;
  return distance(x,goal(target))<.075&&std::abs(main.back().t-side.back().t)<=210;
 }
 void miss(bool aux){
  if(step<0){flush();return;}
  (aux?side:main).clear();
 }
 static double distance(XY x,XY y){return std::hypot(x.x-y.x,x.y-y.y);}
 void flush(){
  interpolated=false;main.clear();side.clear();missing=nearAt=-1;weight=0;paired=landing=-1;checked=confirmed=-1;hover=false;high=0;residual=-1;
 }
 void begin(bool flipped){flush();inset[0]=inset[1]=0;moves=0;zones={};ready=false;step=0;a.playerAbove=flipped;}
 int corner()const{return a.playerAbove?step:3-step;}
 void push(bool aux,int64_t t,XY p){
  auto& q=aux?side:main;
  if(!(p.x>0&&p.y>0&&p.x<1&&p.y<1)){miss(aux);return;}
  if(!q.empty()&&t<=q.back().t)return;
  q.push_back({t,p});
  while(t-q.front().t>550)q.pop_front();
 }
 bool stable(const std::deque<Sample>& q,int64_t now,XY& p)const{
  if(robust){
   if(q.size()<3||now-q.back().t>270)return false;
   auto median=[&](bool x){
    std::vector<double> v;
    for(auto& s:q)v.push_back(x?s.p.x:s.p.y);
    auto mid=v.begin()+v.size()/2;
    std::nth_element(v.begin(),mid,v.end());return *mid;
   };
   XY center{median(true),median(false)};
   // Require fresh, spread-out evidence on both views. A frozen UI cursor
   // or the target position is never counted as a sample.
   XY sum{};size_t n=0;int64_t first=-1;
   for(auto& s:q)if(distance(s.p,center)<=.022){
    if(first<0)first=s.t;
    sum.x+=s.p.x;sum.y+=s.p.y;++n;
   }
   if(n<3||n*4<q.size()*3||distance(q.back().p,center)>.022||q.back().t-first<230)return false;
   p={sum.x/n,sum.y/n};return true;
  }
  return strictStable(q,now,p);
 }
 static bool strictStable(const std::deque<Sample>& q,int64_t now,XY& p){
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
  flush();moves=0;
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
  // Interpolate the fast camera at the slow exposure time. Both endpoints
  // must already have arrived. Reject gaps and tracking discontinuities.
  bool aligned=false;
  for(size_t i=1;i<main.size();i++){
   auto l=main[i-1],r=main[i];
   if(l.t>=s.t||r.t<=s.t)continue;
   if(r.t-l.t<=85&&distance(l.p,r.p)<.18){
    double f=double(s.t-l.t)/(r.t-l.t);
    m={s.t,{l.p.x+(r.p.x-l.p.x)*f,l.p.y+(r.p.y-l.p.y)*f}};
    aligned=true;
   }
   break;
  }
  if(std::abs(m.t-s.t)>45)return;
  interpolated=aligned;
  if(s.t-checked>320)high=0;
  checked=s.t;paired=m.t;anchor=m.p;weight=0;
  auto u=Plane::Projection(a).inverse(m.p),v=Plane::Projection(b).inverse(s.p);
  XY d{v.x-u.x,v.y-u.y};
  delta=Plane::sub(d,bias(u.x));
  residual=error(m.p,s.p)<0?-1:std::hypot(delta.x,4*delta.y);
  bool still=true;
  for(auto q:main)if(std::abs(q.t-m.t)<85&&distance(q.p,m.p)>.012)still=false;
  if(still&&residual>=0&&residual<.42&&std::hypot(d.x,4*d.y)<.5){
   // Cap the second view's influence to a fraction of a key.
   weight=.3*std::max(0.,1.-std::abs(m.t-s.t)/50.);
   if(landing>=0&&m.t>=landing&&m.t-landing<=350){
    auto& zone=zones[u.x<4?0:u.x<10?1:2];
    double rate=1./std::min(12,4+zone.samples++);
    zone.bias.x+=rate*(d.x-zone.bias.x);
    zone.bias.y+=rate*(d.y-zone.bias.y);
    landing=-1;
   }
  }
  if(residual>(hover?.5:.75))++high;else high=0;
  hover=high>=2;
  if(hover)confirmed=m.t;
 }
 bool above(int64_t now)const{
  if(!ready||main.empty())return false;
  if(height(now)>.95&&residual>.75&&now-paired<=120&&distance(anchor,main.back().p)<.015)return true;
  // While moving, veto only a large disparity measured at this tip.
  // A raised sample from before descent must not suppress the landing.
  if(paired>=0&&now-paired<=90&&std::abs(checked-paired)<=18&&
     residual>1.05&&distance(anchor,main.back().p)<.009)return true;
  if(!hover||now-confirmed>230)return false;
  for(auto q:main)if(q.t>=confirmed&&distance(q.p,main.back().p)>.018)return false;
  return true;
 }
};
}
