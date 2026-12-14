#pragma once
#include "PianoLeap.h"
#include "FingerDemo.h"

namespace coordination {
inline constexpr const char* titles[]={"双手轮答","双手齐落","左手保持"};
inline constexpr const char* goals[]={"左手先弹两音    右手接上","两手一起落键    松开再弹","按住左手    右手换音"};
inline constexpr const char* studies[]={"音阶","琶音","和弦"};
inline constexpr const char* look[]={"注意拇指怎样穿过手掌","看手腕怎样带动换位","听两手怎样一起落键"};
// One beat per cell. MIDI pitch, not a physical finger measurement.
inline void build(PianoLeap& clip,int lesson) {
    constexpr int cells[3][2][8]={
        {{48,50,0,0,52,50,0,0},{0,0,60,62,0,0,64,62}},
        {{48,0,50,0,52,0,48,0},{60,0,62,0,64,0,60,0}},
        {{48,0,55,0,48,0,55,0},{60,62,64,62,64,62,60,62}}
    };
    constexpr int beat=60, lead=60;
    clip.frames.clear();
    clip.frames.resize(lead+8*beat+15);
    for(int h=0;h<2;h++) {
        for(int i=0;i<int(clip.frames.size());i++){
            auto& frame=clip.frames[i];
            FingerDemo demo;
            demo.side=h?1:2;
            for(int b=0;b<8;++b) {
                int note=cells[lesson][h][b];
                if(!note) continue;
                int t=i-lead-b*beat;
                int length=lesson==2 && !h?105:39;
                if(t< -13 || t>=length+8) continue;
                int f=h?(note-60)/2+1:note==55?1:5-(note-48)/2;
                demo.finger=f;
                float u=std::min(1.f,std::min((t+13)/13.f,(length+8-t)/8.f));
                demo.press=u*u*(3-2*u);
                if(t>=0 && t<length) {
                    frame.keys.set(note);
                    frame.finger[note]=5*h+f;
                    frame.mask[h]=1u<<(f-1);
                }
            }
            demo.pose(frame.hand[h].data(),.0236f);
            if(!h) for(auto& v:frame.hand[h]) v.x-=3*.0236f; // thumb G3
        }
    }
    clip.restart();
    clip.rate=2;
}
}
