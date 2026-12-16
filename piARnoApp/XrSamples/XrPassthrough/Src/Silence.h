#pragma once
#include "Moonlight.h"

// Call of Silence (Hiroyuki Sawano). A short, simplified study based on the
// supplied score image (arr. Zacky The Pianist), not a motion capture.
// One beat = 1000 ms. Fingering slots run from thumb to little finger.
namespace silence {
using moon::Shape;
inline constexpr Shape right[]={
    {0,{0,0,68}}, {500,{0,0,0,69}},
    {1000,{0,0,68}}, {3000,{64,0,0,0,71}},
    {4000,{0,0,68}}, {4500,{0,0,0,69}},
    {5000,{64,0,0,0,71}}, {8500,{0,0,68}},
    {9000,{64,0,68},4}, {11000,{64,0,68},5},
    {12000,{0,66}}, {12500,{0,0,0,0,71}},
    {13500,{0,0,0,69}}, {14000,{0,0,68}},
    {16000,{0,0,68},4}, {16500,{0,0,0,69}},
    {17000,{0,0,68,0,71}}, {19000,{64,0,0,0,71},16},
    {20000,{0,0,68}}, {20500,{0,0,0,69}},
    {21000,{64,0,0,0,71}}, {25000,{}}
};
inline constexpr Shape left[]={
    {1000,{52,47,0,0,40}}, {3000,{54,49,0,0,42},31},
    {5000,{54,0,47,0,44},31}, {7000,{49,44,0,0,37}},
    {9000,{52,47,0,0,40}}, {11000,{54,49,0,0,42},31},
    {13000,{52,0,49,0,45}}, {17000,{52,47,0,0,40},31},
    {19000,{54,49,0,0,42},31}, {21000,{52,0,47,0,45}},
    {25000,{}}
};
inline constexpr int frames=int(26.1*PianoLeap::fps);
inline void build(PianoLeap& clip) {
    clip.frames.assign(frames, PianoLeap::Frame{});
    for(int i=0;i<frames;++i) {
        const float t=float(i*1000./PianoLeap::fps-650.);
        moon::hand(clip.frames[i],0,t,left);
        moon::hand(clip.frames[i],1,t,right);
    }
    clip.restart();
}
}
