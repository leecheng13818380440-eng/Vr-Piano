#include "ReplayCore.h"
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
