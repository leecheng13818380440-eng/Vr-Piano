#include "../XrSamples/XrPassthrough/Src/PracticeDock.h"
#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include "../XrSamples/XrPassthrough/Src/Repertoire.h"
#include "../XrSamples/XrPassthrough/Src/PerformanceScore.h"
#include <cassert>
#include <iostream>
#include <cstdio>
int main(int argc,char** argv) {
    assert(argc==3);
    using D=practice::Dock;
    D dock;
    auto tap=[&](float x,bool follow){
        auto touch=[&](float z){return dock.tick(OVR::Vector3f{x,D::buttonsY*.001f,z},{},false,true,follow);};
        assert(touch(.04f)==D::None && touch(0)==D::None);
        return touch(.025f);
    };
    assert(tap(-.201f,false)==D::None && tap(-.201f,true)==D::Mode);
    assert(tap(-.134f,true)==D::None);
    PianoLeap clip;
    clip.frames.resize(100);
    clip.frames[12].keys.set(60);
    clip.frames[32].keys.set(64).set(67);
    clip.frames[52].keys.set(62);
    clip.frames[72].keys.set(65);
    MoonPractice p;
    p.start(clip);clip.rate=2;
    auto mark=[&](int g){dock.record(g);};
    auto tick=[&](double dt,std::vector<practice::Change> keys={}){
        p.playThrough(clip,dt,true,false,keys,mark,3);
    };
    // Both follow engines must consume the exact slider value on the next frame.
    for(bool flow:{false,true}){
        p.start(clip);
        double expected=0;
        for(int percent:{37,72,100}){
            dock.x=D::pos(percent-20,81);
            clip.fineSpeed=.01f*dock.percent();
            if(flow)tick(.03);
            else p.update(clip,.03,true,false,{});
            expected+=.03*PianoLeap::fps*percent/100.;
            assert(std::abs(clip.cursor-expected)<1e-5 && p.completed()==0);
        }
    }
    clip.fineSpeed=0;
    p.start(clip);clip.rate=2;
    clip.cursor=12;
    p.update(clip,.04,true,false,{{61,true},{61,false}});
    assert(p.completed()==0 && clip.cursor==12);
    p.start(clip);clip.rate=2;
    tick(.1);tick(.1,{{61,true},{61,false}});
    double frozen=clip.cursor;
    clip.paused=true;tick(.1);clip.paused=false;
    p.playThrough(clip,.1,false,false,{},mark,3);
    assert(clip.cursor==frozen);
    tick(.1);tick(.1);
    assert(p.completed()==1 && p.review.wrong==1 && p.omissions==1);
    tick(.1,{{64,true},{67,true}});
    tick(.1,{{64,false},{67,false}});
    for(int i=0;i<5;++i)tick(.1);
    tick(.1,{{65,true},{65,false}});
    tick(.1);tick(.1);
    assert(p.done() && p.review.clean==2 && p.omissions==2 && p.review.groups==4);
    assert((dock.errors==std::vector<int>{0,2}));
    assert(tap(-.134f,true)==D::Errors && dock.drill(4)==0 && dock.b==2);
    for(int i=0;i<2;i++){
        p.seekPractice(clip,dock.a);
        while(int(p.completed())<=dock.b)p.playThrough(clip,.1,true,false,{},mark,dock.b);
        assert(p.completed()==3 && dock.errors.size()==2);
    }
    assert(dock.drill(4)==0 && dock.b==3);
    D source;source.bind(argv[2],12);
    source.record(10);source.record(1);source.record(10);
    D loaded;loaded.bind(argv[2],12);
    assert((loaded.marks()==std::vector<int>{1,10}));
    assert(loaded.drill(12)==0 && loaded.drill(12)==8 && loaded.b==11);
    std::remove(argv[2]);
    ghost::Lesson lesson;
    lesson.practiceMode(true,true);
    lesson.start(ghost::Exercise::ThreeFingers);
    lesson.skipWatch();
    D basic;
    for(int j=0;j<200 && lesson.phase()==ghost::Phase::Follow;++j){
        lesson.playThrough({.05*j,.05,true,true,false,{},{},{}},[&](int g){basic.record(g);});
    }
    assert(lesson.phase()==ghost::Phase::Complete && basic.errors.size()==lesson.noteCount() && lesson.skipped>0);
    std::ifstream input(argv[1],std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(input)),{});
    assert(repertoire::wedding(clip,bytes.data(),bytes.size()));
    scoreview::Timeline song;
    song.capture(clip);song.meter(clip.sixteenths);song.twoFlats=true;
    assert(song.bars.size()==51 && song.bars[2].top==3 && song.bars[3].bottom==8);
    scoreview::Drawing drawing;
    for(auto& b:song.bars){
        drawing.staff(song,b.start+.01);
        assert(drawing.vertices.size()/3<65000);
        for(auto k:drawing.indices)assert(k<drawing.vertices.size()/3);
    }
    p.start(clip);clip.rate=2;
    D all;
    for(int j=0;j<16000 && !p.done();++j)
        p.playThrough(clip,1./72,true,false,{},[&](int g){all.record(g);},int(p.count())-1);
    assert(p.done() && all.errors.size()==791 && p.omissions==1354 && !p.review.clean);
    std::cout<<"PASS timed flow, strict stop, MIDI loss, pause, chords, omissions, loop, saved errors, 51 measures, 791 groups\n";
}
