#include "../XrSamples/XrPassthrough/Src/FloatingBar.h"
#include <cassert>
#include <iostream>
using namespace handinput;
int main(){
    using B=FloatingBar;
    // Each frame has its own drag state, zoom, rotation and hit testing.
    B stand,side;
    stand.setup(7,B::staffHandleY);
    side.setup(7,B::barY);
    const V viewer{0,1.2f,0},axis{1,0,0},front{0,0,-1};
    stand.place(viewer,axis,front,false);
    side.place(viewer,axis,front,true);
    assert(stand.pose.center.x==0 && side.pose.center.x<-.4f && side.pose.rotation.y>0);
    assert(B::staffHandleY-.027f>B::layerY+.199f*B::layerScale);
    assert(B::barY-.027f>B::dockY+.078f);
    for(int i=0;i<5;++i)side.add(B::Play,"play");
    for(float zoom:{.74f,1.f,1.25f}){
        side.edge.zoom=zoom;
        for(int i=0;i<5;++i) {
            auto tip=side.local({side.button(i)*zoom,side.y*zoom,.012f});
            assert(side.hit(tip.x,tip.y)==B::Play && tip.z==.012f);
        }
        assert(stand.edge.zoom==1);
    }
    auto drag=[&](B& panel) {
        Point input[2]={V{panel.handle(),panel.y,.012f},{}};
        float pinch[2]={-1,-1};
        assert(panel.tick(input,pinch,.014f)==B::Move);
        auto start=panel.pose.center;
        for(int j=0;j<10;++j) {
            input[0]->y+=.004f;
            panel.movePanel(input,viewer,start-viewer,.014f,OVR::Matrix4f::Identity());
        }
        assert(panel.pose.center.y>start.y+.015f);
        panel.release();
    };
    auto stationary=side.pose.center;
    drag(stand);
    assert(side.pose.center.Distance(stationary)==0);
    stationary=stand.pose.center;
    drag(side);
    assert(stand.pose.center.Distance(stationary)==0);
    B cap;
    cap.setup(7,B::barY);
    cap.add(B::Play,"play");
    Point finger[2]={V{cap.button(0),cap.y,.04f},{}};
    float open[2]={-1,-1};
    assert(cap.tick(finger,open,.014f)==B::None);
    finger[0]->z=.01f;
    assert(cap.tick(finger,open,.014f)==B::Play);
    float initial=cap.depth(B::Play);
    assert(initial>0 && initial<1 && cap.depth(B::Back)==0);
    for(int i=0;i<8;i++) assert(cap.tick(finger,open,.014f)==B::None);
    assert(cap.depth(B::Play)>.99f);
    finger[0]->z=.07f;
    for(int i=0;i<20;i++) assert(cap.tick(finger,open,.014f)==B::None);
    assert(cap.depth(B::Play)==0);
    B b;
    Point tips[2]{};
    float pinch[2]={-1,-1};
    auto tick=[&](float x,float y,float z,float dt=.014f){
        tips[0]=V{x,y,z};
        return b.tick(tips,pinch,dt);
    };
    b.setup(6,.048f);
    b.add(B::Play,"play");b.add(B::More,"more");b.add(B::Back,"back");
    float a=b.handle(),p=b.button(0);
    assert(tick(a,b.y,.04f)==B::None);
    assert(tick(a,b.y,.01f)==B::Move);
    assert(tick(p,b.y,.005f,.3f)==B::None && b.held==B::Move);
    assert(tick(p,b.y,.06f)==B::None && !b.held);
    assert(tick(p,b.y,.01f,.2f)==B::None);
    assert(tick(p,b.y,.04f)==B::None);
    assert(tick(p,b.y,.01f)==B::Play);
    assert(tick(p,b.y,.01f,.5f)==B::None);
    b.setup(6,-.038f);b.add(B::Play,"resume");
    assert(tick(b.button(0),b.y,.003f)==B::None);
    pinch[0]=.021f;
    assert(tick(b.handle(),b.y,.04f)==B::Move);
    pinch[0]=.06f;
    assert(tick(b.handle(),b.y,.04f)==B::None && !b.held);
    b.setup(8,.145f);b.grid=true;
    for(int i=0;i<18;i++)b.add(i==17?B::Close:B::Fast,"item");
    for(int i=0;i<b.count;i++)assert(b.hit(b.button(i),b.buttonY(i))==b.ids[i]);
    assert(b.hit(b.handle(),b.y)==B::Move);
    for(int i=0;i<4;i++)assert(B::setting(-100,18-43*i,false)==1+i);
    for(int i=0;i<3;i++){
        assert(B::setting(-279+150*i,90,true)==10+i);
        assert(B::setting(-279+150*i,90,false)==0);
        assert(B::setting(166+73*i,-23,false)==5);
    }
    assert(B::setting(284,-162,false)==20 && B::setting(157,-162,false)==21);
    assert(B::setting(305,-87,false)==22);
    tips[0]={};tips[1]=V{-.1f,B::layerY+.018f*B::layerScale,.04f};
    assert(!b.touchLayer(tips,false));
    tips[1]->z=0;
    assert(b.touchLayer(tips,false)==1);
    tips[1]->x=0;
    assert(b.touchLayer(tips,false)==1);
    tips[1]->x=.18f;
    assert(!b.touchLayer(tips,false));
    tips[1]=V{.15f*B::layerScale,B::layerY-.023f*B::layerScale,.04f};
    assert(!b.touchLayer(tips,false));
    tips[1]->z=0;
    assert(b.touchLayer(tips,false)==5);
    tips[1]->x=.33f*B::layerScale;
    assert(b.touchLayer(tips,false)==5 && b.sx>329);
    std::cout<<"PASS drag capture, release guard, grid, layer sliders and part selection\n";
}
