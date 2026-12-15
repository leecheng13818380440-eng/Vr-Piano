#include "../XrSamples/XrPassthrough/Src/FloatingBar.h"
#include <cassert>
#include <iostream>
using namespace handinput;
int main(){
    using B=FloatingBar;
    const V eye{0,0,0},look{0,0,-1};
    for(int hz:{60,72,90,120}){
        float dt=1.f/hz;
        Window w;
        w.update(eye,look,true,true,{},0,0,dt);
        V initial=w.center;
        float last=0;
        for(int i=0;i<=hz/2;++i){
            V finger{.4f*i*dt,.1f,-.5f};
            V direction=i>hz/4?V{0,-1,0}:look;
            assert(w.update(eye,direction,false,true,finger,0,0,dt,true));
            assert(w.center.x>=last && std::abs(w.center.z-initial.z)<.0001f);
            assert(std::abs(w.rotation.y)<.0001f);
            last=w.center.x;
        }
        assert(last>.189f && last<=.2001f);
        std::cout<<hz<<" Hz: lag "<<1000*(.2f-last)<<" mm\n";
    }
    B b;
    b.setup(1,.155f);
    b.pose.update(eye,look,true,false,{},0,0,.014f);
    b.origin=b.pose.center;
    Point tips[2]={V{0,.155f,.012f},{}};
    const float pinch[2]={-1,-1};
    auto tick=[&](){
        b.tick(tips,pinch,.014f);
        auto target=b.dragPoint(tips,b.pose,OVR::Matrix4f::Identity());
        b.pose.update(eye,look,false,true,target,0,0,.014f,true);
    };
    tick();assert(b.held==B::Move);
    tips[0]->x=.04f;tick();
    tips[0].reset();
    for(int i=0;i<6;++i)tick();
    assert(b.held==B::Move && b.near);
    V frozen=b.pose.center;
    tips[0]=V{-.2f,.155f,.01f};tick();
    assert(b.pose.center.Distance(frozen)<.0001f);
    tips[0].reset();
    for(int i=0;i<10;++i)tick();
    assert(!b.held && !b.near);
    for(int i=2;i<=8;i++){
        b.setup(i,.048f);
        assert(b.pose.valid && b.pose.center.Distance(frozen)<.0001f);
        assert(!b.pose.drag && !b.held);
    }
    std::cout<<"PASS tracking loss, reacquisition and page handoff\n";
}
