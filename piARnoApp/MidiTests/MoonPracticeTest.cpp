#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/PerformanceScore.h"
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
    MoonParts rec;
    assert(rec.recent()==-1);
    rec.saved={50,1,0};rec.stamp={12,13,14};
    assert(rec.recent()==1);
    rec.saved[1]=0;
    assert(rec.recent()==0);
    MoonPractice p;
    using Light=MoonPractice::Light;
    p.start(clip);
    assert(p.enabled && p.stop()==56 && clip.speed()==.5f);
    scoreview::Cues cues;
    cues.follow(p,0,PianoLeap::fps,clip.speed(),p.count());
    assert(cues.count && cues.upcoming[0].keys==p.target() && cues.targets.none());
    assert(cues.strength()>.99f); // Opening dyad is already visible at half speed.
    cues.follow(p,30,PianoLeap::fps,clip.speed(),p.count());
    assert(cues.strength()>0 && cues.upcoming[0].keys.count()==2);
    auto tick=[&](std::vector<practice::Change> input={},bool reset=false) {
        p.update(clip,.05,true,reset,input);
    };
    tick({{65,true},{65,false}});
    assert(p.light(65)==Light::Early);
    for(int i=0;i<60;++i) tick();
    assert(clip.cursor==56 && p.missing().count()==2);
    cues.follow(p,clip.cursor,PianoLeap::fps,clip.speed(),1);
    assert(!cues.count && cues.targets==p.missing() && !cues.secondStrength());
    cues.follow(p,clip.cursor,PianoLeap::fps,clip.speed(),p.count());
    assert(cues.count && cues.upcoming[0].keys==p.groupKeys(1) && !p.completed());
    tick({{66,true},{66,false}});
    assert(!p.completed() && p.wrong==66 && p.light(66)==Light::Wrong);
    tick({{50,true},{51,true},{51,false}});
    assert(p.light(50)==Light::Wrong && p.light(51)==Light::Wrong);
    for(int i=0;i<20;++i) tick();
    assert(p.light(50)==Light::Wrong && p.light(51)==Light::None);
    tick({{50,false}});
    assert(p.light(50)==Light::Wrong);
    for(int i=0;i<7;++i) tick();
    assert(p.light(50)==Light::None && p.missing().count()==2);
    tick({{65,true},{65,false}});
    assert(!p.completed() && p.missing().count()==2);
    tick({{68,true},{68,false}});
    assert(!p.completed());
    assert(p.review.chords==2); // Two separate incomplete strikes.
    tick({{65,true}});
    assert(p.missing().count()==1 && p.light(65)==Light::Partial);
    tick();tick();tick();
    assert(p.review.chords==3); // Timed out while holding the first note.
    assert(p.retryChord() && p.missing().count()==2 && p.light(65)==Light::None);
    tick({{68,true},{65,false},{68,false}});
    assert(!p.completed() && !p.retryChord());
    tick({{65,true,10},{68,true,10.121},{65,false},{68,false}});
    assert(!p.completed() && !p.retryChord());
    tick({{65,true}});
    assert(p.review.chords==4); // Both keys landed, but 121 ms apart.
    clip.paused=true;
    tick({{68,true},{68,false}});
    assert(!p.completed());
    clip.paused=false;
    tick({{68,true}},true);
    assert(p.missing().count()==2);
    assert(p.review.chords==4); // No penalty for pause or reconnect.
    tick({{68,false},{65,true},{65,false},{68,true},{68,false}});
    assert(!p.completed());
    tick({{68,true,20},{65,true,20.120},{68,false},{65,false}});
    assert(p.completed()==1 && p.stop()==91);
    assert(p.review.groups==1 && p.review.clean==0 && p.review.wrong==3);
    assert(p.review.chords==6); // After reset, two more isolated taps before success.
    assert(p.light(65)==Light::Correct && p.light(68)==Light::Correct);
    p.start(clip,143);
    assert(p.completed()==143 && p.waiting(clip.cursor));
    tick({{50,true},{50,false}});
    assert(p.light(50)==Light::Wrong && p.completed()==143 && p.missing().count()==2);
    p.start(clip,191);
    assert(p.completed()==191 && p.waiting(clip.cursor) && p.light(50)==Light::None);
    p.start(clip,875);
    assert(p.completed()==0 && clip.cursor==0);
    p.restart(clip);
    int strikes=0;
    for(int i=0;i<40000 && !p.done();++i) {
        if(!p.waiting(clip.cursor)) {tick();continue;}
        const auto target=p.missing();
        assert(target.any() && !target[27]);
        const auto& f=clip.frames[clip.index()];
        assert((f.keys & target)==target);
        auto prior=p.completed();
        std::vector<practice::Change> chord;
        for(int k=28;k<=100;++k) if(target[k]) {
            chord.push_back({k,true});
            ++strikes;
        }
        for(int k=28;k<=100;++k) if(target[k]) chord.push_back({k,false});
        tick(chord);
        assert(p.completed()==prior+1);
    }
    assert(p.done() && p.completed()==874 && strikes==1473);
    assert(p.review.groups==874 && p.review.clean==874 && p.review.wrong==0);
    tick();
    assert(clip.cursor==14863);
    p.restart(clip);
    assert(!p.completed() && p.stop()==56 && !clip.cursor);
    MoonParts parts;
    assert(parts.rows()==3);
    parts.saved={257,100,0};
    assert(parts.rows()==3 && parts.partAt(0)==MoonParts::Both && parts.partAt(1)==MoonParts::Left);
    assert(parts.partAt(2)==MoonParts::Right);
    PianoLeap left,right;
    MoonParts::select(left,clip,MoonParts::Left);
    MoonParts::select(right,clip,MoonParts::Right);
    for(size_t i=0;i<clip.frames.size();++i) {
        const auto& a=left.frames[i];
        const auto& b=right.frames[i];
        auto keys=clip.frames[i].keys;
        keys.reset(27);
        assert((a.keys|b.keys)==keys && (a.keys&b.keys).none());
        assert(!a.mask[1] && !b.mask[0]);
        for(int k=28;k<=100;++k) {
            if(a.keys[k]) assert(a.finger[k]<=5);
            if(b.keys[k]) assert(!b.finger[k] || b.finger[k]>5);
        }
    }
    int total=0;
    for(auto* single:{&left,&right}) {
        scoreview::Timeline score;
        score.capture(*single);
        MoonPractice solo;
        solo.start(*single);
        bool isLeft=single==&left;
        assert(solo.stop()==(isLeft?56:91));
        assert(solo.target()[isLeft?65:77] && solo.target()[isLeft?68:80]);
        single->cursor=solo.stop();
        solo.update(*single,.01,true,false,{{isLeft?77:65,true},{isLeft?77:65,false}});
        assert(!solo.completed() && solo.wrong>=0 && solo.missing().count()==2);
        int notes=0;
        for(int i=0;i<40000 && !solo.done();++i) {
            std::vector<practice::Change> events;
            if(solo.waiting(single->cursor)) {
                auto missing=solo.missing();
                assert(missing.any() && (missing&single->frames[single->index()].keys)==missing);
                for(int k=28;k<=100;++k) if(missing[k]) {
                    events.push_back({k,true});
                    ++notes;
                }
                for(int k=28;k<=100;++k) if(missing[k]) events.push_back({k,false});
            }
            solo.update(*single,.05,true,false,events);
        }
        assert(solo.done() && score.notes.size()==size_t(notes));
        std::cout<<(isLeft?"Left":"Right")<<" groups="<<solo.count()<<" notes="<<notes<<std::endl;
        total+=notes;
        solo.start(*single,100);
        assert(solo.completed()==100 && solo.waiting(single->cursor));
        solo.restart(*single);
        assert(solo.completed()==0);
    }
    assert(total==1473);
    std::cout<<"Moon practice OK: 874 groups, 1473 onsets, restart, pause, reset, per-key feedback, resume and simultaneous chords"<<std::endl;
}
