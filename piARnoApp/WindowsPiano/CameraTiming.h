#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace desk {
// Place a camera's own sample times on the application's monotonic clock.
// The least delayed delivery fixes the offset, so queueing and conversion
// jitter disappears. The constant transport delay remains and is unknown.
struct SampleClock {
 double best=0,next=0;
 int64_t bucket=-1,last=-1,prior=-1;
 // sample is in 100 ns units, or negative when the driver supplies none.
 int64_t map(int64_t sample,int64_t arrival){
  int64_t out=arrival;
  // A driver that repeats one stamp has no usable clock.
  if(sample>=0&&sample!=prior){
   prior=sample;
   double offset=arrival-sample*1e-4;
   // A stream restart or a paused device changes the origin.
   if(bucket<0||offset-best>400||arrival<bucket-1000){best=next=offset;bucket=arrival;}
   best=std::min(best,offset);next=std::min(next,offset);
   // Two overlapping windows follow slow drift between the two clocks.
   if(arrival-bucket>5000){best=next;next=offset;bucket=arrival;}
   out=std::clamp(int64_t(std::llround(sample*1e-4+best)),arrival-120,arrival);
  }
  // Consumers discard a frame whose time does not advance.
  if(last>=0&&out<=last)out=last+1;
  return last=out;
 }
};
// Synchronized stereo modules expose one UVC device with both views in a
// single frame, left then right. No ordinary webcam mode is this wide.
inline bool sideBySide(unsigned w,unsigned h){
 return h>=240&&w>=1280&&w%4==0&&w*10ull>=h*26ull;
}
// Prefer 60 Hz, then 720 lines per view. MJPG must be decoded, so it only
// wins when the uncompressed modes are slower.
inline int stereoRank(unsigned w,unsigned h,double fps,bool compressed){
 if(!sideBySide(w,h)||w>4096||fps<14)return -1;
 return 1000*std::min(60,int(fps+.5))+500-std::min(400,std::abs(int(h)-720)/2)-(compressed?20:0);
}
// Split packed 32-bit rows. Both halves belong to the same exposure.
inline void splitStereo(const unsigned char* src,unsigned w,unsigned h,
    unsigned char* left,unsigned char* right){
 const size_t half=size_t(w/2)*4;
 for(unsigned y=0;y<h;++y,src+=2*half,left+=half,right+=half){
  std::memcpy(left,src,half);std::memcpy(right,src+half,half);
 }
}
}
