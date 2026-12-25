// Causal, shared across fingers. Only the supervised training path sees labels.
#include "../TapKernel.h"
#include <functional>
struct TapNet : tapmodel::Kernel {
    static constexpr int epochs=12;
    struct Example { X x; float target; };
    vector<double> losses;
    int limit=epochs;
    unsigned seed=32971;
    std::function<bool(int,size_t)> afterEpoch;
    void train(vector<Example>& rows,mt19937& rng){
        normal_distribution<float> init(0,.16f);
        for(auto& layer:weight)for(float& a:layer)a=init(rng);
        for(float& a:out)a=init(rng);
        for(int epoch=0;epoch<limit;epoch++){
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
            if(afterEpoch&&!afterEpoch(epoch+1,rows.size()))break;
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
                if(!append(x,i,a.y+5*(i/5),a.floor[i/5]))continue;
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
        mt19937 rng(seed);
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
        if(afterEpoch)return;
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
