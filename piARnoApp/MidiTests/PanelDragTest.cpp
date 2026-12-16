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
    for(int page=1;page<=8;page++){
        B panel;
        panel.setup(page,-.038f);
        panel.pose.update(eye,look,true,false,{},0,0,.014f);
        panel.region={243,100,18};
        panel.regionY=.136f;
        Point local[2],world[2];
        float pinch[2]={.02f,.02f};
        auto move=[&](float left,float right,float depth=.01f){
            for(int i=0;i<2;i++){
                V tip{i?right:left,.136f,depth};
                local[i]=panel.local(tip);
                world[i]=tip+V{0,0,-.48f};
            }
            return panel.manipulate(world,local,pinch,eye,look,.014f);
        };
        assert(!move(-.2f,.2f,.3f));
        pinch[1]=.06f;
        assert(!move(-.1f,.1f));
        V start=panel.pose.center;
        for(int i=0;i<7;i++)assert(!move(-.243f,.1f));
        assert(move(-.243f,.1f) && panel.edge.mode==1);
        assert(move(-.20f,.1f) && panel.pose.center.x>start.x);
        pinch[1]=.02f;
        for(int i=0;i<10;i++)assert(move(-.1f,.1f) && panel.edge.mode==1);
        for(int i=0;i<8;i++)assert(move(-.10f,.245f));
        assert(panel.edge.mode==3);
        for(int i=0;i<40;i++)assert(move(-.29f,.29f));
        assert(panel.edge.zoom>1.44f && panel.edge.zoom<=1.45f);
        V hit=panel.local({.2f*panel.edge.zoom,.12f*panel.edge.zoom,.016f});
        assert(std::abs(hit.x-.2f)<1e-5f && std::abs(hit.y-.12f)<1e-5f && hit.z==.016f);
        for(int i=0;i<40;i++)assert(move(-.05f,.05f));
        assert(panel.edge.zoom>=.75f && panel.edge.zoom<.76f);
        pinch[0]=pinch[1]=.06f;
        assert(move(-.05f,.05f) && !panel.edge.mode && !panel.pose.drag);
        assert(panel.quiet>0 && panel.tick(local,pinch,.014f)==B::None);
        panel.setup(page+1,.155f);
        assert(panel.edge.zoom<.76f && panel.pose.valid);
    }
    std::cout<<"PASS tracking loss, reacquisition and page handoff\n";
}
