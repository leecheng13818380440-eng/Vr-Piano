#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>

// One producer (interaction frame), one consumer (48 kHz AAudio callback).
class UiClick {
    std::atomic<bool> pending{false};
    bool sent=false;
    int cursor=length;
public:
    static constexpr int length=2880;
    void frame(){sent=false;}
    void press(){
        if(!sent){pending.store(true);sent=true;}
    }
    // Only reset after the audio callback has stopped.
    void reset(){pending.store(false);cursor=length;sent=false;}
    void mix(float* samples,int count){
        if(pending.exchange(false))cursor=0;
        for(int i=0;i<count && cursor<length;++i,++cursor){
            const float t=float(cursor),release=1.f-t/length;
            const float edge=std::max(0.f,1.f-t/340.f);
            const float attack=std::min(1.f,t/36.f);
            const float body=.115f*std::sin(t*.079f)+.052f*std::sin(t*.146f);
            const float tap=.075f*edge*edge*std::sin(t*.31f);
            samples[i]=std::clamp(samples[i]+attack*(release*release*body+tap),-1.f,1.f);
        }
    }
};
