#include "../XrSamples/XrPassthrough/Src/GrandPiano.h"
#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include <fstream>
#include <iostream>
#include <cassert>
using namespace ghost;

int main(int argc,char** argv) {
    assert(argc>=2);
    auto read=[&](const char* name){
        std::ifstream input(std::string(argv[1])+"/"+name,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(input),{});
    };
    GrandPiano piano;
    auto samples=read("grand.pcm");
    assert(!piano.load(nullptr,0));
    assert(piano.load(samples.data(),samples.size()));
    std::ofstream output;
    if(argc==3) output.open(argv[2],std::ios::binary);
    float peak=0;
    auto block=[&](bool write=false){
        float buffer[800];
        piano.render(buffer,800);
        float maximum=0;
        for(float x:buffer) {
            assert(std::isfinite(x) && std::abs(x)<=1.f);
            maximum=std::max(maximum,std::abs(x));
        }
        peak=std::max(peak,maximum);
        if(write && output.is_open()) output.write((const char*)buffer,sizeof(buffer));
        return maximum;
    };
    auto stop=[&](){
        piano.silence();
        block(); block();
        assert(block()==0);
    };
    for(int k=27;k<=100;++k){
        assert(piano.finger(k,1)==1);
        assert(block()>.003f);
        assert(!piano.finger(k,.95f));
        stop();
    }
    Lesson l;
    assert(l.loadSong(read("star.mid"),Exercise::Star));
    assert(l.loadTigers(read("tigers.mid")));
    assert(l.loadScore(read("footsteps.lesson")));
    for(auto id:{Exercise::Star,Exercise::Tigers,Exercise::LeftFull,Exercise::Full,
                 Exercise::ThreeFingers,Exercise::FiveFingers}) {
        l.start(id);
        size_t strikes=0;
        for(int i=0;i<5000 && l.phase()==Phase::Watch;++i) {
            l.update({i/60.,1./60,true,false,false,{},{},{}});
            if(l.phase()!=Phase::Watch) break;
            const int hit=piano.finger(l.target()->midi,l.press());
            if(hit) assert(l.step()==strikes++);
            auto level=block(id==Exercise::Star);
            if(hit) assert(level>.003f);
        }
        assert(strikes==l.noteCount() && l.phase()==Phase::Follow);
        std::cout<<"lesson "<<int(id)<<" attacks "<<strikes<<"\n";
        stop();
    }
    PianoLeap clip;
    assert(clip.load(read("chopin.leap")));
    int total=0;
    for(auto& frame:clip.frames) {
        total+=piano.keys(frame.keys);
        block();
    }
    assert(total==105);
    stop();
    std::cout<<"Chopin attacks "<<total<<" peak "<<peak<<" mute OK\n";
}
