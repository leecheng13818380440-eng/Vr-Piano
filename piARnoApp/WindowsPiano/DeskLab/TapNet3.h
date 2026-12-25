#pragma once
// Twelve causal observations. Eight shared 3-frame filters at stride three,
// then a nonlinear classifier conditioned on the finger.
struct TapNet3 {
 static constexpr int K=8,B=4,D=15,F=K*B+6,H=32;
 struct Params {
  float filters[K][D]{},dense[H][F]{},out[H]{},bias=0;
  template<class Fn> void each(Fn fn){
   for(auto& row:filters)for(float& v:row)fn(v);
   for(auto& row:dense)for(float& v:row)fn(v);
   for(float& v:out)fn(v);
   fn(bias);
  }
 } p;
 struct Input {float x[B][D]{};int finger=0;};
 struct State {float z[F]{},h[H]{};};
 int limit=100;
 unsigned seed=0;
 vector<double> losses;
 function<bool(int,size_t)> afterEpoch;
 static float act(float x){return x>0?x:.05f*x;}
 static float slope(float x){return x>0?1.f:.05f;}
 float forward(const Input& a,State& s)const{
  for(int b=0;b<B;b++)for(int k=0;k<K;k++)
   s.z[b*K+k]=act(inner_product(a.x[b],a.x[b]+D,p.filters[k],0.f));
  s.z[K*B+a.finger]=s.z[F-1]=1;
  float sum=p.bias;
  for(int j=0;j<H;j++){
   s.h[j]=act(inner_product(s.z,s.z+F,p.dense[j],0.f));
   sum+=p.out[j]*s.h[j];
  }
  return 1.f/(1.f+expf(-clamp(sum,-18.f,18.f)));
 }
 template<class Emit> static void sequence(const vector<Sample>& frames,Emit emit){
  array<Input,10> history{};
  array<tapmodel::Kernel::X,10> v{};
  for(size_t n=0;n<frames.size();n++){
   auto& a=frames[n];
   if(a.t<0){history={};v={};continue;}
   for(int i=0;i<10;i++){
    auto& h=history[i];h.finger=i%5;
    bool seen=tapmodel::Kernel::append(v[i],i,a.y+5*(i/5),a.floor[i/5]);
    for(int b=B-1;b>=0;b--){
     copy_backward(h.x[b],h.x[b]+10,h.x[b]+15);
     copy_n(b?h.x[b-1]+10:v[i].data(),5,h.x[b]);
    }
    if(seen)emit(n,i,h);
   }
  }
 }
 Scores predict(const vector<Sample>& frames)const{
  Scores scores(frames.size());
  sequence(frames,[&](size_t n,int i,const Input& x){
   State s;scores[n][i]=forward(x,s);
  });
  return scores;
 }
 void fit(const vector<Work>& data,int step){
  struct Row {Input x;float y;};
  vector<Row> rows;
  mt19937 rng(seed);
  for(auto& w:data)if(!w.held){
   array<vector<int>,10> times;
   for(auto m:w.truth)times[m.f].push_back(m.t);
   sequence(w.samples,[&](size_t n,int i,const Input& x){
    int t=w.samples[n].t;
    auto end=upper_bound(times[i].begin(),times[i].end(),t);
    bool hit=end!=times[i].begin()&&t-end[-1]<=max(50,int(ceil(ms*step))-1);
    if(hit||rng()%12==0)rows.push_back({x,float(hit)});
   });
  }
  // A frozen batch snapshot contains confirmed index windows only.
  if(const char* file=getenv("PIARNO_REVIEW")){
   ifstream in(file);int n=0,hard=0;
   if(!(in>>n)||n<0||n>4096)throw runtime_error("review count");
   for(int j=0;j<n;j++){
    Row row{};int difficult;
    if(!(in>>row.y>>difficult)||(row.y!=0&&row.y!=1)||(difficult!=0&&difficult!=1))
     throw runtime_error("review label");
    row.x.finger=1;
    for(auto& block:row.x.x)for(float& v:block)
     if(!(in>>v)||!isfinite(v)||abs(v)>2)throw runtime_error("review feature");
    hard+=difficult;
    rows.insert(rows.end(),difficult?8:2,row);
   }
   cout<<"review "<<n<<" "<<hard<<endl;
  }
  normal_distribution<float> init(0,.16f);
  p.each([&](float& v){v=init(rng);});p.bias=0;
  for(int epoch=0;epoch<limit;epoch++){
   shuffle(rows.begin(),rows.end(),rng);
   double loss=0;
   float rate=.005f/(1+.22f*epoch);
   for(auto& a:rows){
    State s;
    float score=forward(a.x,s),err=rate*(a.y-score);
    loss-=log(max(1e-8f,a.y?score:1-score));
    float grad[B*K]{};
    p.bias+=err;
    for(int j=0;j<H;j++){
     float g=err*p.out[j]*slope(s.h[j]);
     p.out[j]+=err*s.h[j];
     for(int i=0;i<B*K;i++)grad[i]+=g*p.dense[j][i];
     for(int i=0;i<F;i++)p.dense[j][i]+=g*s.z[i];
    }
    for(int b=0;b<B;b++)for(int k=0;k<K;k++){
     float g=grad[b*K+k]*slope(s.z[b*K+k]);
     for(int i=0;i<D;i++)p.filters[k][i]+=g*a.x.x[b][i];
    }
   }
   if(!isfinite(loss))throw runtime_error("non-finite loss");
   losses.push_back(loss/rows.size());
   if(!afterEpoch(epoch+1,rows.size()))break;
  }
 }
 bool load(const filesystem::path& path,float& cut){
  ifstream in(path);string tag,extra;
  if(!(in>>tag>>cut)||tag!="TAP3-12x8x32"||!(cut>0&&cut<1))return false;
  p.each([&](float& x){if(!(in>>x)||!isfinite(x))throw runtime_error("invalid V3");});
  return !(in>>extra);
 }
 void save(const filesystem::path& path,float cut){
  ofstream f(path);
  f<<setprecision(9)<<"TAP3-12x8x32 "<<cut;
  p.each([&](float v){f<<" "<<v;});
  f.close();
  TapNet3 check;float loaded;
  if(!f||!check.load(path,loaded)||loaded!=cut)throw runtime_error("checkpoint failed");
  vector<float> w;check.p.each([&](float x){w.push_back(x);});
  size_t j=0;p.each([&](float x){if(x!=w.at(j++))throw runtime_error("weight mismatch");});
 }
};
