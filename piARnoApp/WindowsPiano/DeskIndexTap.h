#pragma once
#include "DeskKeys.h"

namespace desk {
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
 struct Sample {IndexPose p;int64_t ms;};
 std::array<Sample,8> history{};
 int count=0,slot=-1;
 int64_t evidence=-1;
 void reset(){*this=SideReturn{};}
 void observe(IndexPose p,int id,int64_t ms){
  if(count&&ms<=history[count-1].ms)return;
  if(slot!=id||(count&&ms-history[count-1].ms>260))reset();
  slot=id;
  if(count>=2){
   auto prev=history[count-1];
   auto step=p-prev.p;
   for(int i=count-2;i>=0&&ms-history[i].ms<=650;--i){
    auto excursion=prev.p-history[i].p;
    float span=excursion.norm();
    if(span>.10f&&step.dot(excursion)<-.45f*span*span&&
       (p-history[i].p).norm()<span*.55f){
     evidence=ms;count=0;break;
    }
   }
  }
  if(count==int(history.size())){
   for(int i=1;i<count;++i)history[i-1]=history[i];
   --count;
  }
  history[count++]={p,ms};
 }
 bool fresh(int64_t ms)const{return evidence>=0&&std::abs(ms-evidence)<=100;}
};

struct IndexTap {
 enum State {Rest,Learn,Ready};
 State state=Rest;
 ContactMap surface;
 IndexPose baseline,axis,first,previous;
 Finger stroke;
 int anchor=-1,high=0;
 int64_t last=-1,peakAt=0;
 float threshold=0,level=0,speed=0,peak=0;
 bool confirmed=false,paired=false;
 void reset(){*this=IndexTap{};}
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
 void sample(IndexPose pose,int key,int64_t ms,bool witness=false){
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
}
