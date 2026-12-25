#pragma once
#include "FrontMotion.h"
namespace desk {
// Separate lateral travel from foreshortening during a vertical stroke.
// Units here are white-key widths, independent of the note range.
struct StablePointer {
 using XY=Plane::XY;
 int64_t stamp=-1;
 double x=0,base=0,bend=0,height=0,lift=0;
 XY update(int64_t t,XY tip,const Hand& h){
  auto& p=h.p;
  double root=(p[5].x*.45+p[6].x*.4+p[9].x*.15)*17.5;
  double z=(p[8].y-p[5].y);
  double raw=tip.x*17.5;
  double sy=std::max(std::hypot(p[5].x-p[17].x,(p[5].y-p[17].y)/(16.f/9)),.001f);
  double pose=sy>.035?IndexPose::from(h,16.f/9,float(sy)).y:1.;
  double raised=std::clamp((.5-pose)*2.5,0.,1.);
  double dt=t-stamp;
  if(stamp<0||dt<=0||dt>160){
   x=raw;base=root;height=z;bend=0;stamp=t;lift=0;
   return tip;
  }
  stamp=t;
  double shift=root-base;
  double reach=std::abs(height-z);
  double alpha=1-std::exp(-dt/80.);
  base+=shift*alpha;
  height+=alpha*(z-height);
  lift=std::max(raised,lift*std::exp(-dt/180.));
  double pip=p[6].x*17.5;
  double drift=raw-pip-bend;
  bool travelling=std::abs(raw-x)>.6&&shift*(raw-x)>0&&std::abs(shift)>.30;
  double flex=std::clamp((reach-.025)/.09,0.,1.);
  double adjust=travelling?0:std::clamp(drift,-.75,.75)*(.15+.75*std::max(flex,lift));
  if(raised<.1)bend+=(1-std::exp(-dt/260.))*(std::clamp((p[8].x-p[6].x)*17.5,-.35,.35)-bend);
  double delta=raw-adjust-x;
  double slack=std::max(0.,.055-.12*std::abs(delta));
  double gain=travelling?1:1-std::exp(-dt/(20.+55.*std::max(0.,1-std::abs(delta)*2)));
  x+=gain*(delta-std::clamp(delta,-slack,slack));
  return {x/17.5,tip.y};
 }
};
}
