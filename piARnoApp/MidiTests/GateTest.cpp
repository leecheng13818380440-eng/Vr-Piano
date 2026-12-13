#include "../XrSamples/XrPassthrough/Src/WaitGate.h"
#include <cassert>
#include <iostream>
using namespace practice;
int main() {
    Gate g;
    g.add(1,60); g.add(1.02,72); g.add(2,60);
    assert(g.expected().count()==2);
    assert(g.step(0,1.2,true,{})==1);
    assert(g.step(1,.01,true,{{59,true},{60,true},{72,true}})==1);
    assert(g.step(1,.01,true,{{59,false}})>1);
    assert(g.expected().count()==1);
    assert(g.review.wrong==1 && g.review.clean==0 && g.review.groups==1);
    assert(g.step(1.9,.2,true,{{72,false}})==2);
    assert(g.step(2,.1,true,{{60,false},{60,true},{60,false}})>2);
    assert(g.expected().none());
    g.seek(2);
    assert(g.step(1.8,.01,true,{{60,true}})<2);
    assert(g.step(1.99,.05,true,{})==2);
    g.resetInput();
    assert(g.pressed().none());
    assert(g.step(2,.02,true,{})==2);
    assert(g.step(2,.02,true,{{60,true}})>2);
    g.clear(); g.add(1,60);
    g.step(.94,.01,true,{{60,true},{60,false}});
    assert(g.step(.95,.08,true,{})>1);
    g.seek(1);
    assert(g.step(1,0,false,{{60,true}})==1);
    assert(g.step(1,.1,true,{})==1);
    assert(g.step(1,.1,false,{})>1);
    g.clear(); g.add(1,60); g.add(1,72);
    assert(g.step(1,.01,true,{{60,true},{60,false},{72,true}})==1);
    assert(g.step(1,.01,true,{{60,true}})>1);
    g.clear(); g.add(1,60);
    assert(g.step(1,.01,true,{{60,true},{61,true}})==1);
    assert(g.step(1,.01,true,{{61,false}})>1);
    g.clear();g.add(1,60);g.add(1,64);
    assert(g.step(1,.01,true,{{60,true,1},{64,true,1.121}})==1);
    assert(g.step(1,.01,true,{{60,false},{64,false},{64,true,2},{60,true,2.12}})>1);
    std::cout << "Gate tests passed\n";
}
