#include "../XrSamples/XrPassthrough/Src/PracticeDock.h"
#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include <cassert>
#include <iostream>
using D=practice::Dock;
using V=OVR::Vector3f;
int main(){
    D d;
    for(bool demo:{false,true}){
        auto tempo=[&](float x,float z){return d.tick(V{x,D::speedY*.001f,z},{},demo,true);};
        assert(tempo(0,0)==D::None);
        assert(tempo(0,.04f)==D::None && tempo(0,0)==D::Speed);
        for(int percent=20;percent<=100;percent++){
            float x=D::pos(percent-20,81)*.001f;
            assert(tempo(x,0)==D::Speed && d.percent()==percent);
        }
        assert(tempo(.18f,0)==D::Speed && d.percent()==100);
        assert(tempo(-.18f,.04f)==D::Speed && d.percent()==20 && !d.held);
    }
    for(int total:{1,2,650,791,2799})for(int i=0;i<total;i++){
        d.x=D::pos(i,total);
        assert(d.selection(total)==i);
    }
    // Verify the preview readouts and a sweep outside A-B before lifting inside.
    for(bool audition:{false,true}) {
        D rail;
        rail.mark(D::Start,190);
        rail.mark(D::End,220);
        auto drag=[&](int index,float z,float dy=0.f) {
            return rail.tick({},V{D::pos(index,650)*.001f,(D::progressY+dy)*.001f,z},audition,true,true);
        };
        assert(drag(198,.04f)==D::None && drag(198,0)==D::Track);
        assert(rail.selection(650)==198 && rail.held==D::Track);
        assert(drag(649,0,27)==D::Track && rail.selection(650)==649 && rail.held==D::Track);
        assert(drag(0,0)==D::Track && rail.selection(650)==0 && rail.looping());
        assert(drag(200,.025f)==D::Track && !rail.held);
        assert(rail.seekIndex(rail.selection(650),650)==200 && rail.looping());
        assert(drag(200,.04f)==D::None && drag(200,0)==D::Track);
        assert(rail.tick({},{},audition,true,true)==D::None && !rail.held && rail.looping());
        assert(drag(400,0)==D::None);
    }
    PianoLeap testTempo;
    testTempo.rate=1;
    assert(testTempo.bpm(120)==60);
    testTempo.nudge(120,5);assert(testTempo.bpm(120)==65);
    testTempo.nudge(120,-5);assert(testTempo.bpm(120)==60);
    testTempo.nudge(120,-100);assert(testTempo.bpm(120)==24);
    testTempo.nudge(120,200);assert(testTempo.bpm(120)==120);
    assert(!d.pauseTouch(V{D::pauseX,0,0},{}));
    assert(!d.pauseTouch(V{D::pauseX,0,.04f},{}));
    assert(!d.pauseTouch(V{D::pauseX,0,0},{}));
    assert(d.pauseTouch(V{D::pauseX,0,.02f},{}));
    assert(!d.pauseTouch(V{D::pauseX,0,.02f},{}));
    auto right=[&](float x,float y,float z){return d.tick({},V{x,y,z});};
    assert(right(0,.013f,.04f)==D::None);
    assert(right(0,.013f,0)==D::Track && d.selection(15)==7);
    assert(right(.225f,.013f,0)==D::Track && d.selection(15)==14);
    assert(right(-.225f,.013f,0)==D::Track && d.selection(15)==0);
    assert(d.tick({},{})==D::None);
    assert(right(0,-.034f,.04f)==D::None);
    assert(right(0,-.034f,0)==D::None);
    assert(right(.067f,-.034f,.02f)==D::None);
    for(int i=D::Previous;i<=D::Next;++i) {
        V p{D::column(i)*.001f,-.034f,.04f};
        assert(d.tick(p,{})==D::None);
        p.z=0;assert(d.tick(p,{})==D::None);
        p.z=.02f;assert(d.tick(p,{})==i);
        assert(d.tick(p,p)==D::None);
    }
    assert(d.mark(D::End,1)==-1 && !d.looping());
    assert(d.mark(D::Start,3)==-1 && d.mark(D::End,2)==-1);
    assert(d.mark(D::End,6)==3 && d.looping());
    assert(d.seekIndex(3,7)==3 && d.segment && d.looping());
    assert(d.seekIndex(-5,7)==0 && !d.looping());
    assert(d.seekIndex(99,7)==6);
    d.mark(D::Start,2);assert(d.mark(D::End,2)==2 && d.looping());
    d.mark(D::Clear,0);assert(!d.looping() && d.segment);
    PianoLeap clip;clip.frames.resize(22);
    clip.frames[1].keys.set(48);clip.frames[1].keys.set(60);
    clip.frames[7].keys.set(48);clip.frames[7].keys.set(62);
    clip.frames[13].keys.set(55);clip.frames[13].keys.set(64);
    clip.frames[19].keys.set(55);clip.frames[19].keys.set(65);
    MoonPractice mp;mp.start(clip);
    assert(mp.count()==4);
    mp.seekPractice(clip,0);
    mp.update(clip,.01,true,false,{{48,true}});
    assert(mp.missing().count()==1);
    mp.seekPractice(clip,2);
    assert(mp.completed()==2 && mp.missing().count()==2 && mp.review.groups==0);
    mp.update(clip,.01,true,false,{{55,true},{64,true}});
    assert(mp.completed()==3);
    mp.seekPractice(clip,1);
    assert(mp.completed()==1 && mp.review.groups==0);
    // Include the last chord, then return to the selected start, with no
    // partial notes or scores carried over from the previous pass.
    d={};
    d.mark(D::Start,2);
    mp.seekPractice(clip,d.seekIndex(d.mark(D::End,3),4));
    for(int round=0;round<3;++round) {
        assert(mp.completed()==2 && mp.review.groups==0);
        mp.update(clip,.01,true,false,{{55,true},{64,true}});
        assert(mp.completed()==3);
        clip.cursor=mp.stop();
        mp.update(clip,.01,true,false,{{55,false},{64,false},{55,true},{65,true}});
        assert(mp.done() && mp.completed()>size_t(d.b) && d.segment);
        mp.seekPractice(clip,d.seekIndex(d.a,4));
    }
    mp.start(clip,0,true);
    mp.seekPractice(clip,3);assert(mp.completed()==2 && clip.cursor==13);
    mp.update(clip,.01,true,false,{});
    assert(mp.review.groups==0);
    ghost::Lesson lesson;
    lesson.start(ghost::Exercise::ThreeFingers);
    lesson.seekPractice(2,ghost::Phase::Watch);
    assert(lesson.step()==2 && lesson.scoreElapsed()==0);
    lesson.seekPractice(1,ghost::Phase::Follow);
    assert(lesson.step()==1 && lesson.target() && !lesson.checkingFinger());
    lesson.seekPractice(1000,ghost::Phase::Follow);assert(lesson.step()==1);
    const auto saved=lesson;
    lesson.seekPractice(0,ghost::Phase::Watch);
    assert(!lesson.advanceDemo(lesson.duration()+.01) && lesson.step()==1);
    assert(lesson.advanceDemo(100) && lesson.step()==lesson.noteCount()-1);
    assert(lesson.phase()==ghost::Phase::Watch && lesson.scoreElapsed()<lesson.duration());
    lesson=saved;
    assert(lesson.phase()==ghost::Phase::Follow && lesson.step()==1);
    d={};
    auto scrub=[&](float x,float y,float z){return d.tick(V{x,y,z},{},true);};
    assert(scrub(0,-.034f,.04f)==D::None);
    assert(scrub(0,-.034f,0)==D::None && !d.held);
    assert(scrub(-.15f,.013f,.04f)==D::None);
    assert(scrub(-.15f,.013f,0)==D::Track && d.selection(100)==0);
    assert(scrub(.22f,.013f,0)==D::Track && d.selection(100)==99);
    assert(scrub(.22f,.013f,.04f)==D::Track && !d.held);
    std::cout<<"PASS dock touch, seek, markers, chord reset, bass pairs, basic course"<<std::endl;
}
