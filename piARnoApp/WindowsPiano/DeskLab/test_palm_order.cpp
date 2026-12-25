#include "../DeskKeys.h"
#include "../FrontMotion.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <sstream>
#include <map>
using namespace desk;
int main(int argc,char** argv){
 for(int sign:{-1,1}){
  PalmOrder order;
  for(int t=0;t<100;t+=20)assert(order.accept(t,sign*.17));
  for(int t=100;t<300;t+=20)assert(!order.accept(t,-sign*.14));
  assert(order.accept(300,sign*.16));
  assert(!order.accept(320,-sign*.15));
  assert(order.accept(600,-sign*.16));
  assert(order.accept(1000,sign*.17));
 }
 MotionPointer p;
 auto move=[&](int t,double x,double y){p.follow(t,{.10+x/17.5,.34+(1-y)*.5},false,false);};
 move(0,7.8,.96);move(150,8.006,.96);move(180,8.006,.96);
 assert(p.key==12&&p.pos.x<8);
 move(210,8.15,.96);move(240,8.15,.96);assert(p.key==14);
 move(270,8.0,.3);move(300,8.0,.3);assert(p.key==13);
 std::cerr<<"PASS mirror, reversal, recovery, seams and black key\n";
 if(argc<2)return 0;
 // Use accepted cursor samples as recorded, upstream detector not replayed.
 std::ifstream file(argv[1]);if(!file)return 2;
 std::string line,tag;
 PalmOrder order;
 MotionPointer ptr;
 FrontMotion motion;
 std::map<int64_t,bool> rejected;
 int lastSlot=-1;
 while(getline(file,line)){
  std::istringstream s(line);int64_t t;int view;
  if(!(s>>tag>>t))continue;
  if(tag=="RESET"||tag=="PAUSE"){ptr={};motion={};order={};lastSlot=-1;}
  if(tag=="FRONT"&&s>>view&&!view){
   double aspect;Hand h;s>>aspect;
   for(auto& v:h.p)s>>v.x>>v.y>>v.z;
   if(s&&!order.accept(t,h.p[5].x-h.p[17].x)){
    rejected[t]=true;std::cout<<"REJECT "<<t<<'\n';
   }
  }
  if(tag=="CURSOR"&&s>>view&&!view&&!rejected[t]){
   Plane::XY xy;if(s>>xy.x>>xy.y)motion.update(t,xy,false);
  }
  if(tag=="INDEX"){
   int count,slot;if(!(s>>count>>slot))continue;
   if(count!=1||(lastSlot>=0&&slot!=lastSlot))ptr={};
   if(count>1||t-motion.gate.stamp>160)motion={};
   lastSlot=slot;
  }
  if(tag=="POINTER"&&!rejected[t]&&motion.gate.stamp==t&&!motion.blocked){
   int k,held;double x,y;if(!(s>>x>>y>>k>>held))continue;
   ptr.follow(t,motion.euro.pos,false,held);
   std::cout<<"OUT "<<t<<' '<<ptr.pos.x<<' '<<ptr.key+48<<'\n';
  }
 }
}
