#include "../XrSamples/XrPassthrough/Src/PerformanceScore.h"
#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/Moonlight.h"
#include <cassert>
#include <fstream>
#include <iostream>
using namespace scoreview;

static void validate(const Drawing& d) {
    assert(!d.indices.empty() && d.indices.size()%3==0);
    assert(d.colors.size()==d.vertices.size()/3*4);
    for(auto i:d.indices) assert(i<d.vertices.size()/3);
    for(auto v:d.vertices) assert(std::isfinite(v) && std::abs(v)<1);
}
int main(int argc,char** argv) {
    assert(argc==3 && step(60)==0 && step(64)==2 && step(43)==-10);
    assert(sharp(61) && !sharp(60) && !sharp(65));
    Timeline score;
    Drawing d;
    PianoLeap clip;
    moon::build(clip);
    score.capture(clip);
    assert(score.notes.size()==52);
    std::ifstream in(argv[1]);
    assert(clip.load(std::string(std::istreambuf_iterator<char>(in),{})));
    score.capture(clip);
    assert(score.notes.size()==105);
    std::vector<char> header(PianoLeap::moonHeader);
    std::ifstream file(argv[2],std::ios::binary);
    assert(file.read(header.data(),header.size()));
    assert(clip.loadMoon(header.data(),header.size()));
    score.capture(clip);
    assert(score.notes.size()==1475);
    for(const auto& n:score.notes) {
        const auto& f=clip.frames[size_t(std::llround(n.start*PianoLeap::fps))];
        int digit=f.finger[n.midi];
        assert(n.finger==(digit?(digit-1)%5+1:0));
    }
    Timeline trial;
    trial.add(0,.3,60,0,5);
    trial.add(0,.3,64,-1);
    std::bitset<128> hits;
    auto lane=[](int k){return float(k-60)*12;};
    int digits=0;
    d.waterfall(trial,0,lane,[&](const Note& n,float,float,float,bool finger){
        if(finger) {assert(n.midi==60 && n.finger==5); ++digits;}
    },&hits);
    assert(digits==1);
    const auto waiting=d.vertices;
    hits.set(60);
    d.waterfall(trial,0,lane,[](const Note&,float,float,float,bool){},&hits);
    assert(d.vertices.size()>waiting.size());
    validate(d);
    int lowest=0;
    for(size_t i=0;i<clip.frames.size();++i) {
        double t=i/PianoLeap::fps;
        Window page(t);
        assert(page.x(t)>-280 && page.x(t)<230);
        std::bitset<128> active;
        for(auto& n:score.notes) if(page.active(n)) active.set(n.midi);
        assert(active==clip.frames[i].keys);
        if(i%17 && !active[27]) continue;
        if(active[27]) ++lowest;
        d.staff(score,t);
        validate(d);
        d.waterfall(score,t,[](int k){assert(k>=28 && k<=100);return (k-60)*12.f;});
        validate(d);
    }
    assert(lowest>0);
    for(int rate=0;rate<3;++rate) {
        clip.restart();
        clip.rate=rate;
        clip.advance(.05);
        auto t=clip.cursor/PianoLeap::fps;
        assert(std::abs(t-.05*clip.speed())<1e-6);
        d.staff(score,t);
        auto paused=d.vertices;
        clip.paused=true;
        clip.advance(.05);
        d.staff(score,clip.cursor/PianoLeap::fps);
        assert(paused==d.vertices);
    }
    std::cout<<"All 16309 frame key states, score geometry, range, pause and speed OK"<<std::endl;
}
