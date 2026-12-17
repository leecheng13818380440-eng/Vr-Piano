#include "../XrSamples/XrPassthrough/Src/FloatingBar.h"
#include <cassert>
#include <iostream>
using namespace handinput;
int main(){
    using B=FloatingBar;
    // The staff and controls use the same local frame even while moving.
    for(bool compact:{false,true}){
        const float bottom=B::scoreY(compact)+(compact?.094f:-.175f)*B::layerScale;
        assert(bottom-(B::barY+.027f)>.012f);
    }
    assert(B::barY-.027f-(B::dockY+.066f)>.012f);
    B split;
    split.setup(7,B::barY);
    split.split=true;
    for(int i=0;i<5;++i) split.add(B::Play,"play");
    assert(split.staffX()+.405f*B::layerScale+.016f<split.railX()-split.half()*split.railScale());
    assert(split.railY(B::dockY-.066f)>0);
    assert(split.railY(B::dockY+.078f)<split.railY(B::barY-.027f));
    for(float zoom:{.75f,1.f,1.25f}){
        split.edge.zoom=zoom;
        for(int i=0;i<5;++i){
            V world{(split.railX()+split.button(i)*split.railScale())*zoom,split.railY(B::barY)*zoom,.012f};
            auto tip=split.railPoint(split.local(world));
            assert(split.hit(tip.x,tip.y)==B::Play && tip.z==world.z);
        }
        Point layer[2]={V{split.staffX()-.1f,B::layerY+.018f*B::layerScale,.04f},{}};
        split.clearLayer();
        assert(!split.touchLayer(layer,false));
        layer[0]->z=0;
        assert(split.touchLayer(layer,false)==1);
    }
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
