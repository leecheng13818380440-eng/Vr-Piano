#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include "../XrSamples/XrPassthrough/Src/FingerDemo.h"
#include <fstream>
#include <iostream>
#include <cassert>

int main(int argc,char** argv) {
    assert(argc==2);
    std::ifstream in(argv[1],std::ios::binary);
    std::string song((std::istreambuf_iterator<char>(in)),{});
    using namespace ghost;
    Lesson l;
    assert(l.loadTigers(song));
    l.start(Exercise::Tigers);
    assert(l.noteCount()==32);
    int keys[]={60,62,64,60,60,62,64,60,64,65,67,64,65,67,
        67,69,67,65,64,60,67,69,67,65,64,60,60,55,60,60,55,60};
    int fingers[]={1,2,3,1,1,2,3,1,3,4,5,3,4,5,
        4,5,4,3,2,1,4,5,4,3,2,1,4,1,4,4,1,4};
    double clock=0;
    auto frame=[&](double dt, int key=0) {
        clock+=dt;
        std::vector<practice::Change> changes;
        if(key) changes.push_back({std::abs(key),key>0,clock});
        return l.update({clock,dt,true,true,false,{0,0,.011f,.068f},{},changes});
    };
    for(int i=0;i<32;++i) {
        assert(l.target() && l.step()==i && l.target()->midi==keys[i]);
        assert(l.target()->finger==fingers[i]);
        auto duration=l.duration();
        frame(.22);
        auto p=l.placement();
        FingerDemo d;
        d.side=1; d.finger=fingers[i]; d.press=l.press(); d.thumbReach=p.reach;
        FingerDemo::V pose[26];
        d.pose(pose,.0236f);
        auto tip=pose[5*fingers[i]];
        assert(std::abs(tip.x+.0236f*(p.shift-Melody::white(keys[i])))<1e-5f);
        assert(tip.y+p.lift<.006f);
        frame(duration-.22+.00001);
    }
    assert(l.phase()==Phase::Follow && std::abs(clock-25.6)<.001);
    assert(frame(.01,61)->verdict==Verdict::WrongKey && l.step()==0);
    frame(.02,-61);
    l.practiceMode(false);
    for(int key:keys) {
        frame(.02,key);
        auto r=frame(.13);
        assert(r && r->verdict==Verdict::FingerUnclear);
        frame(.02,-key);
    }
    assert(l.phase()==Phase::Complete && l.summary().unclear==32);
    l.start(Exercise::Tigers);
    l.beginFit();
    assert(l.noteCount()==5 && l.placement().shift==0);
    l.start(Exercise::Tigers);
    frame(2.5);
    l.skipWatch();
    assert(l.phase()==Phase::Follow && l.step()==0);
    std::cout<<"Tigers PASS: 32 keys, fingers, contacts, 25.6s, retry, follow and skip\n";
}
