#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include <cassert>
#include <iostream>

using namespace ghost;
struct Rig {
    Lesson lesson;
    double now=10;
    Key key{0,0,.0118f,.076f};
    Rig() { assert(lesson.loadScore("60 1 1 62 2 1 | 64 3 1")); }
    void play(int midi,int finger,bool lost=false,bool offline=false,bool flat=false,float height=.060f) {
        for(int k=-10;k<=7;++k) {
            now+=.014;
            handfit::Pose pose{};
            pose.valid=!lost;
            Tips tips{};
            for(int i=0;i<5;++i) {
                const auto x=(lesson.leftHand()?-1:1)*(i+1-finger)*.023f;
                float h=height;
                if(k>=0 && (flat || i+1==finger)) h-=.013f;
                pose.digits[i]={x,h,.035f,.004f,h};
                // Elevated estimates outside standard contact height.
                tips[i]=OVR::Vector3f{x,h,.035f};
            }
            std::vector<practice::Change> events;
            if(k==0) events.push_back({midi,true,now});
            lesson.update({now,.014,true,!offline,false,key,tips,events,pose});
        }
    }
};

int main(int argc,char** argv) {
    assert(argc==2);
    handfit::Joints joints{};
    for(int i=0;i<26;++i) joints[i]=OVR::Vector3f{0,.01f*i,0};
    assert(handfit::pose(joints).valid);
    for(int i=0;i<26;++i) {
        auto bad=joints;
        bad[i].reset();
        assert(!handfit::pose(bad).valid);
    }
    for(bool left:{true,false}) {
        Rig r;
        auto& l=r.lesson;
        auto mode=left?Exercise::LeftFirst:Exercise::FiveFingers;
        l.openProfiles(argv[1]);
        l.start(mode);
        assert(!l.fitted());
        l.beginFit();
        const int base=left?48:60, first=left?5:1;
        r.play(base+2,first);
        assert(l.step()==0 && l.result().verdict==Verdict::WrongKey);
        r.play(base,first,true);
        r.play(base,first,false,true);
        r.play(base,first,false,false,true);
        assert(l.step()==0 && !l.fitted());
        int i=0;
        for(int offset:{0,2,4,5,7}) {
            assert(l.step()==size_t(i) && l.target()->midi==base+offset);
            r.play(base+offset,left?5-i:1+i);
            ++i;
        }
        assert(l.fitted() && l.fitSaved() && !l.fitting() && l.phase()==Phase::Watch);
        assert(!l.summary().wrongKeys);
        Rig again;
        again.lesson.openProfiles(argv[1]);
        again.lesson.start(mode);
        assert(again.lesson.fitted());
        again.lesson.beginFit();
        again.play(base,first);
        again.lesson.stop();
        again.lesson.start(mode);
        assert(again.lesson.fitted());
        again.lesson.update({20,20,true,true,false,again.key,{},{}});
        again.now=20;
        assert(again.lesson.phase()==Phase::Follow);
        // Above the generic strike band, only the saved template can decide.
        Rig plain;
        plain.lesson.start(mode);
        plain.lesson.update({20,20,true,true,false,plain.key,{},{}});
        plain.now=20;
        plain.play(base,first,false,false,false,.077f);
        assert(plain.lesson.result().verdict==Verdict::FingerUnclear);
        again.play(base,3,false,false,false,.077f);
        assert(again.lesson.result().evidence==Evidence::Personal);
        assert(again.lesson.result().verdict==Verdict::WrongFinger);
        again.play(base,first,false,false,false,.077f);
        assert(again.lesson.result().evidence==Evidence::Personal);
        assert(again.lesson.step()==1);
    }
    std::cout<<"PASS hand fit: left/right, lost joints, MIDI, shared motion, cancel, persistence, wrong finger\n";
}
