#pragma once
#include <array>
#include <cmath>
#include <algorithm>
#include <cstdint>
namespace desktop3d {
struct XYZ {double x,y,z;}; // millimetres; +y above desk
struct UV {double u,v;};
struct Anchor {XYZ world; UV pixel;};
template<int N> struct Least {
 double a[N][N+1]{};
 void add(const std::array<double,N>& x,double target){
  for(int i=0;i<N;i++){
   for(int j=0;j<N;j++)a[i][j]+=x[i]*x[j];
   a[i][N]+=x[i]*target;
  }
 }
 bool solve(double* out){
  for(int i=0;i<N;i++){
   int p=i;
   for(int j=i+1;j<N;j++)if(std::abs(a[j][i])>std::abs(a[p][i]))p=j;
   if(!std::isfinite(a[p][i])||std::abs(a[p][i])<1e-9)return false;
   std::swap(a[p],a[i]);
   double d=a[i][i];
   for(int k=i;k<=N;k++)a[i][k]/=d;
   for(int j=0;j<N;j++)if(j!=i){
    d=a[j][i];for(int k=i;k<=N;k++)a[j][k]-=d*a[i][k];
   }
  }
  for(int i=0;i<N;i++)if(!std::isfinite(out[i]=a[i][N]))return false;
  return true;
 }
};
struct CameraMap {
 double m[11]{};
 bool valid=false;
 UV project(XYZ p)const{
  auto dot=[&](int i){return m[i]*p.x+m[i+1]*p.y+m[i+2]*p.z;};
  double d=dot(8)+1;
  return {(dot(0)+m[3])/d,(dot(4)+m[7])/d};
 }
 // Known target points must span two or more heights. No tap labels.
 bool fit(const Anchor* refs,int n){
  valid=false;
  if(n<6)return false;
  Least<11> eq;
  for(int i=0;i<n;i++){
   auto [x,y,z]=refs[i].world;auto [u,v]=refs[i].pixel;
   eq.add({x,y,z,1,0,0,0,0,-u*x,-u*y,-u*z},u);
   eq.add({0,0,0,0,x,y,z,1,-v*x,-v*y,-v*z},v);
  }
  if(!eq.solve(m))return false;
  for(int i=0;i<n;i++){
   auto a=project(refs[i].world),b=refs[i].pixel;
   if(!(std::hypot(a.u-b.u,a.v-b.v)<2))return false;
  }
  return valid=true;
 }
 void rays(Least<3>& eq,UV p)const{
  for(int i:{0,4}){
   double v=i?p.v:p.u;
   eq.add({m[i]-v*m[8],m[i+1]-v*m[9],m[i+2]-v*m[10]},v-m[i+3]);
  }
 }
};
struct Stereo {
 CameraMap cam[2];
 bool locate(UV a,UV b,XYZ& out)const{
  if(!cam[0].valid||!cam[1].valid)return false;
  Least<3> eq;cam[0].rays(eq,a);cam[1].rays(eq,b);
  double p[3];if(!eq.solve(p))return false;
  out={p[0],p[1],p[2]};
  for(int i:{0,1}){
   auto u=cam[i].project(out),v=i?b:a;
   if(!(std::hypot(u.u-v.u,u.v-v.v)<5))return false;
  }
  return true;
 }
};
// Sensor adapter supplies impact timestamps on the camera's monotonic clock.
// At most one visual onset group (possibly a chord) per impact.
struct ImpactGate {
 int64_t latest=-1,used=-1;
 void push(int64_t stamp){if(stamp>latest)latest=stamp;}
 bool accept(int64_t now,bool visual,bool connected){
  if(!visual)return false;
  if(!connected)return true;
  if(latest<=used||now<latest||now-latest>85)return false;
  used=latest;return true;
 }
};
}
