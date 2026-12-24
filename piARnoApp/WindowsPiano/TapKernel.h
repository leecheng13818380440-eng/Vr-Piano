#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <numeric>
namespace tapmodel {
using std::array;
using std::clamp;
using std::max;
using std::min;
using std::inner_product;
using std::copy_backward;
using std::copy_n;
struct Kernel {
    static constexpr int D=36,H=16;
    using X=array<float,D>;
    float weight[H][D]{},out[H]{},bias=0;
    float forward(const X& x,float* hidden) const {
        float z=bias;
        for(int j=0;j<H;j++){
            float h=inner_product(x.begin(),x.end(),weight[j],0.f);
            hidden[j]=max(0.f,h);
            z+=hidden[j]*out[j];
        }
        return 1.f/(1.f+expf(-clamp(z,-18.f,18.f)));
    }
    static bool append(X& x,int i,const float* ys,float floor){
        copy_backward(x.begin(),x.begin()+25,x.begin()+30);
        float y=ys[i%5],avg=0,low=100;int count=0;
        for(int k=i/5*5;k<i/5*5+5;k++)if(i!=k&&ys[k%5]>-900){
            avg+=ys[k%5];low=min(low,ys[k%5]);count++;
        }
        if(y<-900){copy_n(x.begin()+5,4,x.begin());x[4]=0;return false;}
        if(count)avg/=count;else avg=low=y;
        x[0]=clamp(y/20,-2.f,2.f);
        x[1]=clamp((y-avg)/20,-2.f,2.f);
        x[2]=clamp((y-low)/20,-2.f,2.f);
        x[3]=clamp((y-floor)/20,-2.f,2.f);
        x[4]=1;x[30+i%5]=1;x[35]=1;
        return true;
    }
};
}
