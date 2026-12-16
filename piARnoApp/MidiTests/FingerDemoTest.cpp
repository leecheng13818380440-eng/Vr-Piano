#include "../XrSamples/XrPassthrough/Src/FingerDemo.h"
#include "../XrSamples/XrPassthrough/Src/HandSurface.h"
#include <algorithm>
#include <cassert>
#include <iostream>

namespace {
void checkFingerColors() {
    using V = FingerDemo::V;
    FingerDemo demo;
    demo.side = 1;
    V pose[26]{};
    demo.pose(pose, .0236f);
    HandSurface surface;

    for (int finger = 1; finger <= 5; ++finger) {
        bool visible[26]{};
        std::fill_n(visible + 2 + 5 * (finger - 1), 4, true);
        surface.clear();
        surface.add(pose, visible, false, 0, true);
        assert(surface.colors.size() >= 4);
        const V shaded{float(surface.colors[0]), float(surface.colors[1]), float(surface.colors[2])};
        const auto opacity = surface.colors[3];
        const auto tint = FingerDemo::fingerTint(finger);
        // The mesh shades each vertex, but should retain the hue of its finger.
        assert((shaded - V{14, 14, 14}).Normalized().Distance(tint.Normalized()) < .08f);
        for (int previous = 1; previous < finger; ++previous)
            assert(tint.Distance(FingerDemo::fingerTint(previous)) > 50.f);

        surface.clear();
        surface.add(pose, visible, false, finger, true);
        assert(surface.colors.size() >= 4);
        assert(surface.colors[0] == shaded.x && surface.colors[1] == shaded.y && surface.colors[2] == shaded.z);
        assert(surface.colors[3] > opacity);
    }
}
}

int main() {
    checkFingerColors();
    FingerDemo demo;
    auto tick = [&](bool down, int frames, bool active=true) {
        for (int i=0; i<frames; ++i) demo.update(active,down,.01,false);
    };
    auto tap = [&]() { tick(true,8); tick(false,1); };
    tick(true,100); // stale held button on resume
    assert(!demo.skeleton && !demo.side);
    tick(false,1);
    tick(true,80);
    tick(false,1);
    assert(demo.skeleton && !demo.side);
    tick(true,80);
    tick(false,1);
    assert(!demo.skeleton && !demo.side);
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
    std::cout<<"PASS: controls, both poses, fingertip contacts, five finger colors, highlight and exit\n";
}
