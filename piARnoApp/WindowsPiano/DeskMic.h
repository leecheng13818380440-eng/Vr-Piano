#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <mmsystem.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#pragma comment(lib,"winmm.lib")
namespace desk {
// Only keep a rolling min/max envelope. A transient is evidence for a
// camera stroke, never a note in its own right.
struct Impacts {
 struct Range{float low=0,high=0;};
 std::array<Range,100> trace{};
 int head=0;
 unsigned packets=0;
 float floor=.001f,previous=0;
 int64_t tap=-10000,blockUntil=0;
 void push(const short* pcm,int n,int64_t ms){
  if(!n)return;
  float sum=0;Range r;
  for(int i=0;i<n;i++){
   float v=pcm[i]/32768.f;
   sum+=v*v;r.low=std::min(r.low,v);r.high=std::max(r.high,v);
  }
  trace[head]=r;head=(head+1)%int(trace.size());
  float rms=std::sqrt(sum/n),peak=std::max(-r.low,r.high);
  bool spike=peak>.014f&&rms>std::max(.003f,floor*2.5f)&&rms>previous*1.55f;
  if(++packets>12&&spike&&ms-tap>=72&&ms>=blockUntil)tap=ms;
  floor+=.06f*(std::min(rms,5*floor+.001f)-floor);
  previous=rms;
 }
};
struct Microphone {
 struct Packet {WAVEHDR h{};short pcm[480]{};};
 std::array<Packet,12> buffers{};
 Impacts signal;
 HWAVEIN device=nullptr;
 bool failed=false;
 int next=0;
 int64_t lastData=0;
 Microphone()=default;
 Microphone(const Microphone&)=delete;
 ~Microphone(){close();}
 void close(bool error=false){
  if(device){
   waveInReset(device);
   for(auto& b:buffers)if(b.h.dwFlags&WHDR_PREPARED)
    waveInUnprepareHeader(device,&b.h,sizeof b.h);
   waveInClose(device);device=nullptr;
  }
  failed=error;next=0;buffers={};signal={};
 }
 void open(int64_t now){
  close();
  for(DWORD rate:{48000u,44100u,16000u}){
   WAVEFORMATEX fmt{WAVE_FORMAT_PCM,1,rate,rate*2,2,16,0};
   HWAVEIN input=nullptr;
   if(waveInOpen(&input,WAVE_MAPPER,&fmt,0,0,CALLBACK_NULL)!=MMSYSERR_NOERROR)continue;
   device=input;
   for(auto& b:buffers){
    auto& h=b.h;h.lpData=reinterpret_cast<char*>(b.pcm);h.dwBufferLength=rate/100*2;
    if(waveInPrepareHeader(device,&h,sizeof h)||waveInAddBuffer(device,&h,sizeof h)){
     close(true);return;
    }
   }
   if(waveInStart(device))close(true);
   lastData=now;return;
  }
  failed=true;
 }
 void poll(int64_t now){
  if(!device)return;
  int count=0;
  const int size=int(buffers.size());
  while(count<size&&(buffers[(next+count)%size].h.dwFlags&WHDR_DONE))++count;
  // Drain in capture order. Do not turn a full queue after a UI stall
  // into fresh tap evidence.
  bool stale=count==size&&now-lastData>160;
  for(int j=0;j<count;j++){
   auto& b=buffers[next];auto& h=b.h;
   if(!stale&&h.dwBytesRecorded)signal.push(b.pcm,int(h.dwBytesRecorded/2),now-(count-1-j)*10);
   if(h.dwBytesRecorded)lastData=now;
   h.dwBytesRecorded=0;
   if(waveInAddBuffer(device,&h,sizeof h)){close(true);return;}
   next=(next+1)%size;
  }
  if(now-lastData>1500)close(true);
 }
};
}
