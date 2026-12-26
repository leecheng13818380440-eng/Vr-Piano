#include "../DeskKeys.h"
#include "../DeskNV12.h"
#include "../DeskSurface.h"
#include "../FrontTrack.h"
#include <cassert>
#include <sstream>
#include <fstream>
#include <cstdio>
using namespace desk;
int main(int argc,char** argv){
 {
  HandScan scan;Observation obs;obs.ms=100;obs.count=1;obs.aspect=16.f/9;
  for(auto& p:obs.hands[0].p)p={.2f,.4f,0};
  obs.hands[0].p[8].x=.7f;scan.observe(obs);assert(scan.width(120)==448);
  obs.hands[0].p[8].x=.6f;scan.observe(obs);assert(scan.width(120)==512);
  obs.hands[0].p[8].x=.99f;scan.observe(obs);assert(scan.width(120)==640);
  obs.count=2;scan.observe(obs);assert(!scan.local(120));
  std::vector<unsigned char> src(1280*1080),dst(640*360*4);
  unsigned seed=31;
  for(auto& v:src)v=(seed=1664525u*seed+1013904223u)>>24;
  convertDeskNV12(src.data(),dst.data());
  for(int i=0;i<640*360;i++){
   auto row=src.data()+i/640*2560+i%640*2;
   auto uv=src.data()+1280*720+2*i;
   int l=298*((row[0]+row[1]+row[1280]+row[1281]+2)/4-16);
   int u=uv[0]-128,v=uv[1]-128;
   int j=i*4;
   for(int c:{l+516*u,l-100*u-208*v,l+409*v})assert(dst[j++]==std::clamp((c+128)>>8,0,255));
   assert(dst[j]==255);
  }
  dst.resize(1280*720*4);
  convertDeskNV12(src.data(),dst.data(),true);
  for(int i=0;i<1280*720;i++){
   auto uv=src.data()+1280*720+1280*(i/2560)+(i%1280&~1);
   int l=298*(src[i]-16),u=uv[0]-128,v=uv[1]-128,j=i*4;
   for(int c:{l+516*u,l-100*u-208*v,l+409*v})assert(dst[j++]==std::clamp((c+128)>>8,0,255));
   assert(dst[j]==255);
  }
  puts("PASS NV12 exact BGRA at 640 and 1280 and adaptive single-hand inputs");
 }
 {
  PianoPointer mouse;
  int64_t t=0;
  for(int i=0;i<14;i++){
   auto point=[&](double u,double y,bool flip=false){
    for(int n=0;n<2;n++)mouse.update(t+=33,{.1+u/17.5,y},flip,false);
   };
   point(i+.5,.42);assert(mouse.key==white[i]);
   mouse.update(t+=33,{.95,.8},false,true);assert(mouse.key==white[i]);
   if(hasBlack(i)){
    point(i,.74);assert(mouse.key==white[i]-1);
    point(i,.42,true);assert(mouse.key==white[i]-1);
   }
  }
  mouse.update(t+=200,{.95,.4},false,false);assert(mouse.key==23);
  mouse.update(t+=33,{.1,.4},false,false);assert(mouse.key==23);
  mouse.update(t+=33,{.1,.4},false,false);assert(mouse.key==0);
  puts("PASS screen pointer, 24 notes, lock, seam and reversal");
 }
 {
  FrontTrack m,s;
  FrontTrack::Features model{4.958,-4.894,-3.567,-8.276,-1.291,-1.156};
  std::array<FrontTrack::Joint,21> pts{};
  pts[5]={.35,.45,0};pts[17]={.65,.45,0};
  pts[6]={.45,.5,0};pts[7]={.45,.59,0};pts[8]={.45,.662,0};
  m.update(pts,1,100,model);assert(m.accepted);
  for(auto& p:pts)p.x+=.005;
  m.update(pts,1,135,model);auto held=m.tip.x;
  pts[8].x=.9;m.update(pts,1,170,model);
  assert(m.accepted&&m.outlier&&std::abs(m.tip.x-held)<.12);
  pts[8].x=.51;m.update(pts,1,205,model);assert(m.accepted&&!m.outlier);
  Plane a=frontSeed();Plane::Projection pr(a);
  s=m;
  for(int i=0;i<5;i++){m.palm[i]=pr.project(i+3,.3);s.palm[i]=pr.project(i+4,.3);}
  FrontStereo st;
  assert(st.solve(m,s,a,a)&&std::abs(st.z)<1e-6);
  m.tip=pr.project(7,.7);s.tip=pr.project(8,.7);
  assert(st.solve(m,s,a,a)&&std::abs(st.z-1)<1e-6);
  assert(std::abs(st.mainX-7)<1e-6&&std::abs(st.sideX-8)<1e-6);
  assert(std::abs(st.x-7.5)<1e-6&&std::abs(st.y-.7)<1e-6);
  assert(st.at==m.stamp);
  s.stamp+=55;assert(!st.solve(m,s,a,a));
  s.stamp=m.stamp;s.tip=pr.project(7,.3);assert(!st.solve(m,s,a,a));
  puts("PASS joints, motion, outlier, disparity, asynchronous and inconsistent pairing");
 }
 {
  FrontCursor c;
  c.update(0,{.4,.3});
  assert(c.update(40,{.7,.4}).x==.4&&c.suspect);
  assert(c.update(80,{.4,.3}).x==.4&&!c.suspect);
  c.update(120,{.6,.3});
  auto x=c.update(160,{.61,.3}).x;
  assert(x>.4&&x<=.467);
  for(int t=200;t<=320;t+=40)c.update(t,{.61,.3});
  assert(c.pos.x>.58&&c.visible(450)&&!c.visible(481));
  FrontPair history;
  FrontTrack q;q.accepted=true;q.stamp=100;history.push(q);
  q.stamp=155;history.push(q);
  assert(history.nearest(120)->stamp==100&&!history.nearest(200));
  q.outlier=true;history.push(q);assert(!history.nearest(155));
  Plane plane=frontSeed();Plane::Projection pr(plane);
  IndexSelection sel;
  for(int i=0;i<5;i++){
   auto pt=pr.project(i==0?7.5:8.5,.1);
   sel.update(plane,i*33,pt.x,pt.y,-1,true);
   if(i<3)assert(sel.stable==12);
  }
  assert(sel.stable==14);
  assert(c.update(600,{.2,.4}).x==.2);
  DeskSurface r;r.robust=true;
  Plane::XY v;
  for(int i=0;i<=8;i++)r.push(false,i*60,{i==4?.75:.5,.5});
  assert(r.stable(r.main,480,v)&&v.x==.5);
  r.push(false,520,{.7,.5});
  assert(!r.stable(r.main,520,v));
  r.flush();
  for(int i=0;i<=8;i++)r.push(false,i*60,{.4+i*.012,.5});
  assert(!r.stable(r.main,480,v));
 }
 if(argc==2){
  std::ifstream input(argv[1]);std::string line;
  FrontCursor cursor;Plane::XY old{},now{};
  int64_t last=-1;int before=0,after=0,n=0,out=0;
  while(std::getline(input,line)){
   std::istringstream row(line);std::string tag;int64_t t;int aux;
   if(!(row>>tag>>t>>aux)||aux)continue;
   if(tag=="TIP"){
    double x,y,quality;int accepted,bad;
    if(row>>x>>y>>quality>>accepted>>bad)out=bad;
   }
   if(tag!="CURSOR")continue;
   Plane::XY p,shown;
   if(!(row>>p.x>>p.y>>shown.x>>shown.y))continue;
   auto next=out?cursor.pos:cursor.update(t,p);
   if(last>=0&&t-last<=60){
    ++n;before+=DeskSurface::distance(old,shown)>.10;
    after+=DeskSurface::distance(now,next)>.10;
   }
   last=t;old=shown;now=next;
  }
  printf("main <=60ms samples %d steps >0.10 recorded %d replay %d\n",n,before,after);
  for(auto tag:{"R2P","R2S"}){
   std::ifstream log(argv[1]);std::string line;
   FrontCursor c;Plane::XY prev{},shown{};
   std::vector<double> a,b;
   int raw=0,filtered=0,n=0;int64_t prior=-1;
   bool third=false;
   while(std::getline(log,line)){
    std::istringstream row(line);std::string type;int64_t t;
    if(!(row>>type>>t))continue;
    if(type=="CALVIEW"){int step;if(row>>step)third=step==3;}
    if(third&&type=="PAUSE")break;
    if(!third||type!=tag)continue;
    int ready,seen;Plane::XY p;
    if(!(row>>ready>>seen>>p.x>>p.y)||!seen)continue;
    auto xy=c.update(t,p);
    if(prior>=0&&t-prior<150){
     a.push_back(DeskSurface::distance(prev,p));b.push_back(DeskSurface::distance(shown,xy));
     ++n;raw+=DeskSurface::distance(prev,p)>.10;
     filtered+=DeskSurface::distance(shown,xy)>.10;
    }
    prior=t;prev=p;shown=xy;
   }
   printf("%s transitions %d large jumps raw %d displayed %d\n",tag,n,raw,filtered);
   if(n){
    std::sort(a.begin(),a.end());std::sort(b.begin(),b.end());
    printf("median %.5f -> %.5f, p95 %.5f -> %.5f\n",a[n/2],b[n/2],a[n*95/100],b[n*95/100]);
   }
  }
 }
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
