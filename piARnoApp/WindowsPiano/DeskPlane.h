#pragma once
#include <cmath>
#include <array>
#include <algorithm>
#include <vector>
namespace desk {
// Vertical reflection is its own inverse. Calibration stays in tracker coordinates.
inline double viewY(double y,bool player){return player?1-y:y;}
struct Plane {
 struct XY { double x,y; };
 std::array<XY,4> p{{{.14,.595},{.82,.815},{.765,.988},{.025,.791}}};
 bool playerAbove=true;
 static constexpr double depth=.59,half=.33;
 static XY sub(XY a,XY b){return {a.x-b.x,a.y-b.y};}
 static double cross(XY a,XY b){return a.x*b.y-a.y*b.x;}
 bool valid()const{
  for(int i=0;i<4;i++){
   XY a=p[i],b=p[(i+1)%4],c=p[(i+2)%4];
   if(!(a.x>=0&&a.x<=1&&a.y>=0&&a.y<=1&&cross(sub(b,a),sub(c,b))>.015))return false;
  }
  return true;
 }
 // Square to image homography. Solve its two linear equations in reverse for hits.
 struct Projection {
  XY a,b,c;double g,h;
  explicit Projection(const Plane& q){
   auto& p=q.p;
   auto u=sub(p[1],p[2]),v=sub(p[3],p[2]),d=sub(sub(p[0],p[1]),v);
   g=cross(d,v)/cross(u,v);h=cross(u,d)/cross(u,v);
   c=p[0];
   a=sub({(1+g)*p[1].x,(1+g)*p[1].y},c);
   b=sub({(1+h)*p[3].x,(1+h)*p[3].y},c);
  }
  XY project(double x,double y)const{
   x/=14;double w=1+g*x+h*y;
   return {(a.x*x+b.x*y+c.x)/w,(a.y*x+b.y*y+c.y)/w};
  }
  XY inverse(XY z)const{
   auto u=sub(a,{z.x*g,z.y*g}),v=sub(b,{z.x*h,z.y*h}),w=sub(z,c);
   double det=cross(u,v);
   if(std::abs(det)<1e-10)return {-1,-1};
   return {14*cross(w,v)/det,cross(u,w)/det};
  }
 };
 XY keyPoint(const Projection& pr,double u,double v)const{
  return pr.project(u,playerAbove?1-v:v);
 }
 int hit(double x,double y)const{
  auto t=Projection(*this).inverse({x,y});
  if(!(t.x>=0&&t.x<14&&t.y>=0&&t.y<1))return -1;
  return locate(float(t.x),(playerAbove?1-t.y:t.y)<depth);
 }
};

// Estimate the player-side edge from a distributed, signed contrast vote.
// Coordinates are those of the tracker, before the display-only reflection.
inline bool fitDesk(Plane& plane,const std::vector<unsigned char>& frame,int w,int h,bool flipX,bool flipY){
 if(w<96||h<72||frame.size()<size_t(w)*h*4||!plane.valid())return false;
 auto light=[&](double x,double y){
  int i=std::clamp(int(x*w),0,w-1),j=std::clamp(int(y*h),0,h-1);
  auto px=frame.data()+4*((flipY?h-1-j:j)*w+(flipX?w-1-i:i));
  return (px[0]+2*px[1]+px[2])/4;
 };
 int front=plane.playerAbove?0:3,back=3-front,dir=plane.playerAbove?1:-1;
 auto right=[](int l){return l==0?1:2;};
 auto a=plane.p[front],b=plane.p[right(front)];
 double tilt=(b.y-a.y)/(b.x-a.x);
 double center=a.y+(.5-a.x)*tilt;
 double best=0,line=0,slope=0;
 // A local shadow or arm cannot win on its own. Require both ends and
 // the middle to support one polarity, with a quieter strip on the desk.
 for(int k=-48;k<=48;++k){
  double m=k*.0125;
  for(int n=-48;n<=48;++n){
   double c=center+n*.005;
   int support[2][3]={},score[2]={};
   for(int i=0;i<33;++i){
    double x=.1+i*.025,y=c+m*(x-.5);
    if(y<.025||y>.975||y+dir*.10<0||y+dir*.10>1)continue;
    int in=light(x,y+dir*.012),out=light(x,y-dir*.012);
    int delta=in-out,contrast=std::abs(delta);
    int noise=std::abs(in-light(x,y+dir*.045));
    if(contrast<16||contrast<noise+8)continue;
    int sign=delta>0;
    ++support[sign][i/11];
    score[sign]+=std::min(65,contrast-noise);
   }
   for(int sign:{0,1}){
    auto q=support[sign];
    if(q[0]<5||q[1]<5||q[2]<5||q[0]+q[1]+q[2]<21)continue;
    double rank=score[sign]/(1+1.8*std::abs(c-center)+.5*std::abs(m-tilt));
    if(rank>best){best=rank;slope=m;line=c;}
   }
  }
 }
 if(!best)return false;
 Plane result=plane;
 auto u=plane.p[back],v=plane.p[right(back)];
 double ratio=std::clamp((v.x-u.x)/(b.x-a.x),.78,1.12);
 double shift=std::clamp((v.x+u.x-b.x-a.x)*.5,-.08,.08);
 double width=std::min(.88,(.94-2*std::abs(shift))/ratio);
 double depth=std::clamp(width*w/h*.32,.19,.42);
 for(int side:{-1,1}){
  double x=.5+side*width*.5,z=.5+shift+side*width*ratio*.5;
  double y=line+slope*(x-.5)+dir*.025;
  result.p[side<0?front:right(front)]={x,y};
  double farY=line+slope*(z-.5)+dir*.025;
  depth=std::min(depth,dir>0?.98-farY:farY-.02);
 }
 if(depth<.15)return false;
 for(int side:{-1,1}){
  double z=.5+shift+side*width*ratio*.5;
  result.p[side<0?back:right(back)]={z,line+slope*(z-.5)+dir*(depth+.025)};
 }
 if(!result.valid())return false;
 plane=result;return true;
}

// Front cameras see the player beyond the table. Reject narrow rails,
// dark occlusion and textured background in the proposed playing area.
inline Plane frontSeed(){
 Plane p;p.p={{{.16,.54},{.84,.54},{.94,.89},{.06,.89}}};return p;
}
inline bool frontDesk(Plane& out,const std::vector<unsigned char>& frame,int w,int h,bool fx,bool fy){
 Plane p=frontSeed();
 if(!fitDesk(p,frame,w,h,fx,fy))return false;
 Plane::Projection pr(p);
 auto gray=[&](double u,double v){
  auto a=pr.project(u,v);
  int x=std::clamp(int(a.x*w),0,w-1),y=std::clamp(int(a.y*h),0,h-1);
  auto q=frame.data()+4*((fy?h-1-y:y)*w+(fx?w-1-x:x));
  return (q[0]+2*q[1]+q[2])/4;
 };
 for(int j=0;j<3;j++){
  int good=0;
  for(int i=0;i<30;i++){
   double u=.5+i*13./29,v=.1+j*.29;
   int a=gray(u,v),b=gray(u,v+.18);
   if(a>24&&a<247&&std::abs(a-b)<30&&std::abs(a-gray(u+.23,v))<24)++good;
  }
  if(good<22)return false;
 }
 out=p;return true;
}
struct FrontFit{
 Plane prior[2];int count=0;
 double confidence()const{return std::clamp(count/3.0,0.0,1.0);}
 bool add(const Plane& main,const Plane& side){
  bool steady=count>0;
  for(int k=0;k<2;k++){
   const Plane& p=k?side:main;
   for(int i=0;i<4;i++)if(std::abs(prior[k].p[i].y-p.p[i].y)>.024)steady=false;
   prior[k]=p;
  }
  count=steady?count+1:1;
  return count>=3;
 }
};

// Unit coordinates: one white-key width horizontally, full key depth vertically.
struct IndexSelection {
 int stable=-1,pending=-1,votes=0;
 int64_t stamp=-1;
 double x=0,y=0;
 void reset(){*this=IndexSelection{};}
 void update(const Plane& plane,int64_t ms,double sx,double sy,int held,bool front=false){
  if(stamp>=ms)return;
  if(plane.hit(sx,sy)<0){reset();return;}
  auto pos=Plane::Projection(plane).inverse({sx,sy});
  double u=pos.x,v=plane.playerAbove?1-pos.y:pos.y;
  if(stamp<0||ms-stamp>180){
   reset();x=u;y=v;
  }else{
   double dt=(ms-stamp)*.001;
   double speed=std::hypot(u-x,4*(v-y))/dt;
   double fast=std::clamp((speed-1.)/9.,0.,1.);
   double alpha=1-std::exp(-dt/(.055-.048*fast));
   x+=alpha*(u-x);y+=alpha*(v-y);
  }
  stamp=ms;
  if(held>=0){stable=held;pending=-1;return;}
  auto key=[&](double a,double b){return locate(float(a),b<Plane::depth);};
  int candidate=key(x,y);
  if(stable<0){stable=plane.hit(sx,sy);return;}
  // Require the raw and smoothed samples to agree beyond the boundary margin.
  if(candidate==stable||candidate!=key(u,v)){pending=-1;return;}
  for(double dx:{-.045,0.,.045})for(double dy:{-.018,0.,.018})
   if(key(x+dx,y+dy)==stable){pending=-1;return;}
  if(candidate!=pending){pending=candidate;votes=1;}
  else if(++votes>=(front?3:2)){stable=candidate;pending=-1;}
 }
};
}
