#include "DeskKeys.h"
#include "DeskMic.h"
#include "../XrSamples/XrPassthrough/Src/GrandPiano.h"
#include <cassert>
#include <iostream>
using namespace desk;
Observation neutral(){
 Observation f;f.count=2;f.aspect=1.5f;
 for(int i=0;i<2;i++){
  auto& hand=f.hands[i];
  float center=.3f+i*.4f;
  hand.label=i?1.f:-1.f;
  hand.p[0]={center,.29f,0};
  for(int j=0;j<5;j++){
   float x=center+(i?1:-1)*(j-2)*.05f;
   hand.p[j*4+1]={x,.5f,0};
   hand.p[j*4+4]={x,.72f,-.03f};
  }
 }
 return f;
}
int main(int argc,char** argv){
 Engine e;int t=0;
 auto post=[&](Observation f){f.ms=(t+=33);e.update(f,false,false);};
 for(int i=0;i<36;i++)post(neutral());
 assert(e.ready&&e.chord.none());
 auto lift=neutral();
 for(auto& h:lift.hands)for(int i=4;i<=20;i+=4){h.p[i].y-=.10f;h.p[i].z-=.04f;}
 post(lift);assert(e.chord.none());post(neutral());
 assert(e.chord.count()==10);
 GrandPiano piano;
 if(argc>1){
  std::ifstream raw(argv[1],std::ios::binary);
  std::string data(std::istreambuf_iterator<char>(raw),{});
  assert(piano.load(data.data(),data.size()));
  assert(piano.keys(e.chord)==10);
  float samples[4800];piano.render(samples,4800);
  float peak=0;for(float v:samples)peak=std::max(peak,std::abs(v));
  assert(peak>.01f);std::cout<<"PCM peak "<<peak<<'\n';
 }
 auto chord=e.chord;
 auto shifted=neutral();for(auto& h:shifted.hands)for(auto& p:h.p)p.x+=.04f;
 post(shifted);assert(e.chord==chord);
 post(lift);assert(e.chord.none());
 post(neutral());assert(e.chord.count()==10);
 e.expire(t+250);assert(e.chord.none());
 t+=300;
 for(int i=0;i<4;i++)post(neutral());
 assert(e.chord.none());
 e.fixed=true;
 auto one=neutral();one.hands[1].p[12]=lift.hands[1].p[12];
 post(one);auto reversed=neutral();std::swap(reversed.hands[0],reversed.hands[1]);post(reversed);
 assert(e.chord.count()==1&&e.chord[64]);
 post(one);assert(e.chord.none());post(neutral());assert(e.chord.none()); // bounce
 for(int i=0;i<4;i++)post(neutral());
 post(one);post(neutral());assert(e.chord.count()==1&&e.chord[64]);
 auto missing=neutral();missing.count=1;
 for(int i=0;i<6;i++)post(missing);
 assert(e.chord.none());
 e.reset();assert(!e.ready);
 for(int i=0;i<50;i++)post(missing);assert(!e.ready&&e.chord.none());
 for(int i=0;i<34;i++)post(neutral());
 assert(e.ready);post(neutral());assert(e.chord.none());
 assert(locate(1.f,true)==1&&locate(1.f,false)==2);
 assert(locate(-.1f,true)<0&&locate(14.f,false)<0);
 int blacks=0;for(int g=1;g<14;g++)if(hasBlack(g))blacks++;
 assert(blacks==10);
 e.palms[0].tips[0].down=e.palms[1].tips[0].down=60;e.combine();
 assert(e.chord.count()==1);e.palms[0].tips[0].clear();e.combine();assert(e.chord[60]);
 e.cancel();assert(e.chord.none());
 Engine slow;slow.fixed=true;
 auto low=[&](Observation obs){obs.ms=(t+=100);slow.update(obs,false,false);slow.expire(t+115);};
 for(int i=0;i<18;i++)low(neutral());
 assert(slow.ready);low(one);low(neutral());assert(slow.chord[64]);
 slow.expire(t+400);assert(slow.chord.none());
 Impacts sound;
 short quiet[160]{},tap[160]{};
 for(int j=0;j<40;j++)tap[j]=j%2?8000:-8000;
 for(int j=0;j<25;j++)sound.push(quiet,160,j*10);
 assert(sound.tap<0);
 sound.push(tap,160,250);assert(sound.tap==250);
 sound.push(quiet,160,330);sound.blockUntil=420;sound.push(tap,160,340);assert(sound.tap==250);
 Engine gate;gate.requireSound=true;
 auto gated=[&](Observation f){f.ms=(t+=50);gate.update(f,false,false);};
 for(int j=0;j<25;j++)gated(neutral());
 gate.confirm(t,t);assert(gate.chord.none());
 gated(lift);gated(neutral());assert(gate.chord.none());
 gate.confirm(-10000,t+80);gate.confirm(t+95,t+95);assert(gate.chord.none());
 gated(lift);gated(neutral());gate.confirm(t-47,t);assert(gate.chord.count()==10);
 gated(lift);assert(gate.chord.none());gated(neutral());gate.confirm(t+30,t+35);
 assert(gate.chord.count()==10);gate.cancel();assert(gate.chord.none());
 std::cout<<"PASS calibration, rest, 10 notes, hold, identity, bounce, lost hands, black keys, shared pitch, transient and audio gating"<<std::endl;
 if(argc>2&&std::string(argv[2])=="--mic"){
  Microphone mic;mic.open(GetTickCount64());
  for(int j=0;j<100&&mic.device;j++){Sleep(10);mic.poll(GetTickCount64());}
  std::cout<<"mic open="<<bool(mic.device)<<" packets="<<mic.signal.packets<<std::endl;
  bool ok=mic.device&&mic.signal.packets>10;mic.close();
  assert(!mic.device&&!mic.signal.packets);if(!ok)return 2;
 }
}
