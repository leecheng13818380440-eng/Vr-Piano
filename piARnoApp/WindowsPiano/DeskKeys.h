#pragma once
#include "DeskTracker.h"
#include "DeskLearn.h"
#include <bitset>
namespace desk {
using Chord=std::bitset<128>;
constexpr int white[]={0,2,4,5,7,9,11,12,14,16,17,19,21,23};
inline bool hasBlack(int gap){return gap>0&&gap<14&&white[gap]-white[gap-1]==2;}
inline int locate(float keyX,bool rear){
 if(!(keyX>=0 && keyX<14))return -1;
 int gap=int(keyX+.5f);
 if(rear&&hasBlack(gap)&&std::abs(keyX-gap)<.33f)return white[gap]-1;
 return white[int(keyX)];
}
struct Finger{
 float x=0,y=0,rest=0,restY=0,lift=0,peak=0;
 int key=-1,down=-1,pending=-1;
 float height=0,fall=0;
 int64_t measured=0,ignored=-1000;
 int64_t lastOn=-1000,raised=0;
 bool armed=false;
 void clear(){down=key=pending=-1;peak=lift=height=fall=0;armed=false;lastOn=ignored=-1000;measured=0;}
 void confirm(int64_t sound,int64_t ms,int window){
  if(pending<0)return;
  if(sound>=lastOn-window&&sound<=lastOn+65){down=pending;pending=-1;}
  else if(ms-lastOn>65){pending=-1;ignored=ms;}
 }
 // A quiet finger is not an onset. Require a lift, a downward stroke and
 // a return near that finger's own table baseline. Lock pitch until release.
 void sample(float z,float threshold,int target,int64_t ms,bool requireSound=false){
  key=target;
  float old=lift;
  height=std::max(0.f,z/threshold);
  fall=(measured&&ms>measured)?std::max(0.f,(old-z)*1000.f/(threshold*(ms-measured))):0;
  measured=ms;
  lift=z;
  if(lift>=threshold){
   down=pending=-1;
   if(!armed){raised=ms;peak=lift;}
   armed=true;
  }
  if(!armed)return;
  peak=std::max(peak,lift);
  if(lift<=threshold*.43f){
   if(peak-lift>=threshold*.56f && old>lift && ms-lastOn>=90 && ms>raised && key>=0){
    if(requireSound)pending=key;else down=key;
    lastOn=ms;
   }
   armed=false;peak=0;
  }
 }
};
// Index extension relative to the knuckles and neighboring fingers.
// Available before the separate two-hand keyboard has been calibrated.
struct IndexPose {
 float y=0,z=0;
 static IndexPose from(const Hand& hand,float aspect,float scale){
  const auto& a=hand.p;
  auto component=[&](float Point::*axis){
   auto reach=[&](int i){return a[i].*axis-a[i-3].*axis;};
   float u=reach(12),v=reach(16),w=reach(20);
   float common=u+v+w-std::min({u,v,w})-std::max({u,v,w});
   return (reach(8)-.7f*common)/scale;
  };
  return {component(&Point::y)/aspect,component(&Point::z)};
 }
 IndexPose operator-(IndexPose b)const{return {y-b.y,z-b.z};}
 float dot(IndexPose b)const{return y*b.y+z*b.z;}
 float norm()const{return std::hypot(y,z);}
 void approach(IndexPose b,float rate){y+=(b.y-y)*rate;z+=(b.z-z)*rate;}
};
struct Palm {
 Hand joints;
 IndexPose indexPose;
 std::array<float,5> reach{};
 bool reacquired=false;
 float x=0,y=0,label=0,scale=0;
 int64_t seen=-10000;
 std::array<Finger,5> tips{};
 void clear(){for(auto& f:tips)f.clear();}
};
struct Engine {
 FingerLesson lesson;
 std::array<float,10> motion{};
 enum class Reason {Hands,Edge,Move,Span,Hold};
 Reason reason=Reason::Hands;
 bool auxiliary=false;
 int64_t lastStable=0;
 std::array<Palm,2> palms{};
 int64_t since=0,now=0;
 int gapMs=34;
 int lossMs()const{return std::clamp(gapMs*2+65,140,360);}
 int samples=0,visible=0,sensitivity=1,base=48;
 bool ready=false,fixed=false,requireSound=false;
 void confirm(int64_t sound,int64_t ms){
  if(!requireSound)return;
  for(auto& palm:palms)for(auto& finger:palm.tips)
   finger.confirm(sound,ms,std::clamp(gapMs+30,65,145));
  combine();
 }
 float left=.05f,span=.9f,progress=0;
 Chord chord;
 static float distance(Point a,Point b,float aspect){
  return std::hypot(a.x-b.x,(a.y-b.y)/aspect);
 }
 static float scaleOf(const Hand& h,float aspect){
  return std::max(distance(h.p[5],h.p[17],aspect),.80f*distance(h.p[0],h.p[9],aspect));
 }
 void cancel(){
  chord.reset();for(auto& palm:palms)palm.clear();
 }
 void reset(){
  cancel();lesson={};motion={};ready=false;reason=Reason::Hands;lastStable=0;since=0;progress=0;samples=visible=0;palms={};
 }
 void expire(int64_t ms){
  for(auto& p:palms)if(ms-p.seen>lossMs())p.clear();
  if(ms-now>lossMs()){cancel();visible=0;if(!ready){samples=0;progress=0;}}
  combine();
 }
 void combine(){
  chord.reset();
  for(auto& p:palms)for(auto& f:p.tips)if(f.down>=0)chord.set(f.down);
 }
 float cost(int side,const Hand& hand,float aspect)const{
  auto& p=palms[side];auto at=hand.p[9];
  bool tracked=now-p.seen<550;
  float dx=at.x-(tracked?p.x:side?.72f:.28f);
  float dy=tracked?(at.y-p.y)/aspect:0.f;
  return dx*dx+dy*dy+(hand.label*p.label<-.4f?.045f:0.f);
 }
 void update(Observation in,bool mirror,bool rotate){
  if(in.ms<=now)return;
  if(now&&in.ms-now<350)gapMs=(gapMs*2+int(in.ms-now))/3;
  now=in.ms;
  int n=0;float aspect=in.aspect;
  for(int i=0;i<in.count;i++){
   auto h=in.hands[i];
   for(auto& p:h.p){
    if(rotate){p.y=1-p.y;p.x=1-p.x;}
    if(mirror)p.x=1-p.x;
   }
   if(scaleOf(h,aspect)<.038f)continue;
   in.hands[n++]=h;
  }
  visible=n;
  int slot[2]={-1,-1};
  if(n==2){
   auto& a=in.hands[0];auto& b=in.hands[1];
   int flip=cost(0,a,aspect)+cost(1,b,aspect)>cost(1,a,aspect)+cost(0,b,aspect);
   slot[0]=flip;slot[1]=1-flip;
  }else if(n==1)slot[cost(0,in.hands[0],aspect)>cost(1,in.hands[0],aspect)]=0;
  bool stable=n==2,edge=false;
  bool reacquired[2]{};
  float lo=1,hi=0;
  for(int side=0;side<2;side++){
   auto& p=palms[side];
   if(slot[side]<0){if(now-p.seen>lossMs())p.clear();continue;}
   auto& h=in.hands[slot[side]];auto& a=h.p;
   float scale=scaleOf(h,aspect);
   float move=std::hypot(p.x-a[9].x,(p.y-a[9].y)/aspect)/scale;
   bool acquired=now-p.seen>lossMs() || move>.78f;
   p.joints=h;
   p.indexPose=IndexPose::from(h,aspect,scale);
   // Keep the index identical to historical LIFT/PROBE. Remove common
   // non-index reach from all five fingers for the shadow model only.
   float common=(a[8].y-a[5].y)/(aspect*scale)-p.indexPose.y;
   for(int j=0;j<5;j++)p.reach[j]=(a[4*j+4].y-a[4*j+1].y)/(aspect*scale)-common;
   p.reach[1]=p.indexPose.y;
   p.reacquired=reacquired[side]=acquired;
   if(acquired)p.clear();
   if(move>(auxiliary?.18f:.12f)||acquired)stable=false;
   p.seen=now;p.scale=scale;p.x=a[9].x;p.y=a[9].y;
   if(std::abs(h.label)>.60f)p.label=h.label;
   for(int i=0;i<5;i++){
    auto& f=p.tips[i];auto tip=a[4*i+4];
    if(!acquired&&distance(tip,{f.x,f.y,0},aspect)>(auxiliary?.26f:.18f)*scale)stable=false;
    f.x=tip.x;f.y=tip.y;
    lo=std::min(lo,f.x);hi=std::max(hi,f.x);
    bool inside=f.x>.006f&&f.x<.994f&&f.y>.005f&&f.y<.995f;
    if(!inside){stable=false;edge=true;}
   }
  }
  if(!ready){
   // Auxiliary camera checks motion only, not the keyboard scale.
   reason=n!=2?Reason::Hands:edge?Reason::Edge:!stable?Reason::Move:
    (!auxiliary&&hi-lo<.23f)?Reason::Span:Reason::Hold;
   if(reason!=Reason::Hold){
    if(!auxiliary||now-lastStable>120){samples=0;progress=0;}
    return;
   }
   if(auxiliary&&(now-lastStable>120||now-since>1000))samples=0;
   lastStable=now;
   if(!samples){since=now;left=lo;span=hi-lo;}
   samples++;
   left+=(lo-left)/samples;span+=(hi-lo-span)/samples;
   progress=std::min({1.f,float(now-since)/(auxiliary?550.f:850.f),samples/(auxiliary?8.f:6.f)});
  }
  for(int side=0;side<2;side++)if(slot[side]>=0){
   auto& p=palms[side];auto& a=in.hands[slot[side]].p;
   // Relative to the knuckles to reject whole-hand movement. A front
   // camera sees lift in image Y; a steep camera sees it mostly in Z.
   float cy=(a[5].y+a[9].y+a[13].y+a[17].y)*.25f;
   float cz=(a[5].z+a[9].z+a[13].z+a[17].z)*.25f;
   float top=std::clamp(distance(a[0],a[9],aspect)/p.scale-.45f,0.f,1.f);
   FingerLesson::Five delta{};
   for(int i=0;i<5;i++){
    auto& f=p.tips[i];auto tip=a[4*i+4];
    float measure=((cy-tip.y)/aspect*(.93f-.56f*top)+(cz-tip.z)*(.48f+.45f*top))/p.scale;
    if(!ready){
     f.rest+=(measure-f.rest)/samples;f.restY+=(tip.y-f.restY)/samples;
     continue;
    }
    motion[side*5+i]=delta[i]=measure-f.rest;
   }
   if(!ready)continue;
   auto relative=FingerLesson::centered(delta);
   if(lesson.active()&&lesson.target()/5==side){
    bool valid=visible==2&&!reacquired[side];
    for(auto& finger:p.tips)valid=valid&&finger.x>0&&finger.x<1&&finger.y>0&&finger.y<1;
    if(valid)lesson.train(relative,now);else lesson.restartStroke();
   }
   for(int i=0;i<5;i++){
    auto& f=p.tips[i];
    if(f.x<=0||f.x>=1||f.y<=0||f.y>=1){f.clear();continue;}
    // The key fronts are at the neutral positions. Moving forward into
    // the rear row is relative to each fingertip, including both thumbs.
    float direction=a[9].y>a[0].y?1.f:-1.f;
    bool rear=(f.y-f.restY)*direction>p.scale*aspect*.25f;
    int key=fixed?white[side?7+i:4-i]:locate(14*(f.x-left)/span,rear);
    float threshold=(sensitivity==0?.245f:sensitivity==1?.165f:.105f)*(i==0?.88f:1.f);
    int id=side*5+i;
    float amplitude=lesson.amplitude[id];
    if(amplitude)threshold=std::clamp(.55f*std::abs(amplitude),.085f,.26f)*(sensitivity==0?1.25f:sensitivity==1?1.f:.8f);
    f.sample(lesson.lift(id,delta[i],relative[i]),threshold,key<0?-1:base+key,now,requireSound);
   }
  }
  if(!ready&&progress>=1){
   // Leave half a key beyond each outside fingertip.
   float pad=span/26;left-=pad;span+=2*pad;ready=true;
  }
  combine();
 }
};
}
