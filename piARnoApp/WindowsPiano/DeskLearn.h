#pragma once
#include <array>
#include <stdexcept>
#include <algorithm>
#include <cmath>
namespace desk {
// Signed excursion relative to the other fingers, in palm-width units.
// Learn two deliberate lifts in the current camera pose. No label remapping.
struct FingerLesson {
 using Five=std::array<float,5>;
 std::array<float,10> amplitude{};
 int step=-1,attempt=0,quiet=0,high=0;
 float peak=0,first=0;
 int64_t last=0;
 bool retry=false;
 bool active()const{return step>=0&&step<10;}
 int target()const{
  constexpr int order[]={6,7,8,9,5,1,2,3,4,0};
  return active()?order[step]:-1;
 }
 void restartStroke(){quiet=high=0;peak=0;last=0;}
 void advance(){
  restartStroke();attempt=0;first=0;retry=false;
  if(active())++step;
 }
 static Five centered(Five v){
  auto sorted=v;std::sort(sorted.begin(),sorted.end());
  for(auto& x:v)x-=sorted[2];
  return v;
 }
 void train(const Five& delta,int64_t t){
  if(!active())return;
  if(t-last>180)restartStroke();
  last=t;
  int id=target(),i=id%5;
  float x=delta[i],others=0;
  for(int j=0;j<5;j++)if(j!=i)others=std::max(others,std::abs(delta[j]));
  if(quiet<5){
   quiet=std::max(std::abs(x),others)<.085f?quiet+1:0;
   return;
  }
  if(std::abs(x)>.105f&&std::abs(x)>others*1.12f){
   if(peak*x<0)restartStroke();
   else{if(std::abs(x)>std::abs(peak))peak=x;++high;}
   return;
  }
  if(!high||std::abs(x)>.065f)return;
  float a=peak;int count=high;restartStroke();
  if(count<2||std::abs(a)>.95f){retry=true;return;}
  if(!attempt){first=a;attempt=1;retry=false;return;}
  if(a*first<=0||std::abs(a/first)<.45f||std::abs(a/first)>2.2f){
   attempt=0;retry=true;return;
  }
  amplitude[id]=(first+a)*.5f;
  advance();
 }
 float lift(int id,float raw,float relative)const{
  float a=amplitude[id];
  if(!a)return raw;
  // Only compensate common hand motion while an individual finger
  // stands out. Retain coherent multi-finger lifts for chords.
  float signedLift=std::abs(relative)>.045f?relative:raw;
  return a<0?-signedLift:signedLift;
 }
};
inline void testLesson(){
 FingerLesson l;l.step=0;int64_t t=0;
 auto stroke=[&](int finger,float x){
  for(int j=0;j<10;j++){
   FingerLesson::Five v{};v.fill(.15f);
   if(j==6||j==7)v[finger]+=x;
   l.train(FingerLesson::centered(v),t+=50);
  }
 };
 stroke(0,.25f);stroke(0,.25f);
 if(l.attempt||l.target()!=6)throw std::runtime_error("wrong calibration finger");
 stroke(1,.23f);stroke(1,-.22f);
 if(l.amplitude[6]||!l.retry)throw std::runtime_error("inconsistent lifts");
 for(int j=0;j<10;j++){
  int i=l.target()%5;stroke(i,-.25f);stroke(i,-.28f);
 }
 if(l.active()||l.lift(6,-.25f,-.25f)<.24f)throw std::runtime_error("learned direction");
}
}
