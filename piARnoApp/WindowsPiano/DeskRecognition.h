#pragma once
#include "DeskIndexTap.h"
#include "DeskSurface.h"

namespace desk {
// A single observation in tracker coordinates. Scoring targets, logged
// pitches, UI state and audio output are deliberately absent.
struct IndexObservation {
 int64_t ms;
 float x,y;
 IndexPose pose;
};
struct DeskLocation {
 Plane::XY xy;
 int raw=-1;
 static DeskLocation project(const Plane& plane,const DeskSurface& surface,
     const IndexObservation& f,int base,bool correct){
  Plane::XY xy{f.x,f.y};
  if(correct)xy=surface.corrected(xy,f.ms);
  int k=plane.hit(xy.x,xy.y);
  return {xy,k<0?-1:base+k};
 }
 int track(IndexSelection& selection,const Plane& plane,int base,int64_t t,
           int locked,bool air,bool front=false)const{
  if(raw<0){selection.reset();return -1;}
  selection.update(plane,t,xy.x,xy.y,locked<0?-1:locked-base,front);
  if(air)return -1;
  return locked>=0?locked:selection.stable<0?-1:base+selection.stable;
 }
};
struct DeskDecision {
 int note=-1;
 bool onset=false,blocked=false;
 int64_t wait=0;
};
inline DeskDecision recognize(IndexTap& tap,const IndexObservation& f,
    int raw,int selected,int pending,const DeskSurface& surface,
    bool calibrated,bool corroborated,bool air){
 bool held=tap.down();
 auto prior=tap.candidate;
 // Use raw agreement with the pending key on the landing frame only.
 int contact=pending>=0&&raw==pending?raw:selected;
 tap.fusedFrame(f.pose,contact,raw,f.ms,f.x,f.y,corroborated,calibrated,
   calibrated&&surface.nearLanding(f.ms),surface.checked,air);
 if(!held&&tap.down()&&air){
  tap.interrupt();return {-1,false,true,0};
 }
 int64_t wait=(tap.intent==IndexTap::Confirmed||tap.intent==IndexTap::Corrected)?
     f.ms-prior.t:0;
 return {tap.stroke.down,!held&&tap.down(),false,wait};
}
}
