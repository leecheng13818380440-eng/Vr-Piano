#include "../DeskKeys.h"
#include "../FrontMotion.h"
#include <sstream>
#include <map>
#include <iostream>
#include <cassert>
using namespace desk;
using XY=Plane::XY;
struct Frame{Hand h;double aspect=0;bool lock=false;};
int main(int argc,char** argv){
 IndexBone test;Hand hand;
 hand.p[5].x=.2f;hand.p[8].x=.4f;
 assert(test.reject(10,hand.p,1)&&!test.reject(30,hand.p,1));
 EuroCursor e;e.update(0,{.1,.1});assert(e.update(300,{.8,.7}).x==.8);
 for(int i=1;i<argc;i++){
  std::map<int64_t,Frame> frames;
  std::ifstream f(argv[i]);if(!f)return 2;
  std::string line,tag;int64_t t;int view;
  while(getline(f,line)){
   std::istringstream s(line);s>>tag>>t;
   if(tag=="FRONT"&&s>>view&&!view){
    auto& a=frames[t];s>>a.aspect;
    for(auto& p:a.h.p)s>>p.x>>p.y>>p.z;
    if(!s)a.aspect=0;
   }else if(tag=="POINTER"){
    double x,y;int key,held;
    if(s>>x>>y>>key>>held)frames[t].lock=held;
   }
  }
  f.clear();f.seekg(0);
  FrontMotion m[2];MotionPointer ptr[3];
  while(getline(f,line)){
   std::istringstream s(line);s>>tag>>t;
   if(tag=="RESET"||tag=="PAUSE"){for(auto& a:m)a={};for(auto& a:ptr)a={};}
   if(tag=="INDEX"){int count;if(s>>count&&count!=1)for(auto& a:ptr)a={};}
   XY p,q;int suspect;
   if(tag!="CURSOR"||!(s>>view>>p.x>>p.y>>q.x>>q.y>>suspect)||view)continue;
   auto& a=frames[t];
   bool bad=a.aspect&&m[1].bone.reject(t,a.h.p,a.aspect);
   std::cout<<i<<' '<<t<<' '<<p.x<<' '<<p.y<<' '<<(a.aspect>0)<<' '<<bad<<' '<<a.lock;
   for(int k=0;k<3;k++){
    XY r=k?m[k-1].update(t,p,k==2&&bad):q;
    bool skip=k?m[k-1].blocked:(suspect&&std::abs(p.x-q.x)>.038);
    if(!skip){if(k)ptr[k].follow(t,r,false,a.lock);else ptr[k].update(t,r,false,a.lock);}
    std::cout<<' '<<r.x<<' '<<r.y<<' '<<ptr[k].key<<' '<<skip;
   }
   std::cout<<' '<<locate(float(std::clamp((p.x-.1)*17.5,.04,13.96)),1-(p.y-.34)/.5<Plane::depth)<<'\n';
  }
 }
}
