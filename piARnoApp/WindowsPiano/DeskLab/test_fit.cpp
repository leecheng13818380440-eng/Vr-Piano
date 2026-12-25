#include "../DeskKeys.h"
#include "../DeskSurface.h"
#include <cassert>
#include <sstream>
#include <fstream>
#include <cstdio>
using namespace desk;
int main(int argc,char** argv){
 if(argc==3){
  std::ifstream log(argv[1]),config(argv[2]);
  Plane target;
  for(auto& p:target.p)assert(config>>p.x>>p.y);
  DeskSurface s;s.begin(true);s.step=1;
  auto initial=s.goal(target);
  int frames=0,empty=0;
  bool side=false;
  std::string line;
  while(std::getline(log,line)){
   std::istringstream row(line);
   std::string tag;int64_t t;int ready,seen;Plane::XY p;
   if(!(row>>tag>>t>>ready>>seen>>p.x>>p.y))continue;
   if(tag=="R2S"){side=seen;if(side)s.push(true,t,p);else{s.miss(true);++empty;}}
   if(tag!="R2P")continue;
   ++frames;
   if(seen)s.push(false,t,p);else s.miss(false);
   s.adapt(target,t,seen,side);
   if(s.dwell(target,t)&&s.capture(t)>0)break;
  }
  printf("Replay: %d main, %d missing side, target x %.3f -> %.3f, accepted %d\n",
   frames,empty,initial.x,s.goal(target).x,s.step>1);
  assert(frames>0);
 }

 for(bool fx:{true,false})for(bool fy:{true,false})for(bool top:{true,false}){
  int w=640,h=480;
  Plane q;q.playerAbove=top;
  q.p={{{.14,.50},{.81,.45},{.81,.80},{.14,.85}}};
  std::vector<unsigned char> frame(w*h*4,40);
  assert(!fitDesk(q,frame,w,h,fx,fy)&&q.p[0].x==.14);
  double c=top?.47:.72;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   if(((y/double(h)>c-.16*(x/double(w)-.5))==top)&&!(x>120&&x<184)){
    int i=((fy?h-y-1:y)*w+(fx?w-x-1:x))*4;
    frame[i]=frame[i+1]=frame[i+2]=170;
   }
  }
  assert(fitDesk(q,frame,w,h,fx,fy));
  for(int i:{0,1}){
   auto p=q.p[top?i:3-i];
   assert(std::abs(p.y-(c-.16*(p.x-.5)+(top?.025:-.025)))<.025);
  }
  if(top){
   Plane f;assert(frontDesk(f,frame,w,h,fx,fy));
   FrontFit lock;
   assert(!lock.add(f,f)&&!lock.add(f,f)&&lock.add(f,f));
   auto shifted=f;shifted.p[1].y+=.08;
   assert(!lock.add(f,shifted));
   std::vector<unsigned char> rail(w*h*4,0);
   std::fill(rail.begin()+w*4*210,rail.begin()+w*4*221,180);
   assert(!frontDesk(f,rail,w,h,fx,fy));
  }
  Plane::Projection pr(q);
  for(int i=0;i<14;i++){
   auto a=q.keyPoint(pr,i+.5,.8);
   assert(q.hit(a.x,a.y)==white[i]);
   if(hasBlack(i)){
    auto b=q.keyPoint(pr,i,.3);
    assert(q.hit(b.x,b.y)==white[i]-1);
   }
  }
 }
 for(bool flip:{false,true}){
  DeskSurface s;s.begin(flip);
  Plane a,b;
  b.p={{{.08,.3},{.88,.33},{.91,.7},{.03,.72}}};
  int64_t now=0;
  auto collect=[&](Plane::XY x,Plane::XY y){
   for(int j=0;j<5;++j){
    now+=115;s.push(false,now,x);s.push(true,now-10,y);
   }
   return s.capture(now);
  };
  assert(s.capture(0)==0);
  auto corners=[&](){
   for(int i=0;i<4;i++){
    int k=flip?i:3-i;assert(collect(a.p[k],b.p[k])==1);
   }
  };
  auto x=Plane::Projection(a).project(7,.5),y=Plane::Projection(b).project(7,.5);
  corners();assert(collect(x,b.p[1])<0&&!s.ready);
  corners();assert(collect(x,y)==1&&s.ready);
  for(int i=0;i<3;i++){
   now+=125;s.push(false,now,x);s.push(true,now-10,y);s.check(now);
   assert(!s.above(now));
  }
  for(double k:{1.,7.,13.}){
   auto u=Plane::Projection(a).project(k,.5);
   auto v=Plane::Projection(b).project(k+.22,.5);
   now+=150;s.landed(now);s.push(false,now,u);s.push(true,now,v);s.check(now);
   auto pr=Plane::Projection(a).inverse(s.corrected(u,now));
   assert(pr.x>k&&pr.x<k+.1);
   assert(s.corrected(u,now+200).x==u.x);
  }
  for(auto z:s.zones)assert(z.samples==1);
  DeskSurface autoFit;autoFit.begin(flip);
  auto target=autoFit.goal(a);
  for(int j=0;j<6;j++){
   now+=100;autoFit.push(false,now,target);autoFit.push(true,now,target);
  }
  assert(autoFit.dwell(a,now));assert(autoFit.capture(now)==1);
  assert(!autoFit.dwell(a,now));
  auto right=autoFit.goal(a);
  for(int j=0;j<9;j++){
   now+=100;autoFit.push(false,now,right);autoFit.miss(true);
   autoFit.adapt(a,now,true,false);assert(!autoFit.dwell(a,now));
  }
  auto inward=autoFit.goal(a);
  assert(inward.x<right.x&&autoFit.step==1);
  for(int j=0;j<6;j++){
   now+=100;autoFit.push(false,now,inward);autoFit.push(true,now,inward);
  }
  assert(autoFit.dwell(a,now)&&autoFit.capture(now)==1);
  assert(autoFit.step==2&&autoFit.goal(a).x<a.p[flip?2:1].x);
  y=Plane::Projection(b).project(7,.28);
  for(int i=0;i<2;i++){
   now+=125;s.push(false,now,x);s.push(true,now-10,y);s.check(now);
   assert(s.above(now)==(i==1));
  }
  assert(!s.above(now+250));
  x.y+=.04;s.push(false,now+30,x);assert(!s.above(now+30));
  s.flush();assert(!s.above(now));
  y=Plane::Projection(b).project(7,.15);
  now+=240;s.push(false,now,x);s.push(true,now,y);s.check(now);
  assert(s.above(now));
  x.y-=.04;s.push(false,now+20,x);assert(!s.above(now+20));
 }
 {
  DeskSurface s;s.a=s.b=Plane{};s.ready=true;
  Plane::Projection pr(s.a);
  auto l=pr.project(7,.42),r=pr.project(7,.58);
  Plane::XY mid{(l.x+r.x)/2,(l.y+r.y)/2};
  s.push(false,100,l);s.push(true,120,mid);s.push(false,140,r);
  s.check(150);assert(s.interpolated&&s.paired==120&&s.residual<.001);
  assert(s.height(310)<0&&!s.nearLanding(310));
  s.flush();s.push(false,200,l);s.push(true,260,mid);s.push(false,320,r);
  s.check(335);assert(!s.interpolated&&s.paired<0);
  s.flush();s.push(false,400,mid);s.push(true,400,mid);s.check(401);
  assert(s.nearLanding(401));
  s.push(false,430,l);assert(s.height(430)>.2);
  s.flush();assert(s.height(440)<0);
 }
 puts("PASS causal alignment, relative lift, long gaps, expired anchors");
 puts("PASS paired plane, flipped view, bad center, raised finger, movement, stale side");
 puts("PASS desk edge, partial obstruction, blank frame, flips, 24 keys");
}
