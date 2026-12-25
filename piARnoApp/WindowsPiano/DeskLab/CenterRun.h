#pragma once
// Center mode is optional. Keep the original V2 experiment available.
struct Validation {
 double score=-1;
 float cut=0;
 double capture=0,desk=0;
};
Validation validateCenter(const TapNet& net,const vector<Work>& data,float fixed=0){
 vector<Scores> cache;
 for(auto& w:data)cache.push_back(net.predict(w.samples));
 Validation best;
 for(int k=5;k<=95;k+=5){
  float cut=fixed?fixed:k*.01f;
  Stats a,b;
  for(size_t j=0;j<data.size();j++)
   (j?b:a).add(run(data[j],{},false,&cache[j],cut));
  double score=(a.f1()+b.f1())*.5;
  if(score>best.score)best={score,cut,a.f1(),b.f1()};
  if(fixed)break;
 }
 return best;
}
void checkpoint(const TapNet& model,float cut,const filesystem::path& path){
 ofstream file(path);
 file<<setprecision(9)<<"TAP30 multiview-v2-001 "<<cut<<" "<<model.bias;
 for(float v:model.out)file<<" "<<v;
 for(auto& row:model.weight)for(float v:row)file<<" "<<v;
 file.close();
 tapmodel::Shadow check;
 if(!file||!check.load(path)||check.cut!=cut||check.model.bias!=model.bias)
  throw runtime_error("invalid checkpoint");
 for(int j=0;j<model.H;j++){
  if(check.model.out[j]!=model.out[j])throw runtime_error("output mismatch");
  for(int k=0;k<model.D;k++)if(check.model.weight[j][k]!=model.weight[j][k])
   throw runtime_error("weight mismatch");
 }
}
int trainCenter(vector<Work>& train,vector<Work>& valid,vector<Work>* test,
                vector<Work>& taps,vector<Work>& hover,TapNet& v1,char** args){
 filesystem::path dir=args[2];
 tapmodel::Shadow prev;
 if(!prev.load(args[3])||prev.tag!="multiview-v2-001")return 8;
 TapNet current,net;
 static_cast<tapmodel::Kernel&>(current)=prev.model;
 auto prior=validateCenter(current,valid,prev.cut);
 cout<<setprecision(12)<<"prior "<<prior.score<<" "<<prior.cut<<endl;
 int patience=stoi(args[6]),top=0;
 net.limit=stoi(args[5]);net.seed=stoul(args[4]);
 Validation best;
 net.afterEpoch=[&](int epoch,size_t rows){
  auto v=validateCenter(net,valid);
  if(v.score>best.score){
   checkpoint(net,v.cut,dir/("epoch-"+to_string(epoch)+".txt"));
   best=v;top=epoch;
  }
  cout<<"epoch "<<epoch<<" "<<rows<<" "<<net.losses.back()<<" "<<v.score<<" "
      <<v.cut<<" "<<v.capture<<" "<<v.desk<<" "<<top<<endl;
  if(filesystem::exists(dir/"stop")){cout<<"stopped"<<endl;return false;}
  if(epoch-top>=patience){cout<<"early"<<endl;return false;}
  return true;
 };
 net.fit(train,2);
 tapmodel::Shadow saved;
 if(!top||!saved.load(dir/("epoch-"+to_string(top)+".txt")))return 9;
 static_cast<tapmodel::Kernel&>(net)=saved.model;
 if(validateCenter(net,valid,saved.cut).score!=best.score)return 10;
 cout<<"testing "<<top<<endl;
 auto report=[&](string group,const vector<Work>& data){
  compare(group,data,v1,net,best.cut);
  Stats old;
  for(auto& w:data){
   auto scores=current.predict(w.samples);
   old.add(run(w,{},true,&scores,prev.cut));
  }
  old.show(group,"Previous");
 };
 report("capture30",test[0]);report("stress15",test[1]);
 report("desk",taps);report("silent",hover);
 cout<<"finished "<<top<<endl;
 return 0;
}
