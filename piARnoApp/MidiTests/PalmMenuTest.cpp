#include "../XrSamples/XrPassthrough/Src/PalmMenu.h"
#include <cassert>
#include <iostream>
using Q=practice::PalmMenu;
using V=Q::V;
int main() {
    V eye{0,0,0},w{0,-.2f,-.38f},i{.038f,-.12f,-.38f},l{-.035f,-.13f,-.38f};
    V a{.03f,-.03f,-.38f},b{0,-.018f,-.38f},c{-.02f,-.03f,-.38f};
    assert(Q::facing(eye,w,i,l,b,a,c));
    assert(!Q::facing(eye,w,l,i,b,a,c));
    assert(!Q::facing(eye,w,i,l,w,a,c));
    assert(!Q::facing(V{0,.42f,0},w,i,l,b,a,c));
    Q q;
    auto tick=[&](bool up,int n) {for(int j=0;j<n;j++) q.update(true,up,false,.01);};
    auto tap=[&](int k) {
        V p{Q::x(k)*.001f,Q::y(k)*.001f,.04f};
        assert(q.touch(p)==Q::None);
        p.z=0; assert(q.touch(p)==Q::None);
        p.z=.023f;return q.touch(p);
    };
    tick(true,28);assert(!q.open);
    tick(true,14);assert(q.open);
    assert(tap(1)==Q::Display && q.settings);
    for(int k=0;k<6;++k) assert(tap(k)==Q::Layer+k);
    assert(!q.settings);
    assert(tap(3)==Q::None && q.pending==Q::Restart);
    tick(true,310);assert(!q.pending);
    assert(tap(4)==Q::None);
    tick(false,2);tick(true,2);
    assert(tap(4)==Q::None && tap(4)==Q::Align && !q.open);
    tick(true,80);assert(!q.open);
    tick(false,20);tick(true,42);assert(q.open);
    q.touch(V{0,.017f,.04f});q.touch(V{0,.017f,0});
    tick(false,4);assert(q.open && !q.pressed);
    tick(true,2);assert(q.touch(V{0,.017f,.03f})==Q::None);
    q.update(true,true,true,.01);assert(!q.open);
    tick(true,50);assert(!q.open);
    tick(true,50);assert(q.open);
    assert(tap(0)==Q::Play);
    tick(false,20);tick(true,42);assert(tap(2)==Q::Home);
    tick(false,20);tick(true,42);assert(tap(3)==Q::None && tap(3)==Q::Restart);
    tick(false,20);tick(true,42);tick(false,18);assert(!q.open);
    tick(true,42);q.update(false,true,false,.01);assert(!q.open);
    std::cout<<"PASS palm orientation, activation, touch, display, latch, MIDI and loss"<<std::endl;
}
