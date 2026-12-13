#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include "../XrSamples/XrPassthrough/Src/FingerDemo.h"
#include <fstream>
#include <iostream>
#include <cassert>

int main(int argc,char** argv) {
    assert(argc==2 || argc==3);
    std::ifstream in(argv[1],std::ios::binary);
    std::string song((std::istreambuf_iterator<char>(in)),{});
    using namespace ghost;
    Lesson l;
    assert(l.loadTigers(song));

    std::vector<int> keys={60,62,64,60,60,62,64,60,64,65,67,64,65,67,
        67,69,67,65,64,60,67,69,67,65,64,60,60,55,60,60,55,60};
    std::vector<int> fingers={1,2,3,1,1,2,3,1,3,4,5,3,4,5,
        4,5,4,3,2,1,4,5,4,3,2,1,4,1,4,4,1,4};
    Exercise mode=Exercise::Tigers;
    if (argc==3) {
        std::ifstream file(argv[2],std::ios::binary);
        std::string star((std::istreambuf_iterator<char>(file)),{});
        assert(l.loadSong(star,Exercise::Star));
        assert(l.hasStar() && l.noteCount(Exercise::Tigers)==32);
        mode=Exercise::Star;
        keys.clear();
        fingers.clear();
        for (int phrase : {0,1,2,2,0,1}) {
            const char* pitches[]={"1155665","4433221","5544332"};
            const char* digits[]={"1144554","4433221","5544332"};
            const int scale[]={0,60,62,64,65,67,69};
            for(int i=0;i<7;++i) {
                keys.push_back(scale[pitches[phrase][i]-'0']);
                fingers.push_back(digits[phrase][i]-'0');
            }
        }
    }
    l.start(mode);
    assert(l.noteCount()==keys.size());
    double clock=0;
    auto frame=[&](double dt, int key=0) {
        clock+=dt;
        std::vector<practice::Change> changes;
        if(key) changes.push_back({std::abs(key),key>0,clock});
        return l.update({clock,dt,true,true,false,{0,0,.011f,.068f},{},changes});
    };
    for(size_t i=0;i<keys.size();++i) {
        assert(l.target() && l.step()==i && l.target()->midi==keys[i]);
        assert(l.target()->finger==fingers[i]);
        auto duration=l.duration();
        if(mode==Exercise::Star) assert(duration==(i%7==6 ? 1.6 : .8));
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
    assert(l.phase()==Phase::Follow && std::abs(clock-(mode==Exercise::Star ? 38.4 : 25.6))<.001);
    assert(frame(.01,61)->verdict==Verdict::WrongKey && l.step()==0);
    frame(.02,-61);
    l.practiceMode(false);
    for(int key:keys) {
        frame(.02,key);
        auto r=frame(.13);
        assert(r && r->verdict==Verdict::FingerUnclear);
        frame(.02,-key);
    }
    assert(l.phase()==Phase::Complete && l.summary().unclear==int(keys.size()));
    l.start(mode);
    l.beginFit();
    assert(l.noteCount()==5 && l.placement().shift==0);
    l.start(mode);
    frame(2.5);
    l.skipWatch();
    assert(l.phase()==Phase::Follow && l.step()==0);
    std::cout<<"PASS: "<<keys.size()<<" keys, fingers, contacts, timing, retry, follow and skip\n";
}
