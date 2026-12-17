#pragma once
#include "OVR_Math.h"
#include "ChopinContacts.h"
#include <algorithm>
#include <array>
#include <bitset>
#include <cmath>
#include <cstring>
#include <sstream>
#include <vector>

// Derived noncommercial study, see assets/FurElise-NOTICE.txt.
struct PianoLeap {
    using V=OVR::Vector3f;
    using Pose=std::array<V,26>;
    struct Frame {
        Pose hand[2];
        std::bitset<128> keys;
        std::array<unsigned char,128> finger{}; // 1..5 left, 6..10 right
        unsigned mask[2]{};
    };
    struct Pulse {double time;int numerator,denominator;};
    std::vector<Pulse> sixteenths;
    std::vector<Frame> frames;
    static constexpr double fps=60000./1001.;
    double cursor=0;
    bool paused=false;
    int rate=1;
    float fineSpeed=0;
    float speed() const { return fineSpeed>0?fineSpeed:rate==0 ? .25f : rate==1 ? .5f : 1.f; }
    int bpm(double reference) const {return int(std::lround(reference*speed()));}
    void nudge(double reference,int delta) {
        fineSpeed=float(std::clamp(bpm(reference)+delta,int(std::ceil(.2*reference)),int(std::round(reference)))/reference);
    }
    void restart() { cursor=0; paused=false; rate=1; }
    bool load(const std::string& source) {
        std::istringstream in(source);
        std::string tag;
        int count;
        if (!(in>>tag>>count) || tag!="FE1" || count!=360) return false;
        std::vector<Frame> next(count);
        for(auto& frame:next) {
            int size;
            if (!(in>>size) || size<0 || size>16) return false;
            for(int i=0;i<size;++i) {
                int key;
                if (!(in>>key) || key<28 || key>100) return false;
                frame.keys.set(key);
            }
            for(auto& h:frame.hand) for(auto& p:h) {
                int x,y,z;
                if (!(in>>x>>y>>z) || x< -6000 || x>6000 || y< -500 || y>3000 ||
                    z< -2000 || z>5000) return false;
                p={x*.0001f,y*.0001f,z*.0001f};
            }
        }
        if (in>>tag) return false;
        size_t event=0;
        for(int i=0;i<count;++i) {
            auto& frame=next[i];
            for(int k=28;k<=100;++k) if(frame.keys[k]) {
                if(i && next[i-1].keys[k]) frame.finger[k]=next[i-1].finger[k];
                else {
                    if(event>=std::size(chopin::attacks)) return false;
                    const auto& a=chopin::attacks[event++];
                    if(a.frame!=i || a.midi!=k) return false;
                    frame.finger[k]=a.finger+1;
                }
                const int f=frame.finger[k]-1;
                frame.mask[f/5]|=1u<<(f%5);
            }
        }
        if(event!=std::size(chopin::attacks)) return false;
        frames.swap(next);
        restart();
        return true;
    }
    static constexpr size_t moonFrames=16309, moonHeader=4+400*moonFrames;
    bool loadMoon(const void* data,size_t bytes) {
        return loadCapture(data,bytes,"M81A",moonFrames,1475);
    }
    static constexpr size_t studyFrames=951,studyHeader=4+400*studyFrames;
    static constexpr int cuts[]={0,465,701,951};
    bool loadStudy(const void* data,size_t bytes) {
        return loadCapture(data,bytes,"S105",studyFrames,185);
    }
    bool loadCapture(const void* data,size_t bytes,const char* tag,size_t count,int expected,size_t header=4) {
        if(!data || bytes<header+400*count || std::memcmp(data,tag,4)) return false;
        auto p=static_cast<const unsigned char*>(data)+header;
        std::vector<Frame> next(count);
        int attacks=0;
        std::bitset<128> previous;
        for(auto& frame:next) {
            for(auto& hand:frame.hand) for(auto& joint:hand) for(int j=0;j<3;++j) {
                int16_t v;
                std::memcpy(&v,p,2);
                p+=2;
                if(v < -10000 || v > 10000) return false;
                joint[j]=v*.0001f;
            }
            unsigned used=0;
            for(int key=21;key<=108;++key) {
                int f=*p++;
                if(!f) continue;
                if(f>11 || key<27 || key>100) return false;
                frame.keys.set(key);
                if(!previous[key]) ++attacks;
                if(f==11) continue; // key known, fingertip uncertain
                if(used & (1u<<f)) return false;
                used|=1u<<f;
                frame.finger[key]=f;
                frame.mask[(f-1)/5]|=1u<<((f-1)%5);
            }
            previous=frame.keys;
        }
        if(attacks!=expected) return false;
        frames.swap(next);
        restart();
        return true;
    }
    void advance(double dt) {
        if (!paused && !frames.empty())
            cursor=std::fmod(cursor+std::clamp(dt,0.,.10)*fps*speed(),double(frames.size()+24));
    }
    int index() const { return std::min(int(cursor),int(frames.size())-1); }
    bool gap() const { return cursor>=frames.size(); }
    V joint(int side,int j,double delay=0) const {
        double f=std::clamp(cursor-delay,0.,double(frames.size()-1));
        int i=int(f), k=std::min(i+1,int(frames.size())-1);
        const auto& a=frames[i].hand[side][j];
        return a+(frames[k].hand[side][j]-a)*float(f-i);
    }
    // Source-time envelopes freeze on pause and do not cross the loop boundary.
    std::array<float,5> fingerLight(int side,bool waiting=false) const {
        std::array<float,5> light{};
        if(frames.empty() || gap() || waiting) return light;
        for(int j=-5;j<=7;++j) {
            const int i=index()+j;
            if(!j || i<0 || i>=int(frames.size())) continue;
            unsigned mask=frames[i].mask[side];
            const float distance=j>0?float(i-cursor):float(cursor-i-1);
            const float w=std::clamp(1-distance/(j>0?7.f:5.f),0.f,1.f);
            const float strength=(j>0?.36f:.52f)*w*w*(3-2*w);
            for(int f=0;f<5;++f) if(mask&(1u<<f)) light[f]=std::max(light[f],strength);
        }
        return light;
    }
    bool jump() const {
        // Lead into the two large leftward leaps at frames 108 and 228.
        // Keep the cue steady across the approach, landing and release.
        return (cursor>=76 && cursor<134) || (cursor>=196 && cursor<254);
    }
};
