// Portable. Windows: cl /EHsc /std:c++17 /utf-8 test_metric.cpp
#include "../DeskKeys.h"
#include "../DeskPaper.h"
#include <sstream>
#include "../CameraTiming.h"
#include <cstdio>
#include <cstdlib>
#include <random>
#include <vector>
using namespace desk;
using XY=Plane::XY;
#define CHECK(x) do{if(!(x)){std::printf("FAIL line %d: %s\n",__LINE__,#x);std::exit(1);}}while(0)
using V=std::array<double,3>;
static V sub(V a,V b){return {a[0]-b[0],a[1]-b[1],a[2]-b[2]};}
static double dot(V a,V b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
static V cross(V a,V b){return {a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]};}
static V unit(V a){double n=std::sqrt(dot(a,a));return {a[0]/n,a[1]/n,a[2]/n};}
// Independent pinhole camera. Millimetres, desk at z=0, x along the keys.
struct Lens {
 V eye,r,d,f;double hfov,aspect;bool mirror;
 Lens(V e,V at,double fov,bool m=false):eye(e),hfov(fov),aspect(16./9),mirror(m){
  f=unit(sub(at,e));r=unit(cross(f,{0,0,1}));d=cross(f,r);
 }
 XY see(V p)const{
  auto q=sub(p,eye);double z=dot(q,f),k=.5/std::tan(hfov*3.14159265358979/360);
  double u=.5+k*dot(q,r)/z,v=.5+k*aspect*dot(q,d)/z;
  return {mirror?1-u:u,v};
 }
};
constexpr double key=23.5,deep=140; // 14 white keys by a real key depth
static V table(double u,double v,double h=0){return {(u-7)*key,(v-.5)*deep,h};}
// Corner order is that of Plane: u=0..14, v=0..1.
static Plane corners(const Lens& c,std::mt19937* g=nullptr,double px=0){
 std::normal_distribution<double> n(0,px?px:1);
 Plane p;int i=0;
 for(auto uv:std::array<XY,4>{{{0,0},{14,0},{14,1},{0,1}}}){
  p.p[i]=c.see(table(uv.x,uv.y));
  if(g){p.p[i].x+=n(*g)/1280;p.p[i].y+=n(*g)/720;}
  ++i;
 }
 return p;
}
// Player side is v=1 here: the camera faces the player from across the desk.
static Lens rig(double x,double fov,double elev=40,double dist=450,double toe=0,bool m=false){
 double a=elev*3.14159265358979/180;
 return Lens({x,dist*std::cos(a),dist*std::sin(a)},{x*(1-toe),0,0},fov,m);
}
static Plane flip(Plane p){std::swap(p.p[0],p.p[1]);std::swap(p.p[3],p.p[2]);return p;}
static bool solid(const Plane& p){return p.valid();}
static void clocks(){
 std::mt19937 g(3);std::exponential_distribution<double> late(1/9.);
 SampleClock c;double worst=0,raw=0;int64_t last=-1;
 for(int i=0;i<3000;i++){
  double t=1000+i*16.6667,delay=5+std::min(60.,late(g));
  auto arrival=int64_t(t+delay),out=c.map(int64_t((i*16.6667*1.00005+77)*1e4),arrival);
  CHECK(out>last&&out<=arrival+1);last=out;
  if(i>60){worst=std::max(worst,std::abs(out-(t+5)));raw=std::max(raw,arrival-(t+5));}
 }
 CHECK(worst<4&&raw>30);
 // Restarted stream, missing times, and a driver that repeats one time.
 auto out=c.map(5,900000);CHECK(out==900000);
 CHECK(c.map(-1,900020)==900020);
 SampleClock z;int64_t t=100;for(int i=0;i<200;i++,t+=16)CHECK(z.map(0,t)==t);
 std::printf("PASS sample clock: arrival jitter %.0f ms -> %.1f ms\n",raw,worst);
}
static void frames(){
 CHECK(sideBySide(2560,720)&&sideBySide(2560,800)&&sideBySide(1280,480)&&sideBySide(3840,1080));
 CHECK(!sideBySide(1280,720)&&!sideBySide(1920,1080)&&!sideBySide(640,360)&&!sideBySide(2560,1080)&&!sideBySide(1600,1200));
 CHECK(stereoRank(2560,720,60,true)>stereoRank(2560,720,30,false));
 CHECK(stereoRank(2560,720,60,false)>stereoRank(2560,720,60,true));
 CHECK(stereoRank(2560,720,60,true)>stereoRank(1280,480,60,true));
 CHECK(stereoRank(1920,1080,60,false)<0);
 std::vector<unsigned char> f(8*3*4),l(4*3*4),r(4*3*4);
 for(int y=0;y<3;y++)for(int x=0;x<8;x++)for(int c=0;c<4;c++)f[4*(y*8+x)+c]=(unsigned char)(y*40+x*4+c);
 splitStereo(f.data(),8,3,l.data(),r.data());
 for(int y=0;y<3;y++)for(int x=0;x<4;x++)for(int c=0;c<4;c++)
  CHECK(l[4*(y*4+x)+c]==y*40+x*4+c&&r[4*(y*4+x)+c]==y*40+(x+4)*4+c);
 std::puts("PASS stereo frame detection, ranking and split");
}
static void exact(){
 int n=0;
 for(double fov:{58.,67.2,84.})for(double elev:{30.,40.,60.})for(double B:{60.,120.,300.})for(double toe:{0.,1.})for(bool m:{false,true}){
  if(B>120&&toe==0)continue;
  Lens a=rig(-B/2,fov,elev,560,toe,m),b=rig(B/2,fov,elev,560,toe,m);
  Plane pa=corners(a),pb=corners(b);
  // The app always orders corners left to right as seen in the image.
  bool turned=!solid(pa);if(turned){pa=flip(pa);pb=flip(pb);}
  CHECK(solid(pa)&&solid(pb));
  DeskMetric k;CHECK(k.configure(pa,pb,a.aspect,b.aspect,fov));
  CHECK(std::abs(k.depth-deep/key)<1e-6&&std::abs(k.baseline-B/key)<1e-6);
  CHECK(std::abs(k.cam[0].height*key-a.eye[2])<1e-6);
  int64_t t=1000;
  for(double u:{.4,3.5,7.,13.6})for(double v:{.1,.5,.9})for(double h:{0.,3.,10.,30.}){
   t+=500;k.push(1,t,b.see(table(u,v,h)));CHECK(k.push(0,t,a.see(table(u,v,h))));
   CHECK(std::abs(k.height*key-h)<1e-6&&k.residual<1e-6);
   auto q=k.keyboard(a.see(table(u,v,h)),t);
   CHECK(std::abs(q.x-(turned?14-u:u))<1e-6&&std::abs(q.y-v)<1e-6);n++;
  }
 }
 std::printf("PASS exact position and height, %d points, mirrored and toed-in views\n",n);
}
static void timing(){
 Lens a=rig(-60,67.2,40,560),b=rig(60,67.2,40,560);bool turned=!corners(a).valid();
 auto fix=[&](Plane p){return turned?flip(p):p;};
 // 0.4 m/s sideways sweep on the desk, side camera exposed 14 ms later.
 auto at=[&](int64_t t){return table(2+.4*(t-1000)/key,.5,0);};
 DeskMetric k;CHECK(k.configure(fix(corners(a)),fix(corners(b)),a.aspect,b.aspect,67.2));
 double aligned=0,naive=0;int n=0;
 for(int i=0;i<12;i++){
  int64_t t=1000+33*i;
  if(k.push(0,t,a.see(at(t)))){aligned=std::max(aligned,std::abs(k.height));n++;}
  double h,miss;if(k.solve(k.desk(0,a.see(at(t))),k.desk(1,b.see(at(t+14))),h,miss))naive=std::max(naive,std::abs(h));
  k.push(1,t+14,b.see(at(t+14)));
 }
 CHECK(n>=9&&aligned*key<.2&&naive*key>5);
 // Lost side view: fall back to the desk projection, never keep a height.
 CHECK(k.fresh(k.at+100)&&!k.fresh(k.at+200)&&!k.raised(k.at+200,.1));
 // Swapped or moved camera is refused.
 Plane bad=fix(corners(b));bad.p[2].y=std::min(.99,bad.p[2].y+.22);
 DeskMetric w;bool ok=w.configure(fix(corners(a)),bad,a.aspect,b.aspect,67.2);
 CHECK(!ok);
 DeskMetric same;CHECK(!same.configure(fix(corners(a)),fix(corners(a)),a.aspect,a.aspect,67.2));
 std::printf("PASS timing: height error on a sweep %.1f mm unaligned, %.2f mm aligned. Bad corner %s\n",naive*key,aligned*key,ok?"accepted":"refused");
}
// Tap at a known key with noisy landmarks, noisy corners and a wrong lens
// value. This measures geometry only. It is not a real player's accuracy.
static void noise(){
 std::puts("noise simulation, 450 mm away, 40 deg, finger 0-20 mm above the desk");
 std::puts("  view      base   tip px corner px fov err | height mm | wrong key: main only, midpoint, metric");
 struct Case{double w,B,px,corner,fov;};
 for(auto c:{Case{640,60,2,2,0},Case{1280,60,2,2,0},Case{1280,120,2,2,0},Case{1280,120,1,1,0},Case{1280,120,2,2,4},Case{1280,120,2,2,-4},Case{1280,120,2,4,0}}){
  std::mt19937 g(11);std::normal_distribution<double> e(0,c.px);std::uniform_real_distribution<double> r(0,1);
  int bad[3]={},all=0,refused=0,good=0;double sum=0;
  for(int s=0;s<150;s++){
   Lens a=rig(-c.B/2,76),b=rig(c.B/2,76);bool turned=!corners(a).valid();
   auto fix=[&](Plane p){return turned?flip(p):p;};
   double scale=1280/c.w;
   Plane pa=fix(corners(a,&g,c.corner*scale)),pb=fix(corners(b,&g,c.corner*scale));
   DeskMetric k;if(!k.configure(pa,pb,a.aspect,b.aspect,76+c.fov)){refused++;continue;}
   int64_t t=1000;
   for(int i=0;i<120;i++){
    double u=.3+13.4*r(g),v=.08+.84*r(g),h=20*r(g);
    auto p=table(u,v,h);auto x=a.see(p),y=b.see(p);
    x.x+=e(g)/c.w;x.y+=e(g)/(c.w*9/16);y.x+=e(g)/c.w;y.y+=e(g)/(c.w*9/16);
    t+=500;k.push(1,t,y);bool got=k.push(0,t,x);
    auto name=[&](XY q){return locate(float(q.x),q.y<Plane::depth);};
    int truth=name({turned?14-u:u,v});
    auto q=k.desk(0,x),o=k.desk(1,y);q.y/=k.depth;o.y/=k.depth;
    bad[0]+=name(q)!=truth;bad[1]+=name({(q.x+o.x)/2,(q.y+o.y)/2})!=truth;
    bad[2]+=name(k.keyboard(x,t))!=truth;all++;
    if(got)++good;
    if(got)sum+=(k.height*key-h)*(k.height*key-h);
   }
  }
  CHECK(all>1000&&good>0);
  std::printf("  %4.0f px  %3.0f mm   %3.0f    %3.0f    %+3.0f    |   %4.1f    |   %4.1f%%  %4.1f%%  %4.1f%%   refused %d/150 pairs failed %d/%d\n",
   c.w,c.B,c.px,c.corner,c.fov,std::sqrt(sum/good),100.*bad[0]/all,100.*bad[1]/all,100.*bad[2]/all,refused,all-good,all);
  if(c.w==1280&&c.B==120)CHECK(bad[2]<bad[0]&&bad[2]<bad[1]);
 }
}

