#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <string>
#include <windows.h>
#include <filesystem>
#include <fstream>
#include <vector>
#include <array>
#include <stdexcept>
#include <cmath>
#include <algorithm>

// Only loaded in desktop mode. ABI pinned to the Win64 MediaPipe Tasks
// 0.10.32 C library in SetupDesk.ps1. The graph and all frames stay local.
namespace desk {
struct Point { float x=0,y=0,z=0; };
struct Hand { std::array<Point,21> p{}; float label=0; };
struct Observation {
 std::array<Hand,2> hands{};
 int count=0;
 int64_t ms=0;
 float aspect=1;
 int64_t inferStart=0,inferEnd=0;
 bool singleGraph=false;
 int inferenceWidth=0;
 int64_t arrival=0;
};
// VIDEO can reuse the last hand region when its hand quota is full.
// Periodically check the whole scene for another player/hand.
struct HandScan {
 int64_t full=-1,last=-1;
 bool single=false;
 int input=640;
 // Downsample only large, established hands. Dimensions remain 16:9
 // and all landmarks stay in original normalised camera coordinates.
 int width(int64_t ms)const{return local(ms)?input:640;}
 void sizeFor(const Observation& o){
  input=640;
  if(o.count!=1)return;
  float l=1,r=0,t=1,b=0;
  for(auto p:o.hands[0].p){
   l=std::min(l,p.x);r=std::max(r,p.x);
   t=std::min(t,p.y);b=std::max(b,p.y);
  }
  if(l<.025f||r>.975f||t<.025f||b>.975f)return;
  float span=std::max((r-l)*o.aspect,b-t);
  // Keep roughly the landmark network's input extent on the long axis.
  input=span>=.78f?448:span>=.65f?512:640;
 }
 bool local(int64_t ms)const{return single&&ms>last&&ms-last<=180&&ms-full<600;}
 void observe(const Observation& o){
  last=o.ms;
  if(!o.singleGraph)full=o.ms;
  single=o.count==1;sizeFor(o);
 }
};
class Tracker {
 struct Base {const char* bytes;unsigned size;const char* path;int delegate;};
 struct Options {Base base;int runningMode,numHands;float detect,present,track;void* callback;};
 struct Landmark {float x,y,z;bool hv;float v;bool hp;float p;const char* name;};
 struct Category {int index;float score;const char* name;const char* display;};
 template<class T>struct List {T* data;unsigned size;};
 struct Result {List<List<Category>> labels;List<List<Landmark>> points,world;};
 static_assert(sizeof(Options)==64 && sizeof(Landmark)==40 && sizeof(Result)==48);
 HMODULE lib=nullptr;
 void* task=nullptr;
 int (*create)(Options*,void**,char**)=nullptr;
 int (*detect)(void*,void*,void*,int64_t,Result*,char**)=nullptr;
 void (*release)(Result*)=nullptr;
 int (*close)(void*,char**)=nullptr;
 int (*image)(int,int,int,const BYTE*,int,void**,char**)=nullptr;
 void (*drop)(void*)=nullptr;
 void (*freeError)(char*)=nullptr;
 std::vector<char> model;
 std::vector<BYTE> rgb;
 std::vector<int> column;
 int inputWidth=0,outputWidth=0;
 template<class T> void bind(T& fn,const char* name){
  fn=reinterpret_cast<T>(GetProcAddress(lib,name));
  if(!fn)throw std::runtime_error(name);
 }
 void check(int status,char* error){
  std::string message=error?error:"MediaPipe error";
  if(error)freeError(error);
  if(status)throw std::runtime_error(message);
 }
public:
 Tracker()=default;
 Tracker(const Tracker&)=delete;
 ~Tracker(){
  if(task){char* error=nullptr;close(task,&error);if(error)freeError(error);}
  if(lib)FreeLibrary(lib);
 }
 void open(const std::filesystem::path& dir,int maxHands=2){
  lib=LoadLibraryExW((dir/L"libmediapipe.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
  if(!lib)throw std::runtime_error("libmediapipe.dll "+std::to_string(GetLastError()));
  bind(create,"MpHandLandmarkerCreate");bind(detect,"MpHandLandmarkerDetectForVideo");
  bind(close,"MpHandLandmarkerClose");bind(release,"MpHandLandmarkerCloseResult");
  bind(image,"MpImageCreateFromUint8Data");bind(drop,"MpImageFree");bind(freeError,"MpErrorFree");
  std::ifstream f(dir/L"hand_landmarker.task",std::ios::binary|std::ios::ate);
  auto size=f.tellg();
  if(size<1024||size>50000000)throw std::runtime_error("hand_landmarker.task");
  model.resize(size_t(size));f.seekg(0);
  if(!f.read(model.data(),model.size()))throw std::runtime_error("model read");
  Options options{{model.data(),unsigned(model.size()),nullptr,0},2,maxHands,.48f,.46f,.46f,nullptr};
  char* err=nullptr;int status=create(&options,&task,&err);check(status,err);
 }
 Observation infer(const std::vector<BYTE>& bgra,int width,int height,int64_t ms,int limit=704){
  // RGB, top row first. Normalized image z uses the same units as x.
  int w=std::min(limit,width)&~3,h=height*w/width;
  // The resize grid is identical for all frames at this resolution.
  if(inputWidth!=width||outputWidth!=w){
   outputWidth=w;
   inputWidth=width;column.resize(w);
   for(int x=0;x<w;++x)column[x]=4*(x*width/w);
  }
  rgb.resize(w*h*3);
  for(int y=0;y<h;y++){
   auto row=bgra.data()+4*width*(y*height/h);
   if(w==width){
    auto dst=rgb.data()+3*y*w;
    for(int x=0;x<w;x++,row+=4,dst+=3){
     dst[0]=row[2];dst[1]=row[1];dst[2]=row[0];
    }
    continue;
   }
   if(width==2*w&&height>=2*h){
    // Average each block. Skipping pixels makes thin fingertips shimmer.
    auto below=row+4*width;auto dst=rgb.data()+3*y*w;
    for(int x=0;x<w;x++,row+=8,below+=8,dst+=3)for(int c=0;c<3;c++)
     dst[c]=BYTE((row[2-c]+row[6-c]+below[2-c]+below[6-c]+2)>>2);
    continue;
   }
   for(int x=0;x<w;x++){
    auto p=row+column[x];auto dst=&rgb[3*(y*w+x)];
    dst[0]=p[2];dst[1]=p[1];dst[2]=p[0];
   }
  }
  void* frame=nullptr;char* err=nullptr;
  int status=image(1,w,h,rgb.data(),int(rgb.size()),&frame,&err);check(status,err);
  Result r{};err=nullptr;status=detect(task,frame,nullptr,ms,&r,&err);
  drop(frame);check(status,err);
  Observation out;out.inferenceWidth=w;out.ms=ms;out.aspect=float(width)/height;
  for(unsigned i=0;i<std::min(2u,r.points.size);i++){
   auto& pts=r.points.data[i];if(pts.size!=21)continue;
   Hand hand;bool valid=true;
   for(int j=0;j<21;j++){
    auto& p=pts.data[j];hand.p[j]={p.x,p.y,p.z};
    valid&=std::isfinite(p.x)&&std::isfinite(p.y)&&std::isfinite(p.z);
   }
   if(!valid)continue;
   if(i<r.labels.size&&r.labels.data[i].size){
    auto& c=r.labels.data[i].data[0];
    hand.label=(c.index==0?-1.f:1.f)*c.score;
   }
   out.hands[out.count++]=hand;
  }
  release(&r);return out;
 }
};
}
