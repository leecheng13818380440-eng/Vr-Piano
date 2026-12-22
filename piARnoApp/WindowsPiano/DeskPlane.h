#pragma once
#include <cmath>
#include <array>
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
}
