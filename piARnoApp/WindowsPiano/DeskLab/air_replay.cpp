#include "../AirAim.h"
#include <iostream>
#include <sstream>
#include <cassert>
using namespace desk;
int main(int argc,char** argv){
 AirAim aim;
 for(int t=0;t<=120;t+=30)aim.step({t,1,1,1},{t,1,1,1},t==120?6.91:7.1,t==120?.8:.6,t==120?59:60,false);
 assert(aim.choose(59)==60&&aim.choose(59,0)==59);
 aim.step({160,1,1,1},{},7,.8,60,true);
 assert(aim.samples.empty());
 if(argc!=2)return 2;
 std::ifstream in(argv[1]);if(!in)return 3;
 std::string line,tag;Hand hands[2];int64_t stamp[2]={-1,-1};
 AirAim::Pose side,mainPose;
 while(getline(in,line)){
  std::istringstream s(line);s>>tag;
  int64_t t;int view;
  if(tag=="RESET"||tag=="PAUSE"||tag=="TEST_BEGIN"){aim.reset();side={};mainPose={};}
  if(tag=="INDEX"){int n;std::string reason;int slot,follow;if(s>>t>>n>>slot>>follow>>reason&&(n!=1||reason!="OK"))aim.reset();}
  if(tag=="FRONT"){
   double aspect;if(!(s>>t>>view>>aspect)||view<0||view>1)continue;
   for(auto& p:hands[view].p)s>>p.x>>p.y>>p.z;
   stamp[view]=s?t:-1;
  }
  if(tag=="TIP"){
   double x,y,q;int ok,bad;
   if(!(s>>t>>view>>x>>y>>q>>ok>>bad)||view<0||view>1)continue;
   (view?side:mainPose)=ok&&!bad&&stamp[view]==t?AirAim::Pose::read(t,hands[view],q):AirAim::Pose{};
  }
  if(tag=="POINTER"){
   int k,held;double x,y;
   if(!(s>>t>>x>>y>>k>>held))continue;
   aim.step(mainPose.t==t?mainPose:AirAim::Pose{},side,x,y,k,held);
   int chosen=aim.choose(k);
   std::cout<<"AIM "<<t<<' '<<k<<' '<<chosen<<' '<<aim.paired<<' '<<aim.predicted<<' '<<aim.movement;
   for(int m:{8,9,11})std::cout<<' '<<aim.choose(k,m);
   std::cout<<'\n';
  }
 }
}
