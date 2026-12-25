#pragma once
#include "DeskPlane.h"
namespace desk {
struct FrontTrack {
 using XY=Plane::XY;
 using Features=std::array<double,6>;
 struct Joint { double x,y,z; };
 XY tip{},dip{},velocity{},raw{},predicted{};
 int64_t stamp=-1;
 int rejects=0,jumpRejects=0;
 double quality=0;
 bool outlier=false;
 bool accepted=false;
 Features features{};
 std::array<XY,5> palm{};
 static double norm(XY p){return std::hypot(p.x,p.y);}
 static Features encode(Joint a,Joint b,Joint c,double aspect,double gap,double extent){
  auto length=[](Joint p){return std::sqrt(p.x*p.x+p.y*p.y+p.z*p.z);};
  Joint u{b.x-a.x,(b.y-a.y)/aspect,b.z-a.z},v{c.x-b.x,(c.y-b.y)/aspect,c.z-b.z};
  double l=length(u),r=length(v);
  double cos=(u.x*v.x+u.y*v.y+u.z*v.z)/std::max(1e-8,l*r);
  double margin=std::min({c.x,c.y,1-c.x,1-c.y});
  return {1,std::min(3.,std::abs(r/std::max(.001,l)-.8)),1-std::clamp(cos,-1.,1.),
    std::min(3.,gap),std::clamp(1-margin/.09,0.,1.),std::min(3.,std::abs(r/std::max(.01,extent)-.24))};
 }
 template<class Points>
 void update(const Points& points,double aspect,int64_t t,const Features& model){
  auto get=[&](int i){auto p=points[i];return Joint{p.x,p.y,p.z};};
  auto a=get(6),b=get(7),c=get(8);
  raw={c.x,c.y};
  int k=0;
  for(int i:{0,5,9,13,17})palm[k++]={points[i].x,points[i].y};
  double size=std::max(.045,std::hypot(palm[1].x-palm[4].x,(palm[1].y-palm[4].y)/aspect));
  XY base{b.x,b.y};
  double dt=(t-stamp)*.001;
  bool continuous=stamp>=0&&dt>0&&dt<=.18&&rejects<2;
  if(!continuous)velocity={};
  double horizon=std::min(.075,dt);
  predicted=continuous?XY{tip.x+base.x-dip.x+velocity.x*horizon,tip.y+base.y-dip.y+velocity.y*horizon}:raw;
  auto diff=Plane::sub(raw,predicted);
  outlier=false;
  if(continuous){
   double jump=norm(diff);
   double prior=norm(velocity);
   double align=diff.x*velocity.x+diff.y*velocity.y;
   bool contradictory=prior<.045||align<0;
   if(jump>.115&&contradictory){
    outlier=true;++jumpRejects;++rejects;
    accepted=true;quality=std::min(quality,.31);
    tip=predicted;dip=base;stamp=t;
    velocity.x*=.72;velocity.y*=.72;
    return;
   }
  }
  features=encode(a,b,c,aspect,std::hypot(diff.x,diff.y/aspect)/size,size);
  double score=0;
  for(int i=0;i<6;i++)score+=features[i]*model[i];
  quality=1/(1+std::exp(-score));
  accepted=quality>=.35&&raw.x>0&&raw.y>0&&raw.x<1&&raw.y<1;
  if(!accepted){++rejects;return;}
  jumpRejects=0;
  double gain=continuous?std::clamp(.38+.43*quality+.3*features[3],.4,.97):1.;
  tip={predicted.x+gain*diff.x,predicted.y+gain*diff.y};
  if(continuous){
   velocity.x=std::clamp(.5*velocity.x+.17*diff.x/dt,-.65,.65);
   velocity.y=std::clamp(.5*velocity.y+.17*diff.y/dt,-.65,.65);
  }
  dip=base;stamp=t;rejects=0;
 }
};
// In desk coordinates, parallel camera baselines produce locally parallel
// displacement lines. Reconstruct signed relative depth along their direction.
// X and Y are desk coordinates, Z is disparity, not metric distance.
struct FrontPair {
 FrontTrack recent[3]{};
 void push(const FrontTrack& s){
  if(!s.accepted||s.outlier){*this={};return;}
  recent[2]=recent[1];recent[1]=recent[0];recent[0]=s;
 }
 const FrontTrack* nearest(int64_t t)const{
  const FrontTrack* best=nullptr;
  for(auto& s:recent)if(s.accepted&&std::abs(t-s.stamp)<=35&&
    (!best||std::abs(t-s.stamp)<std::abs(t-best->stamp)))best=&s;
  return best;
 }
};
struct FrontStereo {
 // x/y are the fused position on the calibrated desk plane.  mainX/mainY
 // and sideX/sideY retain the two independent plane intersections for
 // diagnostics.  z is a signed relative-depth proxy along the local stereo
 // baseline.  It is deliberately not reported as millimetres.
 double x=0,y=0,z=0,error=0;
 double mainX=0,mainY=0,sideX=0,sideY=0;
 double correctionX=0,correctionY=0;
 int64_t at=-1;
 bool solve(const FrontTrack& l,const FrontTrack& r,const Plane& a,const Plane& b){
  at=-1;
  if(l.outlier||r.outlier||!l.accepted||!r.accepted||std::abs(l.stamp-r.stamp)>35)return false;
  Plane::Projection A(a),B(b);
  using XY=Plane::XY;
  auto delta=[&](XY p,XY q){
   auto d=Plane::sub(B.inverse(q),A.inverse(p));return XY{d.x,4*d.y};
  };
  XY sum{};int n=0;
  for(int i=0;i<5;i++){
   auto d=delta(l.palm[i],r.palm[i]);double h=FrontTrack::norm(d);
   if(h<.18||h>6)continue;
   sum.x+=d.x/h;sum.y+=d.y/h;++n;
  }
  double len=FrontTrack::norm(sum);
  if(n<3||len<.9*n)return false;
  XY axis{sum.x/len,sum.y/len};
   auto d=delta(l.tip,r.tip),p=A.inverse(l.tip),q=B.inverse(r.tip);
   if(!(q.x>=-.25&&q.x<14.25&&q.y>-.35&&q.y<1.35))return false;
  error=std::abs(Plane::cross(axis,d));z=d.x*axis.x+d.y*axis.y;
  if(!(error<.36&&z>-.4&&z<5&&p.x>=0&&p.x<14&&p.y>-.25&&p.y<1.25))return false;
   mainX=p.x;mainY=p.y;sideX=q.x;sideY=q.y;
   // For a point above the desk, each calibrated view gives a different
   // desk-plane intersection.  Their midpoint is the first-order
   // triangulated desk position for a locally parallel baseline.  Keep the
   // blend symmetric so either camera can be the fresher one.  The caller
   // applies an additional temporal/step gate before using this point.
   x=.5*(p.x+q.x);y=.5*(p.y+q.y);
   correctionX=x-p.x;correctionY=y-p.y;
   // The fused point is aligned to the current main-camera sample.  The
   // secondary timestamp is still available through the accepted time gap.
   at=l.stamp;
   return true;
 }
};
}
