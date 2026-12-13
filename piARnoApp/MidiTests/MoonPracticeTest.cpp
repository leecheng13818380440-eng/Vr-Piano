#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include <cassert>
#include <fstream>
#include <iostream>
int main(int argc,char** argv) {
    assert(argc==2);
    PianoLeap clip;
    std::vector<char> header(PianoLeap::moonHeader);
    std::ifstream file(argv[1],std::ios::binary);
    assert(file.read(header.data(),header.size()));
    assert(clip.loadMoon(header.data(),header.size()));
    MoonPractice p;
    p.start(clip);
    assert(p.enabled && p.stop()==56 && clip.speed()==.5f);
    auto tick=[&](std::vector<practice::Change> input={},bool reset=false) {
        p.update(clip,.05,true,reset,input);
    };
    tick({{65,true},{65,false}});
    for(int i=0;i<60;++i) tick();
    assert(clip.cursor==56 && p.missing().count()==2);
    tick({{66,true},{66,false}});
    assert(!p.completed() && p.wrong==66);
    tick({{65,true},{65,false}});
    assert(!p.completed() && p.missing().count()==1 && p.missing()[68]);
    clip.paused=true;
    tick({{68,true},{68,false}});
    assert(!p.completed());
    clip.paused=false;
    tick({{68,true}},true);
    assert(p.missing().count()==2);
    tick({{68,false},{65,true},{65,false},{68,true},{68,false}});
    assert(p.completed()==1 && p.stop()==91);
    p.restart(clip);
    int strikes=0;
    for(int i=0;i<40000 && !p.done();++i) {
        if(!p.waiting(clip.cursor)) {tick();continue;}
        const auto target=p.missing();
        assert(target.any() && !target[27]);
        const auto& f=clip.frames[clip.index()];
        assert((f.keys & target)==target);
        auto prior=p.completed();
        for(int k=28;k<=100;++k) if(target[k]) {
            tick({{k,true},{k,false}});
            ++strikes;
        }
        assert(p.completed()==prior+1);
    }
    assert(p.done() && p.completed()==874 && strikes==1473);
    tick();
    assert(clip.cursor==14863);
    p.restart(clip);
    assert(!p.completed() && p.stop()==56 && !clip.cursor);
    std::cout<<"Moon practice OK: 874 groups, 1473 onsets, restart, pause, reset, wrong key and split chords"<<std::endl;
}
