#pragma once
#include "Duet.h"
#include "PerformanceScore.h"
#include <stdexcept>
namespace desktop {
inline constexpr const char* basics[]={"三指入门","五指往返","右手完整乐句","右手第一句","右手第二句","左手完整乐句","左手第一句","左手第二句","两只老虎","小星星","节奏考场","读谱级进","读谱跳进","拇指穿越","音阶往返","分解和弦"};
    using E=ghost::Exercise;
template<class Read> PianoLeap basic(int i, Read readSmall,int* part=nullptr){
        ghost::Lesson lesson;
        if(!lesson.loadScore(readSmall("footsteps.lesson"))||
           !lesson.loadSong(readSmall("star.mid"),E::Star)||
           !lesson.loadSong(readSmall("tigers.mid"),E::Tigers))throw std::runtime_error("score");
        lesson.start(E(i));
        int hand=lesson.leftHand()?0:1;
        if(part)*part=hand+1;
        PianoLeap clip;
        for(size_t j=0;j<lesson.noteCount();j++){
            const auto& n=lesson.scoreNote(j);
            const int duration=lround(lesson.scoreDuration(j)*PianoLeap::fps);
            for(int t=0;t<duration;t++){
                PianoLeap::Frame frame{};
                FingerDemo demo;
                demo.side=hand?1:2;demo.finger=n.finger;
                demo.press=std::clamp((duration*.8f-t)/6,0.f,1.f);
                auto& joints=frame.hand[hand];
                demo.pose(joints.data(),.0236f);
                float origin=scoreview::step(n.midi)*.0236f-joints[n.finger*5].x;
                for(auto& v:joints)v.x+=origin;
                if(t<duration*.72){
                    frame.keys.set(n.midi);
                    frame.finger[n.midi]=hand*5+n.finger;
                    if(n.finger>=1&&n.finger<=5)frame.mask[hand]=1u<<(n.finger-1);
                }
                clip.frames.push_back(frame);
            }
        }
        if(clip.frames.empty())throw std::runtime_error("empty");
        clip.frames.insert(clip.frames.begin(),lesson.pulse()?180:42,PianoLeap::Frame{});
 return clip;
}
}
