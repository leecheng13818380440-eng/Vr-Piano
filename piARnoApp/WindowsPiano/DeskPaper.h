#pragma once
#include "DeskMetric.h"
#include <istream>
#include <ostream>
#include <string>

namespace desk {
namespace a4 {
using XY=Plane::XY;
using Vec=std::array<double,3>;
constexpr double width=297,depth=210,unit=width/14;
constexpr XY goals[]={{0,0},{width,0},{width,depth},{0,depth}};
inline double distance(XY a,XY b){return std::hypot(a.x-b.x,a.y-b.y);}
inline double median(std::vector<double> a){
 if(a.empty())return 0;
 std::nth_element(a.begin(),a.begin()+a.size()/2,a.end());return a[a.size()/2];
}
template<int N> inline bool solve(double (&m)[N][N+1],double* answer){
 for(int i=0;i<N;i++){
  int best=i;
  for(int r=i+1;r<N;r++)if(std::abs(m[r][i])>std::abs(m[best][i]))best=r;
  if(!(std::abs(m[best][i])>1e-9))return false;
  std::swap(m[best],m[i]);
  double scale=m[i][i];
  for(int j=i;j<=N;j++)m[i][j]/=scale;
  for(int r=0;r<N;r++)if(r!=i){
   double k=m[r][i];
   for(int j=i;j<=N;j++)m[r][j]-=k*m[i][j];
  }
 }
 for(int i=0;i<N;i++)if(!std::isfinite(answer[i]=m[i][N]))return false;
 return true;
}
// Constrain the homography to a rigid landscape A4 rectangle. Minimise image
// residuals over six pose parameters. Coordinates follow the mirrored preview.
struct Pose {
 Vec x{},y{},origin{};
 static double dot(Vec a,Vec b){return a[0]*b[0]+a[1]*b[1]+a[2]*b[2];}
 static Vec add(Vec a,Vec b,double k){for(int j=0;j<3;j++)a[j]+=b[j]*k;return a;}
 static Vec normal(Vec a){return add({},a,1/std::sqrt(dot(a,a)));}
 static Vec rotate(Vec a,const double* d){
  return {a[0]+d[1]*a[2]-d[2]*a[1],a[1]+d[2]*a[0]-d[0]*a[2],a[2]+d[0]*a[1]-d[1]*a[0]};
 }
 void step(const double* d){
  x=normal(rotate(x,d));y=rotate(y,d);y=normal(add(y,x,-dot(y,x)));
  for(int j=0;j<3;j++)origin[j]+=d[j+3];
 }
 bool fit(const Plane& clicks,double aspect,double f,Plane& fitted,double& px){
  Plane::Projection pr(clicks);
  auto ray=[&](XY v,double w)->Vec{return {(v.x-.5*w)/f,(v.y-.5*w)/(f*aspect),w};};
  x=ray(pr.a,pr.g);y=ray(pr.b,pr.h);
  double k=2/(std::sqrt(dot(x,x))/width+std::sqrt(dot(y,y))/depth);
  origin=add({},ray(pr.c,1),k);
  double zero[6]{};step(zero);
  auto project=[&](const Pose& p,int i)->XY{
   auto v=add(add(p.origin,p.x,goals[i].x),p.y,goals[i].y);
   if(v[2]<50)return {-10,-10};
   return {.5+f*v[0]/v[2],.5+f*aspect*v[1]/v[2]};
  };
  for(int pass=0;pass<12;pass++){
   double m[6][7]{},d[6]{};
   for(int i=0;i<4;i++){
    auto a=project(*this,i);
    double du[7],dv[7];du[6]=clicks.p[i].x-a.x;dv[6]=(clicks.p[i].y-a.y)/aspect;
    for(int j=0;j<6;j++){
     Pose p=*this;double e[6]{};e[j]=j<3?1e-6:1e-3;p.step(e);
     auto b=project(p,i);
     du[j]=(b.x-a.x)/e[j];dv[j]=(b.y-a.y)/(aspect*e[j]);
    }
    for(int r=0;r<6;r++)for(int j=0;j<=6;j++)m[r][j]+=du[r]*du[j]+dv[r]*dv[j];
   }
   if(!solve<6>(m,d))return false;
   step(d);
   if(std::hypot(d[0],d[1],d[2])<1e-7&&std::hypot(d[3],d[4],d[5])<.001)break;
  }
  double sum=0;
  for(int i=0;i<4;i++){
   auto p=fitted.p[i]=project(*this,i);
   auto err=std::hypot(p.x-clicks.p[i].x,(p.y-clicks.p[i].y)/aspect);
   sum+=err*err;
  }
  px=1280*std::sqrt(sum/4);
  return fitted.valid()&&-dot(origin,y)>depth*.5&&std::isfinite(px);
 }
};
struct View {
 Plane plane;
 double error=1e9,fov=0;
 bool fit(Plane clicks,double aspect,double lens){
  *this={};XY center{};
  for(auto p:clicks.p){center.x+=p.x/4;center.y+=p.y/4;}
  auto angle=[&](XY p){return std::atan2(p.y-center.y,p.x-center.x);};
  std::sort(clicks.p.begin(),clicks.p.end(),[&](XY a,XY b){return angle(a)<angle(b);});
  if(!clicks.valid())return false;
  auto search=[&](double deg){
   View best;
   for(int i=0;i<4;i++){
    std::rotate(clicks.p.begin(),clicks.p.begin()+1,clicks.p.end());
    Plane p;double err;
    if(Pose{}.fit(clicks,aspect,.5/std::tan(deg*3.14159265358979/360),p,err)&&err<best.error)
     best={p,err,deg};
   }
   return best;
  };
  *this=search(lens);
  if(error>3){
   View best=*this;
   for(double f=56;f<=80;f+=.5){auto v=search(f);if(v.error<best.error)best=v;}
   if(best.error<error*.5)*this=best;
  }
  return error<=10;
 }
};
struct Sample {XY p;double z;int64_t t;};
struct Model {
 View views[2];
 Vec zero{},mx{1,0,0},my{0,1,0};
 double noise=0,before=0,after=0;
 static double eval(Vec a,XY p){return p.x*a[0]+p.y*a[1]+a[2];}
 XY fix(XY p)const{return {eval(mx,p),eval(my,p)};}
 static void row(double (&m)[3][4],XY p,double z){
  double a[]={p.x,p.y,1,z};
  for(int r=0;r<3;r++)for(int j=0;j<4;j++)m[r][j]+=a[r]*a[j];
 }
 bool baseline(DeskMetric& k,double left,double right)const{
  return k.configure(views[0].plane,views[1].plane,left,right,views[0].fov,views[1].fov,depth/unit);
 }
 bool learnZero(const std::vector<Sample>& samples){
  if(samples.size()<15)return false;
  Vec plane{};double limit=1e9;
  for(int pass=0;pass<5;pass++){
   double m[3][4]{};int count=0;
   XY low{1e9,1e9},high{-1e9,-1e9};
   for(auto s:samples)if(std::abs(s.z-eval(plane,s.p))<=limit){
    row(m,s.p,s.z);count++;
    low.x=std::min(low.x,s.p.x);low.y=std::min(low.y,s.p.y);
    high.x=std::max(high.x,s.p.x);high.y=std::max(high.y,s.p.y);
   }
   if(count<15||count*2<int(samples.size())||high.x-low.x<120||high.y-low.y<60||!solve<3>(m,plane.data()))return false;
   std::vector<double> errors;double sum=0;
   for(auto s:samples)errors.push_back(std::abs(s.z-eval(plane,s.p)));
   limit=std::max(1.5,2.5*1.4826*median(errors));count=0;
   for(auto r:errors)if(r<=limit){sum+=r*r;count++;}
   if(count<15)return false;
   noise=std::sqrt(sum/count);
  }
  if(!(noise<=6))return false;
  for(auto p:goals)if(std::abs(eval(plane,p))>45)return false;
  zero=plane;return true;
 }
 bool scaleOK()const{
  double a=mx[0]*mx[0]+my[0]*my[0],b=mx[1]*mx[1]+my[1]*my[1],c=mx[0]*mx[1]+my[0]*my[1];
  double d=std::hypot(a-b,2*c);
  return mx[0]*my[1]>mx[1]*my[0]&&a+b-d>=2*.8*.8&&a+b+d<=2*1.2*1.2;
 }
 bool learnFix(const std::array<XY,4>& seen){
  double a[3][4]{},b[3][4]{};before=after=0;
  for(int i=0;i<4;i++){
   row(a,seen[i],goals[i].x);row(b,seen[i],goals[i].y);
   before=std::max(before,distance(seen[i],goals[i]));
  }
  Model next=*this;
  if(before>45||!solve<3>(a,next.mx.data())||!solve<3>(b,next.my.data())||!next.scaleOK())return false;
  for(int i=0;i<4;i++)after=std::max(after,distance(next.fix(seen[i]),goals[i]));
  if(after>10)return false;
  mx=next.mx;my=next.my;return true;
 }
 void write(std::ostream& f,const std::string& id)const{
  f.precision(17);f<<"A4v1 "<<id<<'\n';
  for(auto& v:views){
   f<<v.fov<<' '<<v.error;for(auto p:v.plane.p)f<<' '<<p.x<<' '<<p.y;f<<'\n';
  }
  for(auto v:{zero,mx,my})f<<v[0]<<' '<<v[1]<<' '<<v[2]<<'\n';
  f<<noise<<' '<<before<<' '<<after<<'\n';
 }
 bool read(std::istream& f,const std::string& id){
  std::string tag,key;Model m;
  if(!(f>>tag>>key)||tag!="A4v1"||key!=id)return false;
  for(auto& v:m.views){
   f>>v.fov>>v.error;for(auto& p:v.plane.p)f>>p.x>>p.y;
   if(!v.plane.valid()||!(v.error>=0&&v.error<=10&&v.fov>20&&v.fov<150))return false;
  }
  for(auto v:{&m.zero,&m.mx,&m.my})for(auto& a:*v)f>>a;
  if(!(f>>m.noise>>m.before>>m.after)||!m.scaleOK()||!(m.noise>=0&&m.noise<=6&&m.before>=0&&m.before<=45&&m.after>=0&&m.after<=10))return false;
  for(auto p:goals)if(!(distance(m.fix(p),p)<70&&std::abs(eval(m.zero,p))<=45))return false;
  *this=m;return true;
 }
};
// Match fixed paper corners and textured desk patches at 640-wide scale.
// Keep the reference in RAM only. Occlusion is distinct from measured motion.
struct Drift {
 struct Image {
  int h=0;std::vector<unsigned char> y;
  void load(const unsigned char* bgra,int w,int height,bool mx,bool my){
   h=640*height/w;y.resize(640*h);
   for(int j=0;j<h;j++)for(int i=0;i<640;i++){
    int x=i*w/640,r=j*height/h;
    auto* p=bgra+4*((my?height-1-r:r)*w+(mx?w-1-x:x));
    y[j*640+i]=(p[0]+2*p[1]+p[2])/4;
   }
  }
 };
 struct Block {int x,y;std::array<int,81> pixels;double energy;};
 std::vector<Block> refs;
 int changed=0,lost=0,good=0;double displacement=0;XY lastShift{};
 static Block patch(const Image& frame,int x,int y){
  Block b{x,y};int sum=0,i=0;
  for(int v=-8;v<=8;v+=2)for(int u=-8;u<=8;u+=2)
   sum+=b.pixels[i++]=frame.y[(y+v)*640+x+u];
  for(auto& p:b.pixels){p-=sum/81;b.energy+=p*p;}
  return b;
 }
 bool start(const Image& frame,const Plane& plane){
  *this={};
  Plane::Projection pr(plane);
  for(auto a:plane.p){
   int x=int(a.x*640),y=int(a.y*frame.h);
   if(x<25||x>=615||y<25||y>=frame.h-25)continue;
   auto b=patch(frame,x,y);if(b.energy>=81*16)refs.push_back(b);
  }
  for(int v=0;v<4;v++)for(int u=0;u<6;u++){
   Block best{};
   for(int j=0;j<5;j++)for(int i=0;i<5;i++){
    int x=26+(u*5+i)*587/29,y=26+(v*5+j)*(frame.h-53)/19;
    if(frame.h<60||y<25||y>=frame.h-25)continue;
    auto q=pr.inverse({x/640.,double(y)/frame.h});
    if(q.y<-.1||q.y>1.45||q.x<-4||q.x>18||(q.x>.6&&q.x<13.4&&q.y>.08&&q.y<.92))continue;
    auto b=patch(frame,x,y);
    if(b.energy>best.energy)best=b;
   }
   if(best.energy>=81*36&&std::none_of(refs.begin(),refs.end(),[&](const Block& b){return std::hypot(b.x-best.x,b.y-best.y)<25;}))refs.push_back(best);
  }
  return refs.size()>=3;
 }
 enum Result {Stable,Uncertain,Moved,Obscured};
 Result check(const Image& frame){
  std::vector<XY> shift;good=0;
  for(auto& b:refs){
   if(b.y+24>=frame.h)continue;
   double best=.79;XY pick{};
   auto tryAt=[&](int dx,int dy){
    auto a=patch(frame,b.x+dx,b.y+dy);
    if(a.energy<b.energy*.2||a.energy>b.energy*5)return;
    double dot=0;
    for(int j=0;j<81;j++)dot+=b.pixels[j]*a.pixels[j];
    double score=dot/std::sqrt(b.energy*a.energy)-.001*std::hypot(dx,dy);
    if(score>best){best=score;pick={double(dx),double(dy)};}
   };
   for(int j=-14;j<=14;j+=2)for(int i=-14;i<=14;i+=2)tryAt(i,j);
   XY c=pick;
   for(int j=-1;j<=1;j++)for(int i=-1;i<=1;i++)tryAt(int(c.x)+i,int(c.y)+j);
   if(best>.79)shift.push_back(pick);
  }
  XY center{};
  for(auto p:shift){
   int count=0;for(auto q:shift)count+=distance(p,q)<=3;
   if(count>good){good=count;center=p;}
  }
  // A few stationary landmarks remain visible around a playing hand.
  // Never equate low consensus or occlusion with camera motion.
  int still=0;for(auto q:shift)still+=std::hypot(q.x,q.y)<=3;
  bool enough=good>=3&&good*2>=int(shift.size());
  if(!enough&&still>=3){enough=true;center={};}
  displacement=enough?std::hypot(center.x,center.y):-1;
  lost=enough?0:lost+1;
  changed=enough&&displacement>7&&still<3?(distance(center,lastShift)<=4?changed+1:1):0;
  lastShift=center;
  if(changed>=2)return Moved;
  if(lost>=5)return Obscured;
  return changed||lost?Uncertain:Stable;
 }
};
struct Dwell {
 std::deque<Sample> hold;
 bool add(Sample s,XY goal,XY& out){
  if(!hold.empty()&&(s.t<=hold.back().t||s.t-hold.back().t>360))hold.clear();
  if(std::abs(s.z)>14||distance(s.p,goal)>50){hold.clear();return false;}
  hold.push_back(s);
  // At 15-20 Hz a dropped pair can empty a 700 ms window. Preserve
  // accepted calibration samples across short gaps, never live heights.
  while(s.t-hold.front().t>1450)hold.pop_front();
  if(hold.size()<7||s.t-hold.front().t<680)return false;
  std::vector<double> x,y;
  for(auto a:hold){x.push_back(a.p.x);y.push_back(a.p.y);}
  XY p{median(x),median(y)};
  if(distance(p,goal)>32)return false;
  std::vector<Sample> core;
  for(auto a:hold)if(distance(a.p,p)<=6)core.push_back(a);
  if(core.size()<7||core.size()*5<hold.size()*4||core.back().t!=s.t||
     core.back().t-core.front().t<680)return false;
  XY motion{};
  for(int i=0;i<3;i++){
   auto d=Plane::sub(core[core.size()-i-1].p,core[i].p);
   motion.x+=d.x/3;motion.y+=d.y/3;
  }
  if(std::hypot(motion.x,motion.y)>4.5)return false;
  out=p;hold.clear();return true;
 }
};
}
}
