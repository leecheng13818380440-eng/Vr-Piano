#pragma once
#include "DeskPlane.h"
#include <deque>

namespace desk {
// Fingertip position and height above the desk from two calibrated views.
//
// Each view maps the desk to its image by the homography already captured in
// 双摄贴桌. With a known field of view that homography also fixes where the
// camera is relative to the desk. A raised fingertip is seen on the desk at Q,
// behind its true position along the line from the camera. Two such lines meet
// at one height. Averaging the two Q's does not remove this displacement.
//
// Unit: one white-key width of the calibrated area. It is a real length only
// after multiplying by the measured key width. Mirrored previews are valid,
// every quantity used here is unchanged by reflecting the image.
struct DeskCamera {
 double x=0,y=0,height=0; // lens centre, y measured in key widths
 double depth=0;          // key depth of the area in key widths
 double skew=1;           // cosine between desk axes, ideally zero
 const char* issue="NOT_FIT";
 bool fit(const Plane& plane,double aspect,double hfov){
  *this={};issue="CORNERS_OR_LENS";
  if(!plane.valid()||!(aspect>.5&&aspect<4)||!(hfov>20&&hfov<150))return false;
  Plane::Projection p(plane);
  const double f=.5/std::tan(hfov*3.14159265358979/360);
  using V=std::array<double,3>;
  // Undo the lens: columns are the desk axes and origin in camera space.
  auto lift=[&](double u,double v,double w)->V{return {(u-.5*w)/f,(v-.5*w)/(f*aspect),w};};
  V a=lift(p.a.x/14,p.a.y/14,p.g/14),b=lift(p.b.x,p.b.y,p.h),t=lift(p.c.x,p.c.y,1);
  auto dot=[](const V& m,const V& n){return m[0]*n[0]+m[1]*n[1]+m[2]*n[2];};
  double la=std::sqrt(dot(a,a)),lb=std::sqrt(dot(b,b));
  if(!(la>1e-9&&lb>1e-9))return false;
  depth=lb/la;skew=dot(a,b)/(la*lb);
  issue="SKEW";
  if(!(std::abs(skew)<.35))return false;
  // Solve for the foot of the lens in the two desk axes, allowing for skew.
  double ta=dot(t,a)/(la*la),tb=dot(t,b)/(la*lb),d=1-skew*skew;
  x=-(ta-skew*tb)/d;y=-(tb-skew*ta)/d;
  double sq=dot(t,t)/(la*la)-(x*x+y*y+2*skew*x*y);
  issue="POSE";
  if(!(sq>.25)||!std::isfinite(x+y+sq))return false;
  issue="OK";
  height=std::sqrt(sq);
  return std::isfinite(x+y+height);
 }
};
struct DeskMetric {
 using XY=Plane::XY;
 struct Sample {int64_t t;XY q;}; // desk intersection, both axes in key widths
 DeskCamera cam[2];
 Plane planes[2];
 std::deque<Sample> seen[2];
 bool valid=false,tried=false;
 double depth=0,baseline=0,aspects[2]{},fovs[2]{},knownDepth=0;
 int revision=0;
 const char* issue="UNSET";
 XY point{};
 bool rejected=false;
 static bool inside(XY k){return k.x>=0&&k.x<14&&k.y>=0&&k.y<=1;}
 // Latest measurement. height is relative to the calibrated touch surface.
 double height=0,previous=0,residual=0;
 int64_t at=-1,previousAt=-1,used=-1;
 void invalidate(){at=previousAt=-1;height=previous=residual=0;point={};}
 void clear(){seen[0].clear();seen[1].clear();invalidate();used=-1;rejected=false;}
 // Cheap to call per frame, recomputes only when the calibration changes.
 bool configure(const Plane& a,const Plane& b,double aspectA,double aspectB,double hfov,double hfovB=0,double physicalDepth=0){
  if(!hfovB)hfovB=hfov;
  auto same=[](const Plane& p,const Plane& q){
   for(int i=0;i<4;i++)if(p.p[i].x!=q.p[i].x||p.p[i].y!=q.p[i].y)return false;
   return true;
  };
  if(tried&&same(a,planes[0])&&same(b,planes[1])&&aspects[0]==aspectA&&aspects[1]==aspectB
     &&fovs[0]==hfov&&fovs[1]==hfovB&&knownDepth==physicalDepth)return valid;
  ++revision;aspects[0]=aspectA;aspects[1]=aspectB;fovs[0]=hfov;fovs[1]=hfovB;knownDepth=physicalDepth;depth=0;
  clear();tried=true;valid=false;planes[0]=a;planes[1]=b;baseline=0;
  bool left=cam[0].fit(a,aspectA,hfov),right=cam[1].fit(b,aspectB,hfovB);
  issue="VIEW";if(!left||!right)return false;
  issue="DEPTH";
  // Both views measure the same rectangle. A mismatch means bad corners,
  // a wrong field of view, or a camera that moved between the samples.
  if(std::abs(std::log(cam[0].depth/cam[1].depth))>.35)return false;
  depth=std::sqrt(cam[0].depth*cam[1].depth);
  if(physicalDepth){
   if(!(physicalDepth>0&&std::abs(depth/physicalDepth-1)<.05))return false;
   depth=physicalDepth;
  }
  baseline=std::hypot(cam[0].x-cam[1].x,cam[0].y-cam[1].y,cam[0].height-cam[1].height);
  valid=baseline>.8;issue=valid?"OK":"BASELINE";return valid;
 }
 XY desk(int view,XY image)const{
  auto q=Plane::Projection(planes[view]).inverse(image);
  return {q.x,q.y*depth};
 }
 // Slope of a sight line: horizontal shift per unit of height.
 XY slope(int view,XY q)const{
  auto& c=cam[view];return {(c.x-q.x)/c.height,(c.y-q.y)/c.height};
 }
 bool solve(XY l,XY r,double& h,double& miss)const{
  auto a=slope(0,l),b=slope(1,r);
  XY d{b.x-a.x,b.y-a.y},e{l.x-r.x,l.y-r.y};
  double n=d.x*d.x+d.y*d.y;
  if(!valid||n<1e-4)return false;
  h=(e.x*d.x+e.y*d.y)/n;
  miss=std::hypot(e.x-h*d.x,e.y-h*d.y);
  // The plausible range is wide. Rejecting is for mismatched fingertips.
  return std::isfinite(h)&&miss<.9&&h>-1.5&&h<6;
 }
 // Results arrive in any order. Use the newest side sample and the main
 // position at that same instant, so exposure offsets do not become height.
 bool push(int view,int64_t t,XY image){
  rejected=false;
  if(!valid)return false;
  auto& s=seen[view];
  if(!s.empty()&&t<=s.back().t)return false;
  if(!s.empty()&&t-s.back().t>160)clear();
  s.push_back({t,desk(view,image)});
  while(t-s.front().t>300)s.pop_front();
  for(auto r=seen[1].rbegin();r!=seen[1].rend()&&r->t>used;++r){
   XY l;double h,miss;
   if(!main(r->t,l))continue;
   used=r->t;
   if(!solve(l,r->q,h,miss)){invalidate();rejected=true;return false;}
   auto a=slope(0,l),b=slope(1,r->q);
   point={(l.x+r->q.x+h*(a.x+b.x))*.5,(l.y+r->q.y+h*(a.y+b.y))*.5};
   previous=height;previousAt=at;height=h;residual=miss;at=used;
   return true;
  }
  return false;
 }
 bool main(int64_t t,XY& out)const{
  auto& s=seen[0];
  for(size_t i=0;i<s.size();++i){
   if(s[i].t==t){out=s[i].q;return true;}
   if(i&&s[i-1].t<t&&s[i].t>t&&s[i].t-s[i-1].t<=85){
    double f=double(t-s[i-1].t)/(s[i].t-s[i-1].t);
    out={s[i-1].q.x+f*(s[i].q.x-s[i-1].q.x),s[i-1].q.y+f*(s[i].q.y-s[i-1].q.y)};
    return true;
   }
  }
  return false;
 }
 bool fresh(int64_t t)const{return valid&&at>=0&&t>=at&&t-at<=120;}
 // Two consecutive raised measurements. One noisy pair cannot veto a note,
 // and a fast descent has already left the band by its second sample.
 bool raised(int64_t t,double limit)const{
  return fresh(t)&&previousAt>=0&&at-previousAt<=120&&std::min(height,previous)>limit;
 }
 // Main image point to white-key x and a 0..1 key depth, moved back along
 // the sight line. Without a recent pair this is the plain desk projection.
 XY keyboard(XY image,int64_t t)const{
  auto q=desk(0,image);
  if(fresh(t)){
   double h=std::clamp(height,0.,3.);
   auto s=slope(0,q);q.x+=h*s.x;q.y+=h*s.y;
  }
  return {q.x,q.y/depth};
 }
};
}
