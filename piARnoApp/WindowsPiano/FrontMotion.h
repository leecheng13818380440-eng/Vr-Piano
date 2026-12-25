#pragma once
#include "DeskSurface.h"
namespace desk {
// Compare projected segment lengths in palm units. A single foreshortened
// frame is ambiguous, so never suppress two consecutive observations.
struct IndexBone {
 double length=0;
 int64_t stamp=-1;
 bool held=false;
 template<class Points> bool reject(int64_t t,const Points& p,double aspect){
  auto dist=[&](int i,int j){return std::hypot((p[i].x-p[j].x)*aspect,p[i].y-p[j].y);};
  double scale=std::max(dist(5,17),dist(0,9));
  if(t<=stamp||t-stamp>160||scale<.035){length=0;held=false;}
  stamp=t;
  if(scale<.035)return false;
  double tip=dist(7,8)/scale,mid=dist(6,7)/scale;
  bool bad=tip>.85||dist(5,8)>1.9*scale||
     (length>.08&&tip>2.1*length&&tip>1.5*mid&&tip>.32)||
     (mid>.12&&tip>.12&&dist(6,8)<.45*scale*std::min(mid,tip));
  held=bad&&!held;
  if(!bad)length=length?.85*length+.15*tip:tip;
  return held;
 }
};
struct EuroCursor {
 using XY=Plane::XY;
 XY pos{},prev{},velocity{};
 int64_t stamp=-1;
 XY update(int64_t t,XY p){
  double dt=(t-stamp)*.001;
  if(stamp<0||dt<=0||dt>.20){
   velocity={};stamp=t;return pos=prev=p;
  }
  stamp=t;
  auto alpha=[&](double hz){return 1./(1.+1./(6.283185307*hz*dt));};
  double a=alpha(2.);
  velocity.x+=a*((p.x-prev.x)/dt-velocity.x);
  velocity.y+=a*((p.y-prev.y)/dt-velocity.y);
  prev=p;
  a=alpha(0.75+12.*std::hypot(velocity.x,.65*velocity.y));
  double d=std::hypot(p.x-pos.x,.65*(p.y-pos.y));
  a=std::min(a,std::min(.095,dt*1.85)/std::max(1.e-8,d));
  pos.x+=a*(p.x-pos.x);pos.y+=a*(p.y-pos.y);
  return pos;
 }
};
struct MotionPointer: PianoPointer {
 int64_t switched=-1000;
 void follow(int64_t t,Plane::XY p,bool reverse,bool locked){
  // Require a small move into the adjacent key when crossing a seam.
  if(t-switched<=125&&key>=0&&!locked&&stamp>=0&&t-stamp<=160){
   double x=(p.x-.10)*17.5,y=(p.y-.34)/.50;
   y=reverse?y:1-y;
   for(double dx:{-.065,.065})for(double dy:{-.026,.026})
    if(locate(float(x+dx),y+dy<Plane::depth)==key){
     if(locate(float(x),y<Plane::depth)!=key){stamp=t;pending=-1;return;}
    }
  }
  int old=key;update(t,p,reverse,locked);
  if(key!=old)switched=t;
 }
};
struct FrontMotion {
 FrontCursor gate;
 EuroCursor euro;
 IndexBone bone;
 bool blocked=false;
 Plane::XY update(int64_t t,Plane::XY p,bool anomaly){
  if(anomaly&&gate.visible(t)){blocked=true;return euro.pos;}
  gate.update(t,p);
  blocked=gate.suspect&&std::abs(p.x-gate.pos.x)>.038;
  return gate.suspect?euro.pos:euro.update(t,p);
 }
};
}
