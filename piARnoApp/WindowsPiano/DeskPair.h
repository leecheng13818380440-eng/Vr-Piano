#pragma once
#include "DeskKeys.h"
namespace desk {
// Frame times are host arrival times, not synchronized exposures. Match
// independent lift/return events rather than triangulating uncalibrated rays.
struct PairGate {
 struct Contact {
  int64_t witness=-1000, stroke=-1000, deadline=0;
  int key=-1;
  bool passed=false,independent=false;
  int64_t peakAt=-1000, previous=-1000, releaseAt=0;
  float peak=0;
  int previousKey=-1;
 };
 std::array<Contact,10> contacts{};
 int candidates=0,confirmed=0,blocked=0,solo=0;
 Chord output;
 void reset(){*this=PairGate{};}
 void observe(const Engine& other,bool reverse){
  for(int i=0;i<10;i++){
   auto& f=other.palms[(i/5)^int(reverse)].tips[i%5];
   if(f.measured==other.now && f.lastOn==other.now && f.down>=0)
    contacts[i].witness=other.now;
  }
 }
 void update(const Engine& main,int64_t now,ostream* log=nullptr){
  output.reset();
  for(int i=0;i<10;i++){
   auto& f=main.palms[i/5].tips[i%5];
   auto& c=contacts[i];
   auto record=[&](const char* kind){
    if(log)*log<<kind<<' '<<now<<' '<<i<<' '<<c.key<<' '<<c.stroke<<' '<<c.witness<<'\n';
   };
   if(c.key>=0&&(f.down!=c.key||f.lastOn!=c.stroke)){
    if(!c.passed){++blocked;record("DROP");}
    c.key=-1;c.passed=false;
   }
   // Only a recent, well sampled lift over the same key is eligible
   // without corroboration. Do not promote a burst from a moving hand.
   if(f.measured==main.now && f.measured>c.previous && f.down<0){
    if(f.measured-c.previous>100||f.measured-c.peakAt>250||!f.armed)c.peak=0;
    if(f.height>=c.peak){c.peak=f.height;c.peakAt=f.measured;}
    c.previous=f.measured;c.previousKey=f.key;
   }
   if(f.down<0)continue;
   if(c.stroke!=f.lastOn){
    c.releaseAt=0;c.stroke=f.lastOn;c.deadline=now+65;c.key=f.down;
    c.independent=c.peak>=(i%5==0?2.5f:1.4f)&&f.lastOn-c.peakAt<=250&&
     f.lastOn-c.previous<=100&&c.previousKey==f.down&&f.fall>=5.f&&main.visible==2;
    c.peak=0;
    ++candidates;record("RAW");
   }
   if(c.key<0)continue;
   if(!c.passed){
    for(auto& neighbor:main.palms[i/5].tips)
     if(&neighbor!=&f && std::abs(neighbor.lastOn-c.stroke)<=110)c.independent=false;
    if(now<=c.deadline&&std::abs(c.witness-c.stroke)<=85){
     ++confirmed;c.passed=true;record("PAIR");c.witness=-1000;
    }else if(now>=c.deadline){
     if(c.independent&&main.visible==2&&f.key==c.key&&now-f.measured<=130){
      ++confirmed;++solo;c.passed=true;record("SOLO");
     }else{++blocked;record("DROP");c.key=-1;}
    }
   }
   if(c.passed){
    // A desk tap has no physical key-up switch. Limit stuck tap duration.
    if(!c.releaseAt)c.releaseAt=now+1200;
    if(now>=c.releaseAt){record("TIMEOUT");c.key=-1;c.passed=false;}
    else output.set(c.key);
   }
  }
 }
};
inline void testPair(){
 PairGate gate;Engine a,b;
 // A narrow secondary view may verify fingers without spanning 23% of the image.
 Engine aux;aux.auxiliary=true;aux.fixed=true;
 Observation sample;sample.count=2;
 for(int i=0;i<2;i++){
  auto& h=sample.hands[i];
  for(auto& pt:h.p)pt={.42f+.16f*i,.5f,0};
  h.p[5].x-=.04f;h.p[17].x+=.04f;
 }
 for(int i=0;i<18;i++){
  sample.ms=1000+40*i;sample.count=i==8?1:2;
  aux.update(sample,false,false);
 }
 if(!aux.ready)throw runtime_error("secondary calibration");
 aux.reset();sample.hands[1].p[8].x=1;
 for(int i=0;i<24;i++){sample.ms+=40;aux.update(sample,false,false);}
 if(aux.ready||aux.reason!=Engine::Reason::Edge)throw runtime_error("edge calibration");
 auto check=[](bool ok){if(!ok)throw runtime_error("desk pair");};
 auto hit=[](Engine& e,int i,int key,int64_t t){
  auto& f=e.palms[i/5].tips[i%5];f.down=key;f.measured=f.lastOn=e.now=t;
 };
 hit(a,6,62,1000);hit(a,5,60,1000);gate.update(a,1050);
 check(gate.output.none());
 hit(b,1,54,1030);gate.observe(b,true);gate.update(a,1080);
 check(gate.output.count()==1&&gate.output[62]);
 gate.update(a,1120);check(gate.blocked==1&&gate.confirmed==1);
 a.cancel();gate.update(a,1130);check(gate.output.none());
 hit(a,6,62,1140);gate.update(a,1190);gate.update(a,1260);
 check(gate.blocked==2&&gate.output.none());
 gate.reset();hit(b,6,49,1300);hit(b,7,54,1300);gate.observe(b,false);
 hit(a,6,62,1330);hit(a,7,64,1330);gate.update(a,1390);
 check(gate.output.count()==2&&gate.confirmed==2);
 gate.update(a,2600);check(gate.output.none());
 gate.reset();a.reset();a.visible=2;
 auto& f=a.palms[1].tips[1];
 f.sample(.3f,.165f,62,a.now=3000);gate.update(a,3040);
 f.sample(0,.165f,62,a.now=3050);gate.update(a,3090);
 check(gate.output.none());gate.update(a,3156);
 check(gate.output[62]&&gate.solo==1);
 gate.update(a,4357);check(gate.output.none());
 gate.update(a,4500);check(gate.output.none()&&gate.candidates==1);
 gate.reset();a.cancel();
 f.sample(.3f,.165f,62,a.now=5000);gate.update(a,5040);
 f.sample(0,.165f,62,a.now=5050);hit(a,7,64,5050);gate.update(a,5090);
 gate.update(a,5160);check(gate.output.none()&&gate.blocked==2);
}
}
