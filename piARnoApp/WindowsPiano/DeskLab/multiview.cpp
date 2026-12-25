#include "ReplayCore.h"
#include <future>
#include <atomic>
// Independent outputs only. Merge in input order to keep serial scoring and ties.
int workers=1;
template<class Fn> void parallelFor(size_t n,Fn fn){
 atomic<size_t> next{0};
 auto drain=[&]{
  for(;;){
   size_t i=next.fetch_add(1);
   if(i>=n)return;
   fn(i);
  }
 };
 vector<future<void>> tasks;
 for(int i=1;i<workers&&i<int(n);i++)tasks.push_back(async(launch::async,drain));
 drain();
 for(auto& t:tasks)t.get();
}
#include "../DeskSpace.h"
#include "../DeskShadow.h"
#include "../DeskIndexTap.h"
#include <cassert>
#include <iomanip>
using namespace desktop3d;
struct View {
 double x,h,d;
 double depth(XYZ a)const{return (d*(a.z+d)+h*(h-a.y))/hypot(h,d);}
 UV project(XYZ a)const{
  double f=530/depth(a);
  return {640+f*(a.x-x),360-f*(d*a.y+h*a.z)/hypot(h,d)};
 }
};
struct Rig {
 mt19937 rng;
 normal_distribution<double> gauss{0,1};
 View eyes[2];
 Stereo solve;
 long long total=0,seen=0,hidden=0;
 double error=0;
 Rig(int seed,double h,double d,double base):rng(seed){
  for(int i:{0,1}){
   View v{(i-.5)*base,h,d};eyes[i]=v;
   vector<Anchor> refs;
   for(double y:{0.,60.})for(double x:{-150.,0.,150.})for(double z:{-70.,70.}){
    XYZ p{x,y,z};UV q=v.project(p);
    refs.push_back({p,{q.u+.15*gauss(rng),q.v+.15*gauss(rng)}});
   }
   if(!solve.cam[i].fit(refs.data(),int(refs.size())))throw runtime_error("calibration");
  }
 }
 using Tips=array<XYZ,10>;
 Sample observe(const Tips& a,const Tips& b,int t,double sigma,int drop){
  Sample s{t};UV image[2][10];bool ok[10];
  fill_n(ok,10,true);
  for(int c:{0,1}){
   auto& tips=c?b:a;auto& v=eyes[c];
   for(int i=0;i<10;i++)image[c][i]=v.project(tips[i]);
   for(int i=0;i<10;i++){
    auto p=image[c][i];
    if(p.u<0||p.v<0||p.u>=1280||p.v>=720||v.depth(tips[i])<=0||int(rng()%100)<drop)ok[i]=false;
    for(int j=0;j<10;j++)if(i!=j&&v.depth(tips[j])+5<v.depth(tips[i])){
     auto q=image[c][j];
     if(hypot(p.u-q.u,p.v-q.v)<530*11/v.depth(tips[j])){
      ok[i]=false;break;
     }
    }
   }
  }
  for(int i=0;i<10;i++){
   total++;s.y[i]=-999;
   if(!ok[i]){hidden++;continue;}
   for(auto& eye:image){eye[i].u+=sigma*gauss(rng);eye[i].v+=sigma*gauss(rng);}
   XYZ p;if(!solve.locate(image[0][i],image[1][i],p))continue;
   seen++;error+=abs(a[i].y-p.y);s.y[i]=float(p.y);
  }
  return s;
 }
};
struct Stream {
 Work w{};
 float low[2]{};
 void add(Sample a,int step){
  for(int h:{0,1}){
   float z=99;
   for(int i=h*5;i<h*5+5;i++)if(a.y[i]>-900)z=min(z,a.y[i]);
   a.floor[h]=low[h];
   if(z<35)low[h]+=float((z<low[h]?.24:.035)*step)*(clamp(z,-10.f,22.f)-low[h]);
  }
  w.samples.push_back(a);
 }
};
Work capture(int id,int n,int step,int profile){
 auto frames=read(id,n);
 Stream s;s.w.id=id;
 mt19937 gen(713*id+profile);
 int lag=profile==1?1:0;
 int seed=gen(),h=90+gen()%290,d=300+gen()%240,base=80+gen()%110;
 Rig rig(seed,h,d,base);
 auto tips=[&](int j){
  Rig::Tips p;
  for(int i=0;i<10;i++){
   auto q=frames[j].p[i/5][5*(1+i%5)];
   p[i]={q[0]*.1,max(0.,q[1]*.1),q[2]*.1};
  }
  return p;
 };
 for(int j=0;j<n;j++){
  int t=int(round(ms*j));
  for(int k=0;k<88;k++){
   int f=frames[j].key[k];
   if(f>0&&f<=10&&(!j||!frames[j-1].key[k]))s.w.truth.push_back({t,f-1,k+21});
  }
  if(j%step)continue;
  bool split=id==105&&((j>=465&&j-step<465)||(j>=701&&j-step<701));
  if(split){s.w.samples.push_back({-1});s.low[0]=s.low[1]=0;}
  s.add(rig.observe(tips(j),tips(split?j:max(0,j-lag)),t,.65+profile*.45,profile*3),step);
 }
 if(workers==1&&profile==0)cout<<"geometry "<<id<<" "<<rig.seen<<"/"<<rig.total<<" MAE_mm "<<rig.error/max(1LL,rig.seen)<<endl;
 return move(s.w);
}
// Independent desk trajectories. Hover, stationary and sliding controls have no contacts.
Work deskCase(int seed,int mode,int step){
 mt19937 g(seed);
 int h=85+g()%300,d=290+g()%260,base=75+g()%120;
 Rig rig(seed,h,d,base);
 Stream s;s.w.id=seed;
 int lag=g()%2,drop=g()%6;double sigma=.5+(g()%5)*.25;
 int period=15+g()%38,duration=period*12;
 int width=8+g()%min(14,period-8);
 double height=12+g()%38;
 auto pose=[&](int j){
  Rig::Tips a;
  int left=(period-j%period)%period;
  double lift=left<width?height*pow(sin(3.14159265*left/width),2):0;
  for(int i=0;i<10;i++){
   double x=(i-4.5)*22,z=14*cos(i*2.);
   double y=0;
   if(mode<3&&j>period&&j<=11*period){
    if(i==6||(mode==1&&i==7))y=lift;
    if(mode==2&&i==7)y=.4*lift;
   }
   if(mode>=3){x+=52*sin(.115*j);z+=18*cos(.04*j);}
   if(mode==3)y=12+height*(1+cos(.17*j))*.5;
   if(mode==4)y=i==6?8+lift:6;
   a[i]={x,y,z};
  }
  return a;
 };
 if(mode<3)for(int j=2;j<=11;j++){
  s.w.truth.push_back({int(round(ms*j*period)),6,60});
  if(mode==1)s.w.truth.push_back({int(round(ms*j*period)),7,62});
 }
 for(int j=0;j<=duration;j+=step)
  s.add(rig.observe(pose(j),pose(max(0,j-lag)),int(round(ms*j)),sigma,drop),step);
 return move(s.w);
}
struct Stats {
 int ok=0,fp=0,fn=0;
 vector<int> dt;
 void add(const Result& r){
  ok+=r.tp;fp+=r.fp;fn+=r.fn;
  for(auto e:r.events)if(e[4]==1)dt.push_back(e[3]-e[0]);
 }
 double f1()const{return 2.*ok/max(1,2*ok+fp+fn);}
 void show(string group,string name){
  sort(dt.begin(),dt.end());
  cout<<"metric "<<group<<" "<<name<<" "<<ok<<" "<<fp<<" "<<fn<<" "<<f1();
  if(!dt.empty())cout<<" "<<dt[dt.size()/2]<<" "<<dt[(dt.size()*95-1)/100];
  cout<<endl;
 }
};
template<class Net> void compare(string group,const vector<Work>& data,const TapNet& v1,const Net& v2,float cut,const char* label="V2"){
 Stats r,a,b;double seconds=0;
 vector<array<Result,3>> results(data.size());
 parallelFor(data.size(),[&](size_t i){
  const auto& w=data[i];
  auto x=v1.predict(w.samples),y=v2.predict(w.samples);
  results[i]={run(w,{13.2f,0,1},true),run(w,{},true,&x,.8f),run(w,{},true,&y,cut)};
 });
 for(size_t i=0;i<data.size();i++){
  seconds+=data[i].samples.back().t*.001;
  r.add(results[i][0]);a.add(results[i][1]);b.add(results[i][2]);
 }
 cout<<"duration "<<group<<" "<<seconds<<endl;
 r.show(group,"Finger");a.show(group,"V1");b.show(group,label);
}
#include "CenterRun.h"
int main(int argc,char** argv){
 bool v3=argc==8&&string(argv[7])=="--v3";
 bool center=argc==7||v3;
 if(argc!=3&&!center)return 2;
 if(v3)if(auto value=getenv("PIARNO_THREADS"))workers=clamp(atoi(value),1,24);
 unsigned seed=center?stoul(argv[4]):0;
 tapmodel::Shadow ref;
 if(!ref.load(argv[1])||ref.tag!="da078fd9e2bdfc56")return 3;
 TapNet v1,v2;static_cast<tapmodel::Kernel&>(v1)=ref.model;
 ImpactGate gate;gate.push(100);
 assert(!gate.accept(101,false,true)&&gate.accept(130,true,true)&&!gate.accept(131,true,true));
 assert(gate.accept(300,true,false));gate.push(400);assert(!gate.accept(490,true,true));
 Rig check(5,140,400,120);XYZ pt{60,17,20},p;
 assert(check.solve.locate(check.eyes[0].project(pt),check.eyes[1].project(pt),p)&&abs(p.y-17)<1);
 CameraMap invalid;Anchor flat[8]{};assert(!invalid.fit(flat,8));
 vector<Work> train,valid,test[2],taps,hover;
 int id,n,held;
 struct Job {int id,n,profile;vector<Work>* dest;size_t at;};
 vector<Job> jobs;
 auto queue=[&](vector<Work>& dest,int profile){
  jobs.push_back({id,n,profile,&dest,dest.size()});dest.emplace_back();
 };
 while(cin>>id>>n>>held){
  if(held){for(int j:{0,1})queue(test[j],j);}
  else if(id==90)queue(valid,0);
  else for(int j:{0,1})queue(train,j);
 }
 if(test[0].size()!=6||train.size()!=28||valid.size()!=1)return 4;
 parallelFor(jobs.size(),[&](size_t i){
  auto j=jobs[i];
  (*j.dest)[j.at]=capture(j.id,j.n,j.dest==&test[1]?4:2,j.profile);
 });
 train.resize(388);
 parallelFor(360,[&](int i){
  train[28+i]=deskCase(center?int(10000+seed%1000000*400+i):1000+i,i%6,2);
 });
 for(int i=0;i<60;i++)valid.push_back(deskCase(3000+i,i%6,2));
 for(int i=0;i<120;i++)(i%6<3?taps:hover).push_back(deskCase(5000+i,i%6,2));
 if(v3)return trainCenter<TapNet3>(train,valid,test,taps,hover,v1,argv);
 if(center)return trainCenter<TapNet>(train,valid,test,taps,hover,v1,argv);
 cout<<"start fit"<<endl;
 v2.fit(train,2);
 vector<Scores> val;
 for(auto& w:valid)val.push_back(v2.predict(w.samples));
 float cut=0;double best=-1;
 for(int k=5;k<=95;k+=5){
  Stats recorded,artificial;
  for(size_t j=0;j<valid.size();j++)
   (j?artificial:recorded).add(run(valid[j],{},false,&val[j],k*.01f));
  double objective=(recorded.f1()+artificial.f1())*.5;
  if(objective>best){best=objective;cut=k*.01f;}
 }
 cout<<"validation "<<best<<" cut "<<cut<<endl;
 ofstream out(argv[2]);
 out<<setprecision(9)<<"TAP30 multiview-v2-001 "<<cut<<" "<<v2.bias;
 for(float v:v2.out)out<<" "<<v;
 for(auto& row:v2.weight)for(float v:row)out<<" "<<v;
 out.close();
 tapmodel::Shadow loaded;
 if(!loaded.load(argv[2])||loaded.cut!=cut)return 5;
 assert(loaded.model.weight[0][0]==v2.weight[0][0]);
 compare("capture30",test[0],v1,v2,cut);
 compare("stress15",test[1],v1,v2,cut);
 compare("desk",taps,v1,v2,cut);
 compare("silent",hover,v1,v2,cut);
}