static void paperTest(){
 Lens l=rig(-55,67.2,42,560,0,true),r=rig(55,67.2,42,560,0,true);
 auto point=[](XY p,double z=0)->V{return {p.x-148.5,p.y-105,z};};
 a4::Model m;
 for(int i:{0,1}){
  Plane p;int j=0;
  for(int k:{2,0,3,1})p.p[j++]=(i?r:l).see(point(a4::goals[k]));
  CHECK(m.views[i].fit(p,16./9,67.2));CHECK(m.views[i].error<.001);
  CHECK(!a4::View{}.fit(Plane{{p.p[0],p.p[0],p.p[2],p.p[3]}},16./9,67.2));
 }
 DeskMetric k;CHECK(m.baseline(k,16./9,16./9));
 CHECK(std::abs(k.baseline*a4::unit-110)<.01);
 XY finger{185,85};
 for(int t:{900,930}){
  k.push(0,t,l.see(point(finger,32)));CHECK(k.push(1,t,r.see(point(finger,32))));
  CHECK(std::abs(k.height*a4::unit-32)<.01);
  CHECK(std::abs(k.point.x*a4::unit-finger.x)<.01);
 }
 CHECK(k.raised(940,1)&&!k.fresh(929));
 k.push(0,960,l.see(point(finger,32)));CHECK(!k.push(1,960,r.see(point({10,190}))));
 CHECK(k.rejected&&!k.raised(961,1)&&!k.fresh(961));
 int revision=k.revision;
 CHECK(m.baseline(k,16./9,16./9)&&k.revision==revision);
 CHECK(!m.baseline(k,0,16./9)&&k.revision>revision);
 m.views[0].fov=12;CHECK(!m.baseline(k,16./9,16./9));
 m.views[0].fov=67.2;CHECK(m.baseline(k,16./9,16./9));
 CHECK(!DeskMetric::inside({-.01,.4})&&!DeskMetric::inside({14,.4})&&!DeskMetric::inside({7,1.01})&&DeskMetric::inside({0,0}));
 std::vector<a4::Sample> samples;
 for(int j=0;j<10;j++)for(int i=0;i<16;i++)samples.push_back({{i*18.,j*20.},5+i*.18-j*.4+(i==1?25:0),0});
 CHECK(m.learnZero(samples));CHECK(m.noise<.1);
 CHECK(std::abs(m.eval(m.zero,{100,100})-4)<.01);
 for(auto& s:samples)s.p.y*=.1;
 CHECK(!m.learnZero(samples));
 std::array<XY,4> seen;
 for(int i=0;i<4;i++){
  auto p=a4::goals[i];seen[i]={p.x-9,p.y+5};
 }
 CHECK(m.learnFix(seen));CHECK(m.before>10&&m.after<.01);
 CHECK(a4::distance(m.fix({50,50}),{59,45})<.01);
 std::stringstream f;m.write(f,"rig");
 a4::Model copy;CHECK(copy.read(f,"rig")&&copy.baseline(k,16./9,16./9));
 f.seekg(0);CHECK(!copy.read(f,"other"));
 seen[0].x+=80;CHECK(!m.learnFix(seen));
 a4::Dwell dwell;XY result{};
 for(int i=0;i<17;i++)CHECK(!dwell.add({{5,5},3,i*40},{0,0},result));
 CHECK(dwell.add({{5,5},3,680},{0,0},result));
 for(int i=0;i<8;i++){
  bool ok=dwell.add({{4.+(i%2),3},1,2000+95*i+(i>3?90:0)},{0,0},result);
  CHECK(ok==(i==7));
 }
 for(int i=0;i<13;i++)CHECK(!dwell.add({{double(i),0},1,3000+60*i},{0,0},result));
 for(int i=0;i<12;i++)CHECK(!dwell.add({{38,0},0,5000+80*i},{0,0},result));
 using D=a4::Drift;D drift;D::Image im;
 im.h=360;im.y.resize(640*360);
 std::mt19937 g(15);for(auto& y:im.y)y=(unsigned char)g();
 CHECK(drift.start(im,m.views[0].plane)&&drift.check(im)==D::Stable);
 auto moved=im;
 std::copy(im.y.begin(),im.y.end()-10,moved.y.begin()+10);
 CHECK(drift.check(moved)==D::Uncertain&&drift.check(moved)==D::Moved);
 std::fill(moved.y.begin(),moved.y.end(),125);
 for(int i=0;i<4;i++)CHECK(drift.check(moved)==D::Uncertain);
 CHECK(drift.check(moved)==D::Obscured&&drift.check(im)==D::Stable);
 std::puts("PASS A4 pose, invalid pair, bounds, zero, displacement, profile, dwell, drift and occlusion");
}
int main(){paperTest();clocks();frames();exact();timing();noise();std::puts("ALL PASS");}
