#include "../AirAim.h"
#include "../StablePointer.h"
#include <iostream>
#include <sstream>
#include <cassert>
using namespace desk;
int main(int argc,char** argv){
 if(argc!=2)return 2;
 std::ifstream in(argv[1]);if(!in)return 3;
 std::string line,tag;Hand hands[2];int64_t stamp[2]={-1,-1},motionAt=-1;
 AirAim::Pose side,pose;
 StablePointer stable;
 MotionPointer pointer;
 Plane::XY euro{};
 AirAim aim;
 bool mirror=true,turn=false;
 int lastSlot=-1;
 while(getline(in,line)){
  std::istringstream s(line);s>>tag;
  int64_t t;int view;
  if(tag=="TEST_BEGIN"){int v;s>>t>>v>>v>>mirror>>turn;}
  if(tag=="RESET"||tag=="PAUSE"||tag=="TEST_BEGIN"){
   aim.reset();side={};pose={};stable={};pointer={};lastSlot=-1;
  }
  if(tag=="FRONT"){
   double aspect;if(!(s>>t>>view>>aspect)||view<0||view>1)continue;
   for(auto& p:hands[view].p)s>>p.x>>p.y>>p.z;
   stamp[view]=s?t:-1;
  }
  if(tag=="TIP"){
   double x,y,q;int ok,bad;
   if(!(s>>t>>view>>x>>y>>q>>ok>>bad)||view<0||view>1)continue;
   (view?side:pose)=ok&&!bad&&stamp[view]==t?AirAim::Pose::read(t,hands[view],q):AirAim::Pose{};
  }
  if(tag=="MOTION"){
   int a,b,c;if(s>>t>>a>>b>>c>>euro.x>>euro.y)motionAt=t;
  }
  if(tag=="INDEX"){
   int n,slot,follow;std::string reason;
   if(s>>t>>n>>slot>>follow>>reason){
    if(n!=1||(lastSlot>=0&&slot!=lastSlot)){stable={};pointer={};aim.reset();}
    if(reason!="OK")aim.reset();
    lastSlot=slot;
   }
  }
  if(tag=="POINTER"){
   int k,held;double x,y;
   if(!(s>>t>>x>>y>>k>>held)||motionAt!=t||stamp[0]!=t)continue;
   auto h=hands[0];
   for(auto& p:h.p){
    if(turn){p.x=1-p.x;p.y=1-p.y;}
    if(mirror)p.x=1-p.x;
   }
   auto u=stable.update(t,euro,h);
   pointer.follow(t,u,false,held);
   aim.step(pose.t==t?pose:AirAim::Pose{},side,pointer.pos.x,pointer.pos.y,pointer.key+48,held);
   int result=aim.choose(pointer.key+48);
   std::cout<<t<<' '<<pointer.key+48<<' '<<result<<' '<<pointer.pos.x<<' '<<pointer.pos.y<<' '<<stable.bend<<' '<<stable.base<<'\n';
  }
  if(tag=="ON"){
   int k,m;int64_t frame;
   if(s>>t>>k>>m>>frame&&frame==pointer.stamp){
    auto note=aim.choose(pointer.key+48);
    if(note!=pointer.key+48){
     pointer.key=note-48;pointer.pending=-1;
     for(auto it=aim.samples.rbegin();it!=aim.samples.rend();++it)
      if(it->key==note){pointer.pos={it->x,it->y};break;}
    }
   }
  }
 }
}
