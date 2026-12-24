#pragma once
#include "DeskKeys.h"

namespace desk {
// Time from a capture timestamp to the next usable result. Only held
// notes get this grace period; a late frame can never initiate a press.
struct HoldClock {
 int64_t previous=-1;
 float interval=50,age=70,jitter=10;
 void observe(int64_t ms,int64_t delivered){
  if(ms<=previous)return;
  if(previous>=0&&ms-previous<350){
   float delta=float(ms-previous);
   jitter+=.2f*(std::abs(delta-interval)-jitter);
   interval+=.2f*(delta-interval);
  }
  previous=ms;
  age+=.25f*(std::clamp(float(delivered-ms),0.f,180.f)-age);
 }
 int limit()const{return std::clamp(int(age+1.7f*interval+2*jitter+20),180,330);}
};

// Local contact references in palm-width coordinates. Screen Y alone is
// ambiguous on a tilted desk. Store confirmed postures by projected key.
struct ContactMap {
 struct Cell {IndexPose rest{};int64_t at=-1;};
 std::array<Cell,128> keys{};
 IndexPose center{};
 float noise=0;
 int key=-1,count=0;
 int64_t since=0;
 void restart(){key=-1;count=0;}
 bool stable(IndexPose pose,int note,int64_t t){
  if(note<0){restart();return false;}
  if(key!=note||(pose-center).norm()>.085f){
   key=note;center=pose;count=0;since=t;noise=0;
  }
  center.approach(pose,1.f/++count);
  noise+=(std::min(.085f,(pose-center).norm())-noise)/count;
  return count>=5&&t-since>=450;
 }
 void learn(int note,IndexPose pose,int64_t t){
  if(note>=0&&note<128)keys[note]={pose,t};
 }
 IndexPose reference(int note,IndexPose fallback,int64_t t)const{
  if(note<0||note>=128)return fallback;
  auto& c=keys[note];
  if(c.at<0||t-c.at>15000||(c.rest-fallback).norm()>.28f)return fallback;
  return c.rest;
 }
};

// The side view is uncalibrated and slower. Detect a return toward a
// previously observed pose in its own coordinate system, never a pitch.
struct SideReturn {
 struct Sample {IndexPose p;int64_t ms;float y;};
 std::array<Sample,8> history{};
 int count=0,slot=-1;
 int64_t evidence=-1;
 void reset(){*this=SideReturn{};}
 void observe(IndexPose p,int id,int64_t ms,float y=-1){
  if(count&&ms<=history[count-1].ms)return;
  if(slot!=id||(count&&ms-history[count-1].ms>260))reset();
  slot=id;
  // A low-rate side camera may miss the previous contact altogether.
  // Require both projected descent and finger extension in this view.
  if(count&&y>=0){
   auto& q=history[count-1];
   if(q.y>=0&&y-q.y>.035f&&p.y-q.p.y>.10f&&ms-q.ms<=180)
    evidence=ms;
  }
  if(count>=2){
   auto prev=history[count-1];
   auto step=p-prev.p;
   for(int i=count-2;i>=0&&ms-history[i].ms<=650;--i){
    auto excursion=prev.p-history[i].p;
    float span=excursion.norm();
    if((y<0||y>=prev.y-.01f)&&span>.10f&&step.dot(excursion)<-.45f*span*span&&
       (p-history[i].p).norm()<span*.55f){
     evidence=ms;count=0;break;
    }
   }
  }
  if(count==int(history.size())){
   for(int i=1;i<count;++i)history[i-1]=history[i];
   --count;
  }
  history[count++]={p,ms,y};
 }
 bool fresh(int64_t ms)const{return evidence>=0&&std::abs(ms-evidence)<=100;}
};

struct DepthTap {
 enum State {Rest,Learn,Ready};
 State state=Rest;
 ContactMap surface;
 IndexPose baseline,axis,first,previous;
 Finger stroke;
 int anchor=-1,high=0;
 int64_t last=-1,peakAt=0;
 float threshold=0,level=0,speed=0,peak=0;
 bool confirmed=false,paired=false,rejected=false;
 void reset(){*this=DepthTap{};}
 void interrupt(){
  stroke.clear();surface.restart();last=-1;high=0;level=peak=speed=0;paired=false;
  if(!confirmed)reset();
 }
 bool down()const{return stroke.down>=0;}
 void settle(IndexPose p,int key,int64_t ms){
  if(!surface.stable(p,key,ms))return;
  baseline=surface.center;anchor=key;
  threshold=std::max(.09f,4*surface.noise);
  surface.learn(key,baseline,ms);
  surface.restart();high=0;level=peak=0;stroke.clear();
  confirmed=false;state=Learn;
 }
 enum class Support { PoseTest, NoArc, VisibleArc };
 void sample(IndexPose pose,int key,int64_t ms,bool witness=false,Support support=Support::PoseTest){
  if(ms<=last)return;
  if(last>=0&&ms-last>180)interrupt();
  auto dt=ms-last;
  auto step=pose-previous;previous=pose;last=ms;paired=false;
  float priorSpeed=speed;speed=0;
  // Moving to a different key during initial learning is not a lift.
  // A direction is provisional until a full return to contact is seen.
  if(!confirmed&&key>=0&&key!=anchor&&state!=Rest){
   reset();previous=pose;last=ms;
  }
  if(state==Rest){settle(pose,key,ms);return;}
  auto reference=surface.reference(key,baseline,ms);
  auto delta=pose-reference;
  float distance=delta.norm();
  if(state==Learn){
   if(distance<threshold){
    high=0;
    if(key==anchor){
     baseline.approach(pose,.08f);surface.learn(key,baseline,ms);
    }
    return;
   }
   if(!high||delta.dot(first)<.80f*distance*first.norm()){
    first=delta;high=1;return;
   }
   first.approach(delta,.5f);
   float span=first.norm();
   axis={first.y/span,first.z/span};
   threshold=std::clamp(.62f*span,.075f,.27f);
   state=Ready;
  }
  float lift=delta.dot(axis);
  level=lift/threshold;
  speed=-step.dot(axis)*1000.f/dt;
  float lateral=std::abs(delta.y*axis.z-delta.z*axis.y);
  bool aligned=lateral<std::max(.13f,threshold*1.5f);
  // Recover automatically if a different resting posture persists. Do
  // not replace a reference while a finger is held above the same key.
  if(!down()&&(!aligned||(!confirmed&&ms-peakAt>1500&&stroke.armed))){
   high=0;stroke.clear();peak=0;
   if(!confirmed){state=Rest;surface.restart();}
   settle(pose,key,ms);return;
  }
  surface.restart();
  if(lift>=threshold){
   ++high;
   if(high<2&&!stroke.armed){
    if(down())stroke.down=-1;
    return;
   }
   if(!stroke.armed||lift>=peak){peak=lift;peakAt=ms;}
  }else high=0;
  // Gate on a recent descent, not merely crossing a static height.
  // A corroborated return may land a little short of the primary band.
  float band=std::max(.43f*threshold,std::min(.22f*peak,.14f));
  bool nearTable=lift<=band&&distance<=std::max(.14f,band*1.5f);
  bool assisted=witness&&lift<=std::max(band,.72f*threshold)&&distance<=.18f;
  // A slow posture change lacks a strike. At a low frame rate the first
  // observation in the contact band may already be a small rebound.
  float requiredRate=peak/.45f;
  bool rebound=priorSpeed>=requiredRate&&dt<=120&&speed<=0&&
     speed>-.35f*priorSpeed&&stroke.lift<=band*1.25f&&distance<=.14f;
  bool landing=stroke.armed&&peak-lift>=threshold*.55f&&key>=0&&
     (rebound||(speed>=requiredRate&&(nearTable||assisted)));
  // A rejected depth return must not confirm an axis or train a key baseline.
  if(landing&&support!=Support::PoseTest&&(support==Support::NoArc||std::abs(axis.z)<.60f)){
   rejected=true;stroke.clear();peak=0;
   if(!confirmed)state=Learn;
   return;
  }
  if(stroke.armed&&!landing&&lift<=.43f*threshold){
   // A return outside the keys or a sideways reach is not an attack.
   stroke.clear();peak=0;
   if(!confirmed)state=Learn;
   return;
  }
  bool held=down();
  if(landing&&rebound)stroke.lift=peak;
  stroke.sample(landing?std::min(lift,.4f*threshold):lift,threshold,key,ms);
  if(!held&&down()){
   paired=witness;confirmed=true;anchor=key;peak=0;
   baseline=reference;
   baseline.approach(pose,.20f);
   surface.learn(key,baseline,ms);
  }else if(!stroke.armed&&key>=0&&distance<threshold*.42f){
   baseline=reference;baseline.approach(pose,.04f);
   surface.learn(key,baseline,ms);
  }
 }
};

// Front-facing desk view. Y is in tracker coordinates (before the preview
// reflection). A contact is a local turning point, not a fixed row of pixels.
// Measure finger extension independently, so translating the whole hand cannot
// qualify as a lift. Use elapsed time, not assumed camera frame rates.
struct MotionCycle {
 struct Point { float x,y; IndexPose pose; };
 Point rest{},top{},prev{};
 int count=0,above=0,note=-1,locked=-1;
 int64_t last=-1,peakTime=-1,started=-1,lastStrike=-1000;
 float deviation=0,velocity=0,minX=0,maxX=0;
 bool raised=false,held=false,forecast=false;
 void clear(){
  auto t=lastStrike;
  *this=MotionCycle{};
  lastStrike=t;
 }
 float rise()const{return std::max(.035f,4*deviation);}
 void base(Point p,int key){
  rest=p;note=key;count=1;above=0;raised=false;deviation=0;
 }
 // A second observation rejects a single bad landmark. Estimate the
 // lower envelope quickly on the way down and slowly between strokes.
 void track(Point p,int key){
  if(key<0)return;
  if(!count||key!=note||std::abs(p.x-rest.x)>.05f){base(p,key);return;}
  float delta=p.y-rest.y;
  float w=delta>0?.65f:.08f;
  rest.y+=w*delta;rest.x+=.3f*(p.x-rest.x);
  rest.pose.approach(p.pose,w);
  deviation+=.15f*(std::min(.025f,std::abs(delta))-deviation);
  ++count;
 }
 void sample(Point p,int key,int64_t t,bool side){
  forecast=false;
  if(last>=0&&t-last>180)clear();
  auto dt=t-last;last=t;
  auto old=prev;prev=p;
  float v0=velocity;
  velocity=(p.y-old.y)*1000.f/dt;
  if(!count){track(p,key);return;}
  float height=rest.y-p.y;
  float band=rise();
  if(!raised){
   if((!above&&!held&&count<2)||height<band||(rest.pose-p.pose).norm()<.10f){
    above=0;
    if(held&&key<0){clear();return;}
    track(p,key);return;
   }
   if(!above){
    top=p;peakTime=started=t;
    minX=std::min(rest.x,p.x);maxX=std::max(rest.x,p.x);
   }
   if(++above<2){
    // Release on a credible departure from the plane. Keep the first
    // lift sample so the next frame can complete the same movement.
    if(key<0)held=false;
    return;
   }
   held=false;raised=true;
  }
  minX=std::min(minX,p.x);maxX=std::max(maxX,p.x);
  if(p.y<top.y){top=p;peakTime=t;}
  float span=rest.y-top.y;
  // Don't turn a sweep across the keyboard or a slow settling wrist into a hit.
  if(t-started>1600||maxX-minX>.10f){
   clear();track(p,key);return;
  }
  if(t<=peakTime)return;
  float pace=span/.40f;
  // The fingertip can land at another depth on a neighbouring key.
  // Recognize a local maximum after a fast approach, even if the previous
  // contact height was never crossed. Do not extrapolate through a gap.
  bool stopped=v0>=pace&&dt<=110&&velocity<v0*.35f&&velocity>=-v0*.55f;
  bool rebound=stopped&&old.y>=rest.y-.35f*band;
  float returned=p.y-top.y;
  float tolerance=std::max(.45f*band,std::min(.04f,span*.23f));
  if(side)tolerance=std::max(tolerance,.85f*band);
  float dx=maxX-minX;
  bool vertical=span>dx*1.6f;
  bool newDepth=stopped&&old.y-top.y>=span*.60f&&old.y-top.y>=band&&
    std::abs(p.x-old.x)<.025f&&key>=0;
  bool approaching=velocity>=pace||rebound||newDepth;
  bool closeEnough=height<=tolerance&&returned>=span*(side?.52f:.65f);
  // The same bend can project mostly onto Z for a steep camera.
  // Count only motion back toward the original finger configuration.
  auto excursion=rest.pose-top.pose;
  bool extended=(p.pose-top.pose).dot(excursion)>=(side?.065f:.10f)*excursion.norm();
  // Predict only the remaining vertical travel. Do not invent a target
  // from a future X position. Require two descending samples on approach.
  float horizon=std::min(.035f,.5f*float(dt)/1000.f);
  bool imminent=!closeEnough&&!newDepth&&v0>0&&velocity>=pace&&
    key==note&&dt<=120&&dx*2.5f<span&&returned>=.70f*span&&
    height<=std::min(.055f,tolerance+std::min(v0,velocity)*horizon);
  if((closeEnough||newDepth||imminent)&&vertical&&approaching&&extended&&key>=0&&t-lastStrike>=130){
   forecast=imminent;lastStrike=t;held=true;locked=key;base(p,key);
  }else if((height<=.25f*band&&(!approaching||key<0||!extended||!vertical))||
           (key>=0&&t-peakTime>400&&returned>.5f*span)){
   clear();track(p,key);
  }
 }
};

// A steep view may show less Y travel than a normal arc. Even a strong
// depth estimate needs an independent, same-key lift AND return in the
// image. Include the whole path in the direction test, not just endpoints.
struct ShortArc {
 struct Sample {float x,y;int64_t t;};
 std::array<Sample,12> history{};
 int used=0,note=-1;
 bool observe(float x,float y,int key,int64_t t){
  if(key<0||note!=key){used=0;note=key;}
  if(key<0)return false;
  if(used==int(history.size())){
   for(int i=1;i<used;++i)history[i-1]=history[i];
   --used;
  }
  history[used++]={x,y,t};
  if(used<4||y<=history[used-2].y)return false;
  float lo=x,hi=x,top=y,second=y;
  for(int i=used-2;i>=0&&t-history[i].t<=450;--i){
   auto q=history[i];
   lo=std::min(lo,q.x);hi=std::max(hi,q.x);
   // Two raised observations, flanked by the in-plane start and return.
   float travel=std::min(q.y,y)-second;
   if(travel>=.014f&&travel>2.f*(hi-lo)&&y-top>=(q.y-top)*.55f)return true;
   second=std::min(second,std::max(q.y,top));top=std::min(top,q.y);
  }
  return false;
 }
};

struct IndexTap : DepthTap {
 MotionCycle motion;
 enum Intent {Normal,WaitKey,WaitDepth,Corrected,Confirmed,Glide};
 Intent intent=Normal;
 struct Candidate {int key=-1;int64_t t=0;float x=0,y=0,v=0;bool depth=false;};
 Candidate candidate;
 int priorKey=-1;
 // One delayed decision only on ambiguous re-entry, or a depth-only
 // return corroborated by a new low-parallax sample after deceleration.
 void fusedFrame(IndexPose p,int key,int raw,int64_t t,float x,float y,bool side,
                 bool calibrated,bool nearDesk,int64_t evidence,bool air){
  auto prev=motion.prev;auto dt=t-motion.last;
  int previousKey=priorKey;priorKey=raw;
  bool wasDown=down();
  intent=Normal;
  auto c=candidate;candidate={};
  frame(p,key,t,x,y,side);
  if(!calibrated||wasDown||dt<=0||dt>120)return;
  if(c.key>=0&&t-c.t<=110&&raw>=0&&!air){
   float dx=std::abs(x-c.x),dy=y-c.y;
   bool settling=motion.velocity<=.7f*c.v&&motion.velocity>=-.45f*c.v;
   bool verify=c.depth?raw==c.key&&nearDesk&&evidence>=c.t&&settling&&dx<.014f:
      ((raw==c.key&&settling&&dx<.036f)||
       (std::abs(raw-c.key)<=2&&dx<.026f&&dy>-.04f&&(dx<.010f||dy>1.5f*dx)));
   if(verify){
    intent=c.depth?Confirmed:Corrected;
    motion.held=true;motion.raised=false;motion.lastStrike=t;motion.locked=raw;
    motion.base({x,y,p},raw);dynamic=true;state=Ready;
    stroke.clear();stroke.down=raw;paired=c.depth||side;rejected=false;return;
   }
   if(!c.depth){intent=Glide;interrupt();return;}
  }
  if(air||raw<0)return;
  float dx=std::abs(x-prev.x),dy=y-prev.y;
  if(down()&&previousKey<0&&dx>.010f&&dy>.045f&&!nearDesk){
   candidate={raw,t,x,y,motion.velocity,false};
   motion.held=false;stroke.clear();intent=WaitKey;
  }else if(rejected&&raw==previousKey&&dy>.035f&&dy>dx*2&&
           motion.velocity>.55f&&t-motion.lastStrike>=150){
   candidate={raw,t,x,y,motion.velocity,true};intent=WaitDepth;
  }
 }
 ShortArc shortPath;
 bool dynamic=false;
 void reset(){*this=IndexTap{};}
 void interrupt(){candidate={};priorKey=-1;shortPath={};rejected=false;motion={};dynamic=false;clipped=false;DepthTap::interrupt();}
 // A single clipped tip at the apex is not a lost hand. Never carry a
 // sounding note across the gap or issue an onset on the first frame back.
 bool clipped=false;
 void missTip(int64_t ms){
  candidate={};priorKey=-1;
  if(!clipped&&dynamic&&motion.raised&&!down()&&ms-last<=100)clipped=true;
  else interrupt();
 }
 void frame(IndexPose p,int key,int64_t t,float x,float y,bool side){
  if(t<=last)return;
  if(last>=0&&t-last>180)interrupt();
  if(clipped){
   clipped=false;
   if(key>=0||std::abs(x-motion.rest.x)>.06f||y>=motion.rest.y-motion.rise())interrupt();
  }
  rejected=false;
  motion.sample({x,y,p},key,t,side);
  if(motion.raised||motion.held||(dynamic&&motion.above)){
   shortPath={};
   if(!dynamic)DepthTap::reset();
   dynamic=true;last=t;state=Ready;
   stroke.armed=motion.raised;stroke.down=motion.held?motion.locked:-1;
   threshold=motion.rise();level=(motion.rest.y-y)/threshold;
   speed=motion.velocity;paired=side&&motion.lastStrike==t;
   return;
  }
  if(dynamic){DepthTap::reset();dynamic=false;}
  bool visual=shortPath.observe(x,y,key,t);
  bool wasHeld=down();
  sample(p,key,t,side,visual&&t-motion.lastStrike>=130?Support::VisibleArc:Support::NoArc);
  if(!wasHeld&&down()){motion.lastStrike=t;shortPath={};}
 }
};
}
