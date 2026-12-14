#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc,char** argv) {
    using namespace ghost;
    assert(argc==2);
    auto read=[&](const char* name) {
        std::ifstream f(std::string(argv[1])+"/"+name,std::ios::binary);
        return std::string(std::istreambuf_iterator<char>(f),{});
    };
    Lesson lesson;
    assert(lesson.loadScore(read("footsteps.lesson")));
    assert(lesson.loadTigers(read("tigers.mid")));
    assert(lesson.loadSong(read("star.mid"),Exercise::Star));
    double time=10;
    auto tick=[&](double dt,int note=0,bool ready=true) {
        time+=dt;
        std::vector<practice::Change> changes;
        if(note) changes.push_back({note,true,time});
        return lesson.update({time,dt,ready,true,false,{0,0,.0118f,.068f},{},changes});
    };
    lesson.practiceMode(false,true);
    int count=0;
    for(int mode=0;mode<=int(Exercise::Star);++mode) {
        lesson.start(Exercise(mode));
        if(mode==0) tick(20);
        else lesson.skipWatch();
        assert(lesson.phase()==Phase::Follow && lesson.scoreLead()>0);
        double travel=lesson.scoreLead();
        for(size_t i=0;i<lesson.noteCount();++i) {
            ++count;
            int key=lesson.scoreNote(i).midi;
            assert(lesson.step()==i && lesson.approaching() && lesson.press()==0);
            assert(std::abs(lesson.scoreElapsed()+travel)<1e-6);
            tick(1,key,false);
            assert(std::abs(lesson.scoreElapsed()+travel)<1e-6);
            assert(!tick(travel*.5,key));
            assert(std::abs(lesson.scoreElapsed()+travel*.5)<1e-6);
            tick(travel);
            tick(.5);
            assert(lesson.scoreElapsed()==0 && lesson.step()==i && !lesson.checkingFinger());
            auto miss=tick(.01,key+1);
            assert(miss && miss->verdict==Verdict::WrongKey && lesson.step()==i);
            tick(.5);
            assert(lesson.scoreElapsed()==0);
            travel=lesson.scoreDuration(i);
            tick(.01,key);
            for(int j=0;j<30 && lesson.step()==i;++j) tick(.01);
            assert(lesson.step()==i+1);
        }
        assert(lesson.phase()==Phase::Complete && !lesson.approaching());
        assert(lesson.troubleSpot()==0 && lesson.reviewPhrase());
        assert(lesson.drilling() && lesson.firstShown()==0 && lesson.endShown()==4);
        for(int j=0;j<4;++j) {
            tick(3);
            tick(.01,lesson.target()->midi);
            while(lesson.checkingFinger()) tick(.01);
        }
        assert(lesson.phase()==Phase::Complete && !lesson.troubleSpot());
        assert(lesson.reviewPhrase() && lesson.step()==0);
        lesson.seekPractice(2,Phase::Follow);
        assert(!lesson.drilling() && lesson.endShown()==lesson.noteCount());
    }
    for(size_t spot:{1u,12u,41u}) {
        lesson.start(Exercise::Star);
        lesson.skipWatch();
        for(size_t i=0;i<42;++i) {
            tick(3);
            const int key=lesson.target()->midi;
            if(i==0 || i==spot) tick(.01,key+1);
            if(i==spot) tick(.01,key+1);
            tick(.01,key);
            while(lesson.checkingFinger()) tick(.01);
        }
        assert(lesson.troubleSpot()==spot && lesson.reviewPhrase());
        assert(lesson.firstShown()==std::min<size_t>(spot-1,38));
        assert(lesson.endShown()==lesson.firstShown()+4);
    }
    lesson.practiceMode(true,true);
    lesson.start(Exercise::ThreeFingers);
    lesson.skipWatch();
    lesson.seekPractice(1,Phase::Follow);
    assert(!lesson.approaching());
    tick(.01,lesson.target()->midi);
    for(int j=0;j<30;++j) tick(.01);
    assert(lesson.step()==1 && lesson.result().verdict==Verdict::FingerUnclear);
    lesson.seekPractice(0,Phase::Follow,true);
    assert(lesson.approaching());
    lesson.beginFit();
    assert(lesson.fitting() && !lesson.approaching());
    std::cout<<"10 courses, "<<count<<" onsets passed"<<std::endl;
}
