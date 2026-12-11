#include "../XrSamples/XrPassthrough/Src/FingerDemo.h"
#include "../XrSamples/XrPassthrough/Src/HandSurface.h"
#include <cassert>
#include <iostream>

int main() {
    FingerDemo demo;
    auto tick = [&](bool down, int frames, bool active=true) {
        for (int i=0; i<frames; ++i) demo.update(active,down,.01,false);
    };
    auto tap = [&]() { tick(true,8); tick(false,1); };
    tick(true,100); // stale held button on resume
    assert(demo.skeleton && !demo.side);
    tick(false,1);
    tick(true,80);
    tick(false,1);
    assert(!demo.skeleton && !demo.side);
    tick(true,80);
    tick(false,1);
    assert(demo.skeleton && !demo.side);
    tick(true,5);
    tick(false,1,false);
    tick(false,1);
    assert(!demo.side);
    HandSurface surface;
    bool valid[26];
    for (auto& ok:valid) ok=true;
    constexpr float spacing=.0236f;
    for (int side=1; side<=2; ++side) {
        tap();
        assert(demo.side==side);
        FingerDemo::V rest[26],p[26];
        demo.press=0;
        demo.pose(rest,spacing);
        tick(false,49);
        for(int f=1; f<=5; ++f) {
            assert(demo.finger==f && demo.press>.99f);
            demo.pose(p,spacing);
            int tip=f*5;
            assert(std::abs(p[tip].x-(side==1 ? 1 : -1)*(f-1)*spacing)<1e-5f);
            assert(p[tip].y<.006f && p[tip].z<.068f && p[tip].z>.022f);
            for(int k=5;k<=25;k+=5) if(k!=tip) assert(p[k].y>.013f);
            for(int j=tip-3;j<tip;++j)
                assert(std::abs(p[j].Distance(p[j+1])-rest[j].Distance(rest[j+1]))<1e-5f);
            surface.clear();
            surface.add(p,valid,side==2,f,true);
            assert(!surface.indices.empty() && surface.vertices.size()/3*4==surface.colors.size());
            for (auto i:surface.indices) assert(i<surface.vertices.size()/3);
            for (float v:surface.vertices) assert(std::isfinite(v));
            tick(false,100);
        }
        assert(demo.finger==0 && demo.press==0);
        tick(false,100);
        assert(demo.finger==1);
    }
    tap();
    assert(!demo.side);
    tap();
    demo.update(true,false,.01,true);
    assert(!demo.side && !demo.finger);
    std::cout<<"PASS: controls, both poses, fingertip contacts, mesh, loop and exit\n";
}
