#include "../XrSamples/XrPassthrough/Src/StudyPath.h"
#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/PianoMenu.h"
#include <cassert>
#include <iostream>
using namespace ghost;
int main(int argc,char**argv) {
    assert(argc==3);
    std::ifstream data(argv[1],std::ios::binary);
    std::vector<char> bytes(4+400*951);
    data.read(bytes.data(),bytes.size());
    PianoLeap capture;
    assert(capture.loadStudy(bytes.data(),bytes.size()));
    Lesson l;
    l.practiceMode(false,true);
    auto list=study::courses(true,true,true);
    const auto now=std::time(nullptr);
    std::deque<Record> records;
    assert(study::today(records,now)==0);
    for(int i:{0,1,2,3}) {
        Record row{};
        row.timestamp=now-(i==3?172800:0);
        records.push_front(row);
    }
    assert(study::today(records,now)==3);
    for(int i=0;i<20;++i) {
        PianoMenu menu;
        assert(menu.update(0,true,false,20,0,-1,0,i)==PianoMenu::Action::Practice);
        assert(menu.song==i);
    }
    double clock=0;
    auto tick=[&](double dt,std::vector<practice::Change> keys={},bool online=true,bool ready=true) {
        clock+=dt;
        for(auto& k:keys) k.receivedAt=clock;
        return l.update({clock,dt,ready,online,false,{0,0,.0118f,.068f},{},keys});
    };
    for(int id=int(Exercise::Pulse);id<totalCourses;++id) {
        auto e=Exercise(id);
        assert(study::courseAt(list,study::rowOf(list,e))==e);
        l.start(e);
        assert(l.phase()==Phase::Watch);
        assert(*study::goal(e) && *study::stage(e));
        if(e==Exercise::Thumb) for(size_t i=0;i<7;++i) {
            auto n=l.scoreNote(i);
            auto f=int(thumbFrame(i,0));
            assert(capture.frames[f].finger[n.midi]==n.finger+5);
            assert(!capture.frames[f-1].keys[n.midi]);
        }
        if(l.pulse()) continue;
        l.skipWatch();
        assert(l.reading()==(id==11 || id==12));
        for(size_t i=0;i<l.noteCount();++i) {
            tick(2);
            assert(i==l.step());
            tick(.01,{{l.target()->midi,true}});
            for(int j=0;j<25 && i==l.step();++j) tick(.01);
            assert(l.step()==i+1);
        }
        assert(l.phase()==Phase::Complete);
    }
    study::Notebook book;
    book.open(argv[2]);
    book.record(Exercise::Scale,13);
    assert(book.saved);
    study::Notebook reload;
    reload.open(argv[2]);
    assert(reload.pending(list,l)==study::rowOf(list,Exercise::Scale));
    l.start(Exercise::Scale);
    assert(l.restorePhrase(reload.get(Exercise::Scale)));
    assert(l.firstShown()==11 && l.endShown()==15);
    reload.record(Exercise::Scale,-1);
    assert(reload.pending(list,l)==-1);
    l.start(Exercise::Pulse);
    l.skipWatch();
    tick(2);
    tick(.01,{},false);
    assert(l.rhythm.t==-3);
    tick(.25);
    tick(.01,{},true,false);
    assert(l.rhythm.t==-3);
    int clicks=0;
    for(int i=1;i<=900;++i) {
        std::vector<practice::Change> keys;
        int j=300;
        for(auto n:material(Exercise::Pulse)) {
            if(i==j) keys.push_back({n.midi,true});
            j+=n.beats*75;
            if(i==j-6) keys.push_back({n.midi,false});
        }
        tick(.01,keys);
        clicks+=l.rhythm.click;
    }
    if(l.timed()) tick(.01);
    assert(l.phase()==Phase::Complete && l.rhythm.onTime==6 && l.rhythm.held==2);
    assert(l.summary().firstCorrect==6 && clicks==12);
    l.start(Exercise::Pulse);
    l.skipWatch();
    tick(2.8,{{60,true}});
    tick(1.15,{{62,true}});
    tick(.55,{{64,true}});
    tick(.1,{{64,false},{66,true}});
    tick(6);
    assert(l.rhythm.early==1 && l.rhythm.late==1 && l.rhythm.miss==3);
    assert(l.rhythm.extra==1 && !l.rhythm.held);
    std::cout<<"PASS 6 courses, S105 onset map, notebook restart, 12 clicks, timing, holds, interruptions\n";
}
