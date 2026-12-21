#pragma once
#include "DeskKeys.h"
namespace desk {
// Frame times are host arrival times, not synchronized exposures. Match
// independent lift/return events rather than triangulating uncalibrated rays.
struct PairGate {
 struct Contact {
  int64_t witness=-1000, stroke=-1000, deadline=0;
  int key=-1;
  bool passed=false;
 };
 std::array<Contact,10> contacts{};
 int candidates=0,confirmed=0,blocked=0;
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
   if(f.down<0)continue;
   if(c.stroke!=f.lastOn){
    c.stroke=f.lastOn;c.deadline=now+65;c.key=f.down;
    ++candidates;record("RAW");
   }
   if(c.key<0)continue;
   if(!c.passed){
    if(now<=c.deadline&&std::abs(c.witness-c.stroke)<=85){
     ++confirmed;c.passed=true;record("PAIR");c.witness=-1000;
    }else if(now>=c.deadline){
     ++blocked;record("DROP");c.key=-1;
    }
   }
   if(c.passed)output.set(c.key);
  }
 }
};
inline void testPair(){
 PairGate gate;Engine a,b;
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
}
}
