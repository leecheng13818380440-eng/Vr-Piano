#pragma once
#include "DeskKeys.h"

namespace desk {
// A single-camera estimate, not a physical switch. Project finger motion
// onto the user's first lift so either camera orientation can be used.
struct IndexTap {
 enum State {Rest,Learn,Ready};
 State state=Rest;
 IndexPose baseline,axis,first;
 Finger stroke;
 int samples=0,anchor=-1,high=0;
 int64_t start=0,last=-1;
 float noise=0,threshold=0,level=0;
 void reset(){*this=IndexTap{};}
 void interrupt(){
  stroke.clear();last=-1;high=0;level=0;
  if(state!=Ready)reset();
 }
 bool down()const{return stroke.down>=0;}
 void sample(IndexPose pose,int key,int64_t ms){
  if(ms<=last)return;
  if(last>=0&&ms-last>180)interrupt();
  last=ms;
  if(state==Rest){
   if(key<0){reset();return;}
   if(anchor!=key||(pose-baseline).norm()>.075f){
    baseline=pose;anchor=key;samples=0;start=ms;noise=0;
   }
   baseline.approach(pose,1.f/++samples);
   noise=std::max(noise,(pose-baseline).norm());
   if(samples>=5&&ms-start>=450)state=Learn;
   return;
  }
  auto delta=pose-baseline;
  float distance=delta.norm();
  if(state==Learn){
   // Two consistent samples reject isolated depth spikes. Measure direction
   // before a finger returns so the first deliberate tap can already sound.
   if(distance<std::max(.09f,noise*2.5f)){high=0;return;}
   if(!high||delta.dot(first)<.80f*distance*first.norm()){
    first=delta;high=1;return;
   }
   first.approach(delta,.5f);
   float span=first.norm();
   axis={first.y/span,first.z/span};
   threshold=std::max(noise*1.8f,std::clamp(.62f*span,.07f,.27f));
   state=Ready;
  }
  float lift=delta.dot(axis);
  level=lift/threshold;
  float lateral=std::abs(delta.y*axis.z-delta.z*axis.y);
  // Ignore sideways reach or a very different pose when testing contact.
  bool aligned=lateral<std::max(.12f,threshold*1.5f);
  if(!down()&&!aligned){stroke.clear();high=0;return;}
  if(lift>=threshold){
   ++high;
   if(high<2&&!stroke.armed){
    // Lift must stop a held note even if its projection has just left
    // the keyboard. Re-arming still needs a second sample.
    if(down())stroke.down=-1;
    return;
   }
  }else high=0;
  stroke.sample(lift,threshold,key,ms);
  if(!stroke.armed&&key>=0&&distance<threshold*.42f)
   baseline.approach(pose,.04f);
 }
};
}
