#pragma once
#include <strmif.h>

// The capture thread owns both COM controls. UI changes coalesce between frames.
struct CameraTuning {
 struct Value {
  long lo=0,hi=0,step=1,caps=0,initial=0,value=0;
  bool automatic=false,initialAuto=false,failed=false,pending=false;
  unsigned revision=0;
  bool manual()const{return caps&2;}
  bool toggle()const{return (caps&3)==3;}
  long snap(double x)const{
   double n=round((x-lo)/step);
   return long(std::clamp(lo+n*step,double(lo),double(hi)));
  }
 };
 using Pair=array<Value,2>;
 mutex guard;
 Pair values{};
 void reset(){lock_guard<mutex> l(guard);values={};}
 Pair snapshot(){lock_guard<mutex> l(guard);return values;}
 enum Action {Slide,Less,More,Toggle,Restore};
 void change(int i,Action a,float fraction=0){
  lock_guard<mutex> l(guard);
  auto& v=values[i];
  if(!v.manual())return;
  if(a==Restore){v.value=v.initial;v.automatic=v.initialAuto;}
  else if(a==Toggle){if(!v.toggle())return;v.automatic=!v.automatic;}
  else{
   double jump=i?max(100L,v.step):v.step;
   v.value=v.snap(a==Slide?v.lo+fraction*(double(v.hi)-v.lo):v.value+(a==Less?-jump:jump));
   v.automatic=false;
  }
  v.failed=false;v.pending=true;++v.revision;
 }
 template<class T>void init(T* control,int i,long property){
  if(!control)return;
  Value v;long def=0,mode=0;
  if(FAILED(control->GetRange(property,&v.lo,&v.hi,&v.step,&def,&v.caps))||v.hi<=v.lo||
     FAILED(control->Get(property,&v.value,&mode)))return;
  v.step=max(1L,v.step);v.initial=v.value;v.initialAuto=v.automatic=bool(mode&1);
  lock_guard<mutex> l(guard);values[i]=v;
 }
 template<class T>void update(T* control,int i,long property,bool refresh){
  auto v=snapshot()[i];
  if(!control||!v.caps||(!v.pending&&!refresh))return;
  long actual=0,mode=0;
  bool failed=v.pending&&FAILED(control->Set(property,v.value,v.automatic?1:2));
  bool read=SUCCEEDED(control->Get(property,&actual,&mode));
  lock_guard<mutex> l(guard);
  auto& dest=values[i];
  if(dest.revision!=v.revision)return;
  if(read){dest.value=actual;dest.automatic=bool(mode&1);}
  if(v.pending)dest.failed=failed||!read||dest.automatic!=v.automatic;
  dest.pending=false;
 }
};
