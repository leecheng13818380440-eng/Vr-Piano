#include "../XrSamples/XrPassthrough/Src/PracticeGesture.h"
#include "../XrSamples/XrPassthrough/Src/PracticeReview.h"
#include <cassert>
#include <sstream>
#include <iostream>
using namespace practice;
int main() {
    Gestures g;
    float d[2][2]={{.06f,.06f},{.06f,.06f}};
    auto run=[&](int frames,bool menu=true,bool active=true){
        Gesture result{};
        for(int i=0;i<frames;++i) {
            auto x=g.tick(active,false,menu,.01,d);
            if(x!=Gesture::None) {assert(result==Gesture::None);result=x;}
        }
        return result;
    };
    d[1][0]=.01f;
    assert(run(60)==Gesture::None);
    for(int h:{1,0}) for(int j:{0,1}) {
        d[1][0]=.06f;
        run(100);
        d[h][j]=.015f;
        assert(run(22)==Gesture::None);
        auto want=j?(h?Gesture::Next:Gesture::Previous):(h?Gesture::Accept:Gesture::Back);
        assert(run(90)==want);
        assert(run(55)==Gesture::None);
        d[h][j]=.06f;
    }
    run(90);d[0][0]=.02f;
    assert(run(50,false)==Gesture::None);
    d[0][0]=.06f;run(80);
    g.tick(true,true,true,.01,d);
    d[1][0]=.01f;
    assert(run(120)==Gesture::None);
    d[1][0]=.06f;run(90);d[1][0]=.01f;run(20);
    d[1][0]=-1;run(1);d[1][0]=.01f;
    assert(run(80)==Gesture::None);
    d[1][0]=.06f;run(100);
    d[0][0]=d[1][0]=.01f;
    assert(run(80)==Gesture::None);
    Review s,t;
    s.finish();s.mistake(61);s.mistake(62);s.mistake(61);s.finish();s.broken();s.finish();
    assert(s.score()=="33 分" && s.wrong==3 && s.frequent(1)=="C#4 x2");
    std::stringstream file;s.write(file);
    assert(t.load(file,170) && t.score()==s.score() && t.frequent()==s.frequent());
    std::stringstream bad("R1 1 2 -1");
    assert(!t.load(bad,170) && t.groups==3);
    std::cout<<"PASS gestures, simultaneous input, tracking loss, MIDI guard, grades and resume"<<std::endl;
}
