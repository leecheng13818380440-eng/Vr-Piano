#include "../XrSamples/XrPassthrough/Src/LessonHistory.h"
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
    for (bool strict : {false,true}) {
        Lesson l;
        l.practiceMode(strict);
        l.start(Exercise::ThreeFingers);
        const Key key{0,0,.0118f,.076f};
        auto tick=[&](double t,int note=0) {
            std::vector<practice::Change> events;
            if (note) events.push_back({note,true,t});
            return l.update({t,t==10?10.:.014,true,true,false,key,{},events});
        };
        tick(10);
        assert(tick(10.2,62)->verdict==Verdict::WrongKey && l.step()==0);
        tick(11,60);
        assert(!tick(11.080) && l.checkingFinger());
        assert(tick(11.120)->verdict==Verdict::FingerUnclear);
        assert(l.step()==(strict?0:1) && !l.summary().firstCorrect);
        if (!strict) {
            tick(12,62);
            assert(!tick(12.08));
            assert(tick(12.10,64)->verdict==Verdict::FingerUnclear);
            tick(12.12);
            assert(tick(12.22)->verdict==Verdict::FingerUnclear && l.step()==3);
            tick(13,62); tick(13.13);
            tick(14,60); tick(14.13);
            assert(l.phase()==Phase::Complete && l.summary().unclear==5);
            assert(!l.summary().direct && !l.summary().adapted);
            History history;
            const auto path=std::string(argv[1])+"/mode.txt";
            history.open(path);
            history.finish(l,100);
            history.open(path);
            assert(history.rows().size()==1 && history.rows().front().normal);
            assert(history.encode().find("normal")==std::string::npos);
        }
        Rig r;
        r.lesson.practiceMode(strict);
        r.lesson.start(Exercise::ThreeFingers);
        r.lesson.update({10,10,true,true,false,r.key,{},{}});
        r.play(60,2,false,false,false,.040f);
        assert(r.lesson.result().verdict==Verdict::WrongFinger);
        assert(r.lesson.step()==(strict?0:1) && r.lesson.summary().wrongFingers==1);
        r.play(strict?60:62,strict?1:2,false,false,false,.040f);
        assert(r.lesson.summary().direct==(strict?0:1));
    }
    Rig trained;
    trained.lesson.openProfiles(argv[1]);
    trained.lesson.practiceMode(false);
    trained.lesson.start(Exercise::ThreeFingers);
    trained.lesson.update({10,10,true,true,false,trained.key,{},{}});
    trained.play(60,1,false,false,false,.043f);
    assert(trained.lesson.summary().adapted==1);
    trained.play(62,3,false,false,false,.043f);
    assert(trained.lesson.summary().adapted==1);
    // Delayed contact is observed only when the initial decision is unclear.
    Lesson slow;
    slow.practiceMode(true);
    slow.start(Exercise::ThreeFingers);
    const Key footprint{0,0,.0118f,.076f};
    slow.update({10,10,true,true,false,footprint,{},{}});
    for(int i=-8;i<=12;++i){
        Tips t{};
        for(int f=0;f<5;++f) t[f]=OVR::Vector3f{f*.025f,.045f,.040f};
        if(i>=8) t[0]->y=.010f;
        std::vector<practice::Change> midi;
        if(!i) midi.push_back({60,true,11});
        slow.update({11+i*.01,.010,true,true,false,footprint,t,midi});
        if(i==7) assert(slow.step()==0);
    }
    assert(slow.step()==1 && slow.result().verdict==Verdict::Match);
    std::cout<<"PASS normal/strict, history, queued note, learning guard and late contact\n";
    std::cout<<"PASS hand fit: left/right, lost joints, MIDI, shared motion, cancel, persistence, wrong finger\n";
}
