#include "../DeskRecognition.h"
#include <fstream>
#include <sstream>
#include <iostream>
#include <cassert>
using namespace desk;
// Replay observed tips in arrival order. Never feed recorded pitches,
// decisions, ON labels, or future side observations into the detector.
int main(int argc,char** argv){
 if(argc!=4)return 2;
 std::ifstream log(argv[1]),file(argv[2]);
 DeskSurface s;
 for(auto& p:s.a.p)assert(file>>p.x>>p.y);
 std::string token;assert(file>>s.a.playerAbove>>token);
 for(auto& p:s.b.p)assert(file>>p.x>>p.y);
 assert(s.a.valid()&&s.b.valid());
 s.ready=true;
 IndexTap tap;IndexSelection selection;SideReturn side;
 int slot=-1,hands=0,base=48,events=0,pairs=0,aligned=0,coverage=0;
 int64_t start=std::stoll(argv[3]),stamp=-1,aux=-1,clock=0;
 float sx=0,sy=0;IndexPose pose;std::string state,line;
 while(std::getline(log,line)){
  std::istringstream in(line);int64_t t;
  if(!(in>>token>>t)||t<start)continue;
  if(token=="RESET"||token=="PAUSE"){
   s.flush();tap.reset();selection.reset();side.reset();slot=-1;
  }else if(token=="R2S"){
   int ready,seen;in>>ready>>seen>>sx>>sy;aux=t;
  }else if(token=="SIDEPOSE"){
   int id;IndexPose p;in>>id>>p.y>>p.z;side.observe(p,id,t,sy);
  }else if(token=="S"){
   int age,n;in>>age>>n;
   if(n==1&&aux==t&&sx>0)s.push(true,t,{sx,sy});
   else{s.flush();side.reset();}
  }else if(token=="PIPE"){
   int a,b,c;in>>a>>b>>c;clock=t+a+b+c;
  }else if(token=="INDEX"){
   int next,f;in>>hands>>next>>f>>state;
   if(slot>=0&&next>=0&&slot!=next){tap.reset();selection.reset();side.reset();}
   slot=next;
  }else if(token=="LIFT"){
   in>>pose.y>>pose.z;stamp=t;
  }else if(token=="R2P"){
   int ready,seen;float x,y;in>>ready>>seen>>x>>y;
   if(!seen||hands!=1)s.flush();else s.push(false,t,{x,y});
   auto last=s.checked;s.check(clock);
   if(last!=s.checked){++pairs;aligned+=s.interpolated;}
   coverage+=s.height(clock)>=0;
   if(!seen||stamp!=t){
    selection.reset();side.reset();
    if(state=="TIP_OUT")tap.missTip(t);else tap.interrupt();
    continue;
   }
   bool held=tap.down(),air=!held&&s.above(clock);
   IndexObservation f{t,x,y,pose};
   auto pos=DeskLocation::project(s.a,s,f,base,!held);
   int raw=pos.raw;
   int key=pos.track(selection,s.a,base,t,held?tap.stroke.down:-1,air);
   auto d=recognize(tap,f,raw,key,selection.pending<0?-1:base+selection.pending,
                    s,hands==1,side.fresh(t),air);
   std::cout<<"key "<<t<<" "<<raw<<" "<<key<<" "<<d.wait<<"\n";
   if(tap.intent||tap.rejected)std::cout<<"intent "<<t<<" "<<tap.intent<<" height "<<s.height(t)<<" raw "<<raw<<"\n";
   if(d.onset){
    ++events;s.landed(t);side.evidence=-1;
    std::cout<<"on "<<t<<" "<<tap.stroke.down<<"\n";
   }
   if(tap.down()&&raw<0)tap.interrupt();
  }
 }
 std::cout<<"events "<<events<<" pairs "<<pairs<<" interpolated "<<aligned<<" estimates "<<coverage<<"\n";
 return pairs?0:1;
}
