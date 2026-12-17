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
    Timeline grid;
    for(int i=0;i<20;i++)grid.add(.2+i*.5,.2+i*.5+(i%3==0?.12:i%3==1?.25:1.),60+i%6,1,1+i%5);
    grid.estimate();
    assert(std::abs(grid.bpm()-120)<.001 && grid.origin==.2);
    for(double t:{0.,.2,2.2,4.1999,4.2,4.201,9.5}){
        d.staff(grid,t);validate(d);
        auto frozen=d.vertices;
        d.staff(grid,t);assert(frozen==d.vertices);
    }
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
    Cues fixed;
    fixed.targets.set(60).set(61);
    d.landing(fixed,lane);
    validate(d);
    assert(Drawing::targetY(61)-Drawing::targetY(60)>22);
    auto both=d.indices.size();
    fixed.targets.reset(60);
    d.landing(fixed,lane);
    assert(both==2*d.indices.size());
    fixed.prepare(.3,fixed.targets);
    d.landing(fixed,lane);
    validate(d);
    assert(d.indices.size()==both/2);
    fixed.intensity=0;
    d.landing(fixed,lane);
    assert(d.indices.empty());
    for(double rate:{.2,.5,1.}) {
        Cues quick;quick.rate=rate;
        quick.prepare(2.01*rate,std::bitset<128>{}.set(60));
        assert(quick.strength()==0);
        quick.upcoming[0].ahead=1.8*rate;
        assert(quick.strength()==1);
        quick.upcoming[0].ahead=.5*rate;
        quick.prepare(.88*rate,std::bitset<128>{}.set(62));
        assert(quick.secondStrength()>.6f);
        d.landing(quick,lane);validate(d);
        auto twoRows=d.indices.size();
        quick.upcoming[1].keys=quick.upcoming[0].keys;
        d.landing(quick,lane);validate(d);
        assert(d.indices.size()<twoRows);
        quick.targets.set(60);
        assert(!quick.secondStrength());
        quick.targets.reset();
        quick.upcoming[1].ahead=1.25*rate;
        assert(!quick.secondStrength());
        quick.intensity=0;
        assert(!quick.strength() && !quick.secondStrength());
    }
    // Repeated D#: the waiting arrow owns the lane until the MIDI strike.
    for(double speed:{.2,.5,1.}){
        Cues repeat;
        repeat.rate=speed;
        repeat.targets.set(63);
        repeat.prepare(.42*speed,repeat.targets);
        assert(repeat.previewKeys().none());
        d.landing(repeat,lane);validate(d);
        auto waitingShape=d.vertices;
        repeat.count=0;
        d.landing(repeat,lane);
        assert(d.vertices==waitingShape);
        repeat.prepare(.42*speed,repeat.targets);
        repeat.targets.reset();
        assert(repeat.previewKeys()[63]);
        d.landing(repeat,lane);validate(d);
        const auto ring=d.vertices;
        const auto ink=d.colors;
        for(double sec:{.21,.08,.01,.001}){
            repeat.upcoming[0].ahead=sec*speed;
            d.landing(repeat,lane);
            assert(d.vertices==ring && d.colors==ink);
        }
        repeat.upcoming[0].keys.set(66);
        repeat.partial.set(63);
        assert(repeat.previewKeys().count()==1 && repeat.previewKeys()[66]);
        repeat.partial.reset();
        repeat.upcoming[0].keys.reset(66);
        Timeline blank;
        d.waterfall(blank,0,lane,[](const Note&,float,float,float,bool){},&hits);
        auto base=d.vertices.size();
        repeat.upcoming[0].ahead=.42*speed;
        d.waterfall(blank,0,lane,[](const Note&,float,float,float,bool){},&hits,repeat);
        assert(d.vertices.size()==base+12); // one lane strip, no moving dot
    }
    Cues preview;
    preview.prepare(2.05,std::bitset<128>{}.set(60));
    assert(!preview.strength());
    preview.count=0;
    preview.prepare(2.05,std::bitset<128>{}.set(60).set(61));
    assert(preview.strength()>0);
    preview.upcoming[0].ahead=.3;
    d.landing(preview,lane);
    validate(d);
    auto chordSize=d.indices.size();
    preview.upcoming[0].keys.reset(61);
    d.landing(preview,lane);
    validate(d);
    assert(2*d.indices.size()<chordSize);
    preview.intensity=0;
    d.landing(preview,lane);
    assert(d.indices.empty());
    Cues cues;
    cues.targets.set(64).set(67).set(72);
    assert(triad(cues.targets)=="C");
    cues.targets.reset(67).set(57);
    assert(triad(cues.targets)=="Am");
    cues.targets.set(55);
    assert(triad(cues.targets).empty());
    auto visual=[&](){
        d.waterfall(trial,0,lane,[](const Note&,float,float,float,bool){},&hits,cues);
        validate(d);
        return d.colors;
    };
    auto targetInk=visual();
    cues.partial.set(64);
    auto pendingInk=visual();
    cues.wrong.set(64);
    auto wrongInk=visual();
    assert(targetInk!=pendingInk && pendingInk!=wrongInk && wrongInk==visual());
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
