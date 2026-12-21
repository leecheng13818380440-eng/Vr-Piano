// Replay piano-relative motion. Do not feed contact labels into the detector.
#include <iostream>
#include <random>
#include <numeric>
#include "../DeskKeys.h"
#include "../../XrSamples/XrPassthrough/Src/ChopinContacts.h"
using namespace std;
struct Frame {short p[2][26][3]; unsigned char key[88];};
static_assert(sizeof(Frame)==400);
struct Mark {int t,f,k;};
struct Sample {int t;float y[10];float floor[2];};
struct Work{
 int id,held,unknown=0;
 vector<Sample> samples;
 vector<Mark> truth;
};
constexpr double ms=1001./60;
vector<Frame> read(int id,int n){
 vector<Frame> v(n);
 if(id==100){
  ifstream in("chopin.leap");string tag;int count;in>>tag>>count;
  if(tag!="FE1"||count!=n)throw runtime_error("FE1");
  int event=0;
  for(int i=0;i<n;++i){
   int size;in>>size;
   for(int j=0;j<size;j++){
    int k;in>>k;k-=21;
    if(k<0||k>=88)throw runtime_error("pitch");
    v[i].key[k]=i&&v[i-1].key[k]?v[i-1].key[k]:11;
   }
   while(event<int(std::size(chopin::attacks))&&chopin::attacks[event].frame==i){
    auto a=chopin::attacks[event++];
    if(!v[i].key[a.midi-21])throw runtime_error("chopin");
    v[i].key[a.midi-21]=1+a.finger;
   }
   for(auto& h:v[i].p)for(auto& p:h)for(auto& c:p)in>>c;
  }
  if(!in||event!=std::size(chopin::attacks))throw runtime_error("incomplete");
 }else{
  ifstream in(id==81?"moon81.bin":id==105?"study105.bin":"piece"+to_string(id)+".bin",ios::binary);
  char tag[4];in.read(tag,4);
  if(!in||string(tag,4)!=(id==81?"M81A":id==105?"S105":"REP1"))throw runtime_error("capture header");
  if(id!=81&&id!=105){
   int dims[2];in.read((char*)dims,8);
   if(dims[0]!=n)throw runtime_error("dimension");
  }
  in.read((char*)v.data(),n*sizeof(Frame));if(!in)throw runtime_error("truncated");
 }
 return v;
}
Work prepare(int id,int n,int held,int expected,int step,double angle,double noise,int drop,int lag){
 auto v=read(id,n);Work w{id,held};
 for(int i=0;i<n;i++)for(int j=0;j<88;j++){
  int f=v[i].key[j];
  if(!f||(i&&v[i-1].key[j]))continue;
  if(f==11)w.unknown++;else if(f<=10)w.truth.push_back({int(round(i*ms)),f-1,j+21});
  else throw runtime_error("finger");
 }
 if(expected>=0&&int(w.truth.size())+w.unknown!=expected)throw runtime_error("onsets "+to_string(id));
 // Symmetric orthographic views of the y,z plane. Solve for height in mm.
 mt19937 rng(771+id);
 normal_distribution<double> jitter(0,1);
 double c=cos(angle*.01745329252),s=sin(angle*.01745329252);
 float low[2]={};
 for(int i=0;i<n;i+=step){
  if(id==105&&((i>=465&&i-step<465)||(i>=701&&i-step<701)))w.samples.push_back({-1});
  Sample a{int(round(i*ms))};
  int j=min(i+lag,n-1);
  if(id==105&&((i<465&&j>=465)||(i<701&&j>=701)))j=i;
  for(int k=0;k<10;k++){
   auto p=v[i].p[k/5][5*(1+k%5)],q=v[j].p[k/5][5*(1+k%5)];
   double l=(p[1]*c+p[2]*s)*.1+noise*jitter(rng);
   double r=(q[1]*c-q[2]*s)*.1+noise*jitter(rng);
   a.y[k]=int(rng()%100)<drop?-999.f:float((l+r)/2/c);
  }
  // Estimate the local key surface from prior hand heights, no labels.
  for(int h=0;h<2;h++){
   float z=99;
   for(int k=h*5;k<h*5+5;k++)if(a.y[k]>-900)z=min(z,a.y[k]);
   if(!i||(id==105&&((i>=465&&i-step<465)||(i>=701&&i-step<701))))low[h]=0;
   a.floor[h]=low[h];
   if(z<35)low[h]+=float((z<low[h]?.24:.035)*step)*(clamp(z,-10.f,22.f)-low[h]);
  }
  w.samples.push_back(a);
 }
 return w;
}
struct Param{float threshold,zero,alpha;int adapt=0;};
struct Result{
 int tp=0,fp=0,fn=0;
 vector<array<int,5>> events;
};
#include "TapNet.h"
using Scores=vector<array<float,10>>;
Result run(const Work& w,Param p,bool detail,const Scores* scores=nullptr,float cut=0){
 array<int,10> fired{};
 Result r;array<desk::Finger,10> state{};
 array<float,10> smooth{};array<int,10> last{};array<vector<int>,10> truth;
 int index[10]={};
 for(int i=0;i<int(w.truth.size());i++)truth[w.truth[i].f].push_back(i);
 vector<bool> used(w.truth.size());
 for(auto& a:w.samples){
  if(a.t<0){state={};last={};fired={};continue;}
  for(int i=0;i<10;i++){
   if(a.y[i]<-900)continue;
   auto& f=state[i];
   int t=10000+a.t;
   if(scores){
    if((*scores)[&a-w.samples.data()][i]<cut||t-fired[i]<125)continue;
    fired[i]=t;
   }else{
   if(t-last[i]>150){f.clear();smooth[i]=a.y[i];}
   last[i]=t;smooth[i]+=p.alpha*(a.y[i]-smooth[i]);
   f.sample(smooth[i]-p.zero-p.adapt*a.floor[i/5],p.threshold*(i%5==0?.88f:1.f),i,t);
   if(f.lastOn!=t)continue;
   }
   auto& refs=truth[i];int& j=index[i];
   while(j<int(refs.size())&&w.truth[refs[j]].t<a.t-85)j++;
   if(j<int(refs.size())&&w.truth[refs[j]].t<=a.t+85){
    int z=refs[j++];used[z]=true;auto m=w.truth[z];r.tp++;
    if(detail)r.events.push_back({m.t,i,m.k,a.t,1});
   }else{r.fp++;if(detail)r.events.push_back({-1,i,-1,a.t,0});}
  }
 }
 r.fn=int(w.truth.size())-r.tp;
 if(detail)for(int z=0;z<int(used.size());z++)if(!used[z]){
  auto m=w.truth[z];r.events.push_back({m.t,m.f,m.k,-1,-1});
 }
 return r;
}
int main(int argc,char**argv){
 if(argc!=6)return 2;
 int id,n,held,expected;vector<Work> all;
 while(cin>>id>>n>>held>>expected)
  all.push_back(prepare(id,n,held,expected,atoi(argv[1]),atof(argv[2]),atof(argv[3]),atoi(argv[4]),atoi(argv[5])));
 vector<Param> grid{{13.2f,0,1}};
 for(int adapt:{0,1})for(float h:{5,8,11,14,17,20,23})for(float z:{-6,-3,0,3,6,9,12})for(float alpha:{1.f,.7f,.45f})grid.push_back({h,z,alpha,adapt});
 double best=-1;int win=0;
 for(int k=0;k<int(grid.size());k++){
  int a=0,b=0,d=0;double macro=0;int songs=0;
  for(auto& w:all)if(!w.held){
   auto r=run(w,grid[k],false);a+=r.tp;b+=r.fp;d+=r.fn;macro+=2.*r.tp/max(1,2*r.tp+r.fp+r.fn);songs++;
  }
  auto p=grid[k];double score=macro/songs;
  cout<<"G "<<p.threshold<<" "<<p.zero<<" "<<p.alpha<<" "<<p.adapt<<" "<<a<<" "<<b<<" "<<d<<" "<<score<<"\n";
  if(score>best){best=score;win=k;}
 }
 cout<<"W "<<win<<"\n";
 TapNet net;
 net.fit(all,atoi(argv[1]));
 vector<Scores> scores;
 for(auto& w:all)scores.push_back(net.predict(w.samples));
 double top=-1;float cut=0;
 for(int q=10;q<=95;q+=5){
  double sum=0;int songs=0;
  for(size_t j=0;j<all.size();j++)if(!all[j].held){
   auto r=run(all[j],{},false,&scores[j],q*.01f);
   sum+=2.*r.tp/max(1,2*r.tp+r.fp+r.fn);songs++;
  }
  if(sum/songs>top){top=sum/songs;cut=q*.01f;}
 }
 cout<<"T "<<cut<<"\n";
 for(auto& w:all)for(int k:{0,1,2}){
  auto r=run(w,grid[k?win:0],true,k==2?&scores[&w-all.data()]:nullptr,cut);
  cout<<"R "<<w.id<<" "<<k<<" "<<w.unknown<<" "<<r.tp<<" "<<r.fp<<" "<<r.fn<<"\n";
  for(auto& e:r.events)cout<<"E "<<e[0]<<" "<<e[1]<<" "<<e[2]<<" "<<e[3]<<" "<<e[4]<<"\n";
 }
}
