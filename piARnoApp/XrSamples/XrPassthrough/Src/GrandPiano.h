#pragma once
#include <array>
#include <algorithm>
#include <atomic>
#include <bitset>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <vector>

// The render thread publishes strikes and releases. Only the audio callback
// touches the voices. No locks, allocation or file access on the audio thread.
class GrandPiano {
    static constexpr int count=17, length=52800, low=27, high=100;
    struct Voice {
        int key=-1, base=0;
        float cursor=0, step=0, gain=1, fade=1;
    };
    std::vector<int16_t> samples;
    std::array<Voice,16> voices{};
    std::array<std::atomic<unsigned>,high-low+1> commands{};
    std::array<unsigned,high-low+1> seen{};
    std::bitset<128> down;
    std::array<float,high-low+1> rates{};
    unsigned serial=0;
    // The 17 samples cover MIDI 42..90 in minor thirds.
    static int sampleRoot(int key) { return std::clamp((key-42+1)/3,0,count-1); }
    void receive() {
        for(int i=0;i<=high-low;++i) {
            const unsigned msg=commands[i].load(std::memory_order_relaxed);
            if(msg==seen[i]) continue;
            const int key=low+i;
            for(auto& v:voices) if(v.key==key)
                v.fade=(msg&2) ? .994f : .99938f;
            // Retain very short notes even if two visual updates fit in one buffer.
            if((msg>>2)!=(seen[i]>>2) && !(msg&2)) {
                auto* slot=&voices[0];
                for(auto& v:voices) {
                    if(v.key<0) {slot=&v;break;}
                    if(v.cursor>slot->cursor) slot=&v;
                }
                int root=sampleRoot(key);
                *slot={key,root*length,0,rates[i],1,(msg&1)?1.f:.99938f};
            }
            seen[i]=msg;
        }
    }
public:
    GrandPiano() {
        for(auto& c:commands) c.store(0);
        for(int i=0;i<=high-low;++i) rates[i]=.5f*std::pow(2.f,(low+i-42-3*sampleRoot(low+i))/12.f);
    }
    bool load(const void* data,size_t bytes) {
        if(!data || bytes!=count*length*sizeof(int16_t)) return false;
        samples.resize(count*length);
        std::memcpy(samples.data(),data,bytes);
        return true;
    }
    int keys(const std::bitset<128>& now) {
        if(now==down) return 0;
        int attacks=0;
        for(int k=low;k<=high;++k) if(down[k]!=now[k]) {
            auto& c=commands[k-low];
            if(now[k]) {
                c.store((++serial<<2)|1u,std::memory_order_relaxed);
                ++attacks;
            } else c.store(c.load(std::memory_order_relaxed)&~1u,std::memory_order_relaxed);
        }
        down=now;
        return attacks;
    }
    int finger(int key,float pressure) {
        std::bitset<128> next;
        if(key>=low && key<=high && pressure>=(down[key]?.25f:.70f)) next.set(key);
        return keys(next);
    }
    void silence() {
        down.reset();
        for(auto& c:commands) c.store((c.load(std::memory_order_relaxed)&~3u)|2u,std::memory_order_relaxed);
    }
    void render(float* output,int frames) {
        std::fill_n(output,frames,0.f);
        if(samples.empty()) return;
        receive();
        for(auto& v:voices) {
            if(v.key<0) continue;
            for(int j=0;j<frames;++j) {
                int i=int(v.cursor);
                if(i+1>=length || v.gain<.0005f) {v.key=-1;break;}
                const int16_t* p=samples.data()+v.base+i;
                float value=p[0]+(p[1]-p[0])*(v.cursor-i);
                output[j]+=value*(.73f/32768)*v.gain;
                v.cursor+=v.step;
                v.gain*=v.fade;
            }
        }
        for(int j=0;j<frames;++j) {
            float x=output[j];
            if(std::abs(x)>.8f) output[j]=std::copysign(.8f+.2f*std::tanh((std::abs(x)-.8f)*5),x);
        }
    }
};
