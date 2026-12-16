#pragma once
#include "PianoLeap.h"

// Clair de Lune, Mutopia 1778, first 25 seconds. Hand-set study fingering.
// Rows give a new hand position in thumb-to-little order. Zero means hover.
// A repeated pitch stays down unless its slot is explicitly rearticulated.
namespace moon {
struct Shape { int ms; int key[5]; unsigned repeat=0; int release[5]{}; };
inline constexpr Shape left[]={
    {0,{0,68,0,65,0}}, {4000,{0,69,0,66,0}}, {8500,{0,68,0,65,0}},
    {13000,{0,66,0,63,0}}, {17500,{0,63,0,61,0}}, {20500,{0,63,0,60,0},2},
    {22000,{0,61,0,58,0}}, {25000,{}}
};
inline constexpr Shape right[]={
    {500,{0,0,77,0,80}}, {2500,{73,0,0,77,0}},
    {4500,{72,0,75,0,0}}, {5000,{73,0,0,77,0}}, {5500,{72,0,75,0,0}},
    {9000,{70,0,73,0,0}}, {9500,{72,0,75,0,0}}, {10000,{70,0,73,0,0}},
    {10750,{70,0,0,0,77}}, {12250,{70,0,73,0,0}},
    {13500,{68,0,0,72,0}}, {14000,{0,70,0,0,73}}, {14500,{68,0,0,72,0}},
    {17500,{66,0,0,72,0}}, {18000,{66,0,70,0,0}}, {18500,{66,0,0,72,0}},
    {19000,{66,0,70,0,0}}, {19500,{66,0,0,0,75}}, {20000,{66,0,70,0,0}},
    {20500,{66,68,0,0,0},1}, {21000,{66,0,70,0,0}}, {21500,{66,0,68,0,0}},
    {22000,{63,0,68,0,0}}, {22500,{63,0,66,0,0}}, {23000,{63,0,0,68,0}},
    {23500,{63,0,66,0,0}}, {25000,{}}
};
using V=PianoLeap::V;
inline float smooth(float a) {
    a=std::clamp(a,0.f,1.f);
    return a*a*(3-2*a);
}
inline float x(int k) {
    constexpr float dx[]={0,10.39f,23.6f,36.81f,47.2f,70.8f,80.67f,94.4f,106.2f,118,131.73f,141.6f};
    return dx[k%12]+165.2f*(k/12-5);
}
inline bool black(int k) { return (0x54a>>(k%12))&1; }
struct Pose { V tips[5]; float center; };
inline Pose shape(const Shape& s,float sign) {
    Pose p{};
    // Interpolate unused digits between sounding neighbours in keyboard order.
    const float spacing[]={-48,-20,1,20,39};
    for(int f=0;f<5;++f) {
        int a=f,b=f;
        while(a>=0 && !s.key[a]) --a;
        while(b<5 && !s.key[b]) ++b;
        int k=s.key[f];
        float lateral;
        if(k) lateral=x(k);
        else if(a>=0 && b<5) lateral=x(s.key[a])+(x(s.key[b])-x(s.key[a]))*(spacing[f]-spacing[a])/(spacing[b]-spacing[a]);
        else {
            const int j=a>=0?a:b;
            lateral=x(s.key[j])+sign*(spacing[f]-spacing[j]);
        }
        const float contact=f==0?10.f:8.f;
        p.tips[f]={lateral,k?contact+(black(k)?6.f:0.f):29.f,
                   k?(black(k)?(f?0.f:10.f):(f?33.f:48.f)):(f==0?54.f:f==4?29.f:12.f)};
        p.center+=lateral*.2f;
    }
    return p;
}
template<size_t N>
inline void hand(PianoLeap::Frame& frame,int h,float t,const Shape (&seq)[N]) {
    const float sign=h?1.f:-1.f;
    size_t i=0;
    while(i+2<N && t>=seq[i+1].ms) ++i;
    const auto& s=seq[i];
    const auto& next=seq[i+1];
    const auto a=shape(s,sign), b=i+2<N?shape(next,sign):a;
    const float until=next.ms-t;
    const float move=smooth(1-until/95.f);
    const float lift=4*move*(1-move);
    const float opening=1-smooth(1+(t-seq[0].ms)/240.f);
    const float ending=smooth((t-seq[N-1].ms)/320.f);
    const float rise=opening+ending;
    const float lead=smooth(1-until/300.f);
    const float center=a.center+(b.center-a.center)*lead;
    const float height=58+lift*5+rise*15+2*std::sin(t*.003f+h);
    auto& p=frame.hand[h];
    p[1]={center+sign*6,height-11,157};
    p[0]={center,height-4,116};
    for(int f=0;f<5;++f) {
        const int k=s.key[f];
        const bool held=k && k==next.key[f] && !(next.repeat&(1u<<f));
        const bool released=s.release[f] && t>=s.release[f];
        if(k && !released && t>=s.ms && (held || until>95)) {
            frame.keys.set(k);
            frame.finger[k]=1+5*h+f;
            frame.mask[h]|=1u<<f;
        }
        V tip=a.tips[f]+(b.tips[f]-a.tips[f])*move;
        if(released) tip.y+=16*smooth((t-s.release[f])/50.f)*(1-move);
        tip.y+=rise*23+(held?0.f:lift*(k||next.key[f]?17.f:4.f));
        const int j=2+5*f;
        const float root[]={-33,-24,-5,14,30};
        const float depth[]={105,74,68,73,84};
        V base{center+sign*root[f],height-(f?0.f:20.f),depth[f]};
        V delta=tip-base;
        p[j]=base;
        p[j+1]=base+delta*.39f+V{0,f?18.f:5.f,f?-12.f:0.f};
        p[j+2]=base+delta*.74f+V{0,f?12.f:4.f,f?-10.f:0.f};
        p[j+3]=tip;
        if(f) p[j-1]=p[1]+(base-p[1])*.48f;
    }
    for(auto& v:p) v=v*.001f;
}
inline void build(PianoLeap& clip) {
    clip.frames.clear();
    clip.frames.resize(size_t(26.1*PianoLeap::fps));
    for(size_t i=0;i<clip.frames.size();++i) {
        const float t=float(i*1000./PianoLeap::fps-650.);
        hand(clip.frames[i],0,t,left);
        hand(clip.frames[i],1,t,right);
    }
    clip.restart();
}
}
