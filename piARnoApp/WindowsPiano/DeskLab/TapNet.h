// Causal, shared across fingers. Only the supervised training path sees labels.
struct TapNet {
    static constexpr int D=36,H=16,epochs=12;
    using X=array<float,D>;
    struct Example { X x; float target; };
    float weight[H][D]{},out[H]{},bias=0;
    vector<double> losses;
    float forward(const X& x,float* hidden) const {
        float z=bias;
        for(int j=0;j<H;j++){
            float h=inner_product(x.begin(),x.end(),weight[j],0.f);
            hidden[j]=max(0.f,h);
            z+=hidden[j]*out[j];
        }
        return 1.f/(1.f+expf(-clamp(z,-18.f,18.f)));
    }
    void train(vector<Example>& rows,mt19937& rng){
        normal_distribution<float> init(0,.16f);
        for(auto& layer:weight)for(float& a:layer)a=init(rng);
        for(float& a:out)a=init(rng);
        for(int epoch=0;epoch<epochs;epoch++){
            shuffle(rows.begin(),rows.end(),rng);
            double loss=0;
            float lr=.009f/(1+epoch*.36f);
            for(auto& row:rows){
                float h[H],p=forward(row.x,h);
                loss-=log(max(1e-8f,row.target?p:1-p));
                float step=lr*(row.target-p);
                bias+=step;
                for(int j=0;j<H;j++)if(h[j]>0){
                    float scale=step*out[j];
                    for(int i=0;i<D;i++)weight[j][i]+=scale*row.x[i];
                    out[j]+=step*h[j];
                }
            }
            losses.push_back(loss/rows.size());
        }
    }
    template<class Emit>
    static void features(const vector<Sample>& frames,Emit emit){
        array<X,10> history{};
        for(size_t n=0;n<frames.size();n++){
            auto& a=frames[n];
            if(a.t<0){history={};continue;}
            for(int i=0;i<10;i++){
                X& x=history[i];
                copy_backward(x.begin(),x.begin()+25,x.begin()+30);
                float y=a.y[i],avg=0,low=100;int count=0;
                for(int k=i/5*5;k<i/5*5+5;k++)if(i!=k&&a.y[k]>-900){
                    avg+=a.y[k];low=min(low,a.y[k]);count++;
                }
                if(y<-900){copy_n(x.begin()+5,4,x.begin());x[4]=0;continue;}
                if(count)avg/=count;else avg=low=y;
                x[0]=clamp(y/20,-2.f,2.f);
                x[1]=clamp((y-avg)/20,-2.f,2.f);
                x[2]=clamp((y-low)/20,-2.f,2.f);
                x[3]=clamp((y-a.floor[i/5])/20,-2.f,2.f);
                x[4]=1;x[30+i%5]=1;x[35]=1;
                emit(n,i,x);
            }
        }
    }
    vector<array<float,10>> predict(const vector<Sample>& frames)const{
        vector<array<float,10>> scores(frames.size());
        features(frames,[&](size_t n,int i,const X& x){
            float h[H];scores[n][i]=forward(x,h);
        });
        return scores;
    }
    void fit(const vector<Work>& all,int step){
        vector<Example> rows;
        mt19937 rng(32971);
        int pos=0;
        for(auto& w:all)if(!w.held){
            array<vector<int>,10> times;
            for(auto m:w.truth)times[m.f].push_back(m.t);
            features(w.samples,[&](size_t n,int i,const X& x){
                // Target: onset in the preceding 50 ms (one sample at 15 Hz).
                int t=w.samples[n].t;
                auto end=upper_bound(times[i].begin(),times[i].end(),t);
                bool on=end!=times[i].begin()&&t-end[-1]<=max(50,int(ceil(ms*step))-1);
                if(on)pos++;
                if(on||rng()%12==0)rows.push_back({x,float(on)});
            });
        }
        if(!pos||pos==int(rows.size()))throw runtime_error("training labels");
        train(rows,rng);
        cout<<"N "<<pos<<" "<<rows.size()<<" "<<epochs;
        for(auto loss:losses)cout<<" "<<loss;
        cout.precision(9);
        cout<<"\nP "<<bias;
        for(auto v:out)cout<<" "<<v;
        for(auto& layer:weight)for(auto v:layer)cout<<" "<<v;
        cout<<"\n";
        cout.precision(6);
    }
};
