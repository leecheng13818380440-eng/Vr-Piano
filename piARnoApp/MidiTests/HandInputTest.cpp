#include "../XrSamples/XrPassthrough/Src/HandInput.h"
#include <cassert>
using namespace handinput;
int main(){
    V l{-.4956f,0,0},r{.4956f,0,0},head{0,.4f,.45f};
    auto k=keyboard(l,r,head,false);
    assert(k && std::abs(k->center.z+.056f)<.0001f);
    assert(!keyboard(r,l,head,false));
    assert(!keyboard(l,{.4f,0,0},head,false));
    assert(!keyboard(l,{.4956f,.04f,0},head,false));
    assert(keyboard(l,r,head,true)->center.y==-.008f);
    Tap t;
    assert(!t.tick(l,28,false,.01,{{29,true}}) && t.error==Tap::Error::Wrong);
    assert(!t.tick(l,28,false,.01,{{28,true},{29,true}}));
    assert(!t.tick({},28,false,.01,{{28,true}}) && t.error==Tap::Error::Lost);
    assert(!t.tick(l,28,false,.01,{{28,true}}));
    int hits=0;
    for(int i=0;i<30;++i) if(t.tick(l,28,false,.01,{})) ++hits;
    assert(hits==1);
    t.tick(l,28,false,.021,{{28,true}});
    t.tick(r,28,false,.021,{});
    assert(!t.tick(l,28,false,.021,{}) && t.error==Tap::Error::Moving);
    for(int i=0;i<100;++i) if(t.tick(r,100,true,.01,{})) ++hits;
    assert(hits==2);
    Window win;
    V eye{0,0,0}, ahead{0,0,-1};
    win.update(eye,ahead,false,true,{},0,0,.01f);
    V start=win.center;
    for(int i=0;i<150;i++) win.update(eye,{.3f,0,-.954f},false,true,{},0,0,.01f);
    assert(win.center.Distance(start)<1e-6f);
    for(int i=0;i<150;i++) win.update(eye,{.4f,-.91f,0},false,false,{},0,0,.01f);
    assert(win.center.Distance(start)<1e-6f);
    for(int i=0;i<300;i++) {
        win.update(eye,{0,0,1},false,true,{},0,0,.01f);
        assert(win.center.Length()>.46f);
    }
    assert(win.center.z>.5f && !win.returning);
    win.update(eye,ahead,true,true,{},0,0,.01f);
    for(int i=0;i<30;i++) win.update(eye,ahead,false,true,V{i*.005f,0,-.4f},0,0,.01f);
    assert(win.drag && win.center.x>.15f);
    V placed=win.center;
    win.update(eye,ahead,false,true,{},0,0,.01f);
    assert(!win.drag && win.center.Distance(placed)<1e-6f);
    Pointer p;
    V side{.22f,.07f,1.25f},card{0,.073f,0};
    V ray=side+(card-side)*.35f;
    for(int i=0;i<200;i++) assert(p.tick(ray,{},true,false,0,0,.01,side,1)==-1);
    assert(std::abs(p.x)<.01f && std::abs(p.y-73)<.01f && p.target==0);
    for(int i=0;i<32;i++) assert(p.tick({},{},true,false,0,0,.01,side,1,true)==-1);
    assert(p.tick({},{},true,false,0,0,.01,side,1,true,true)==0);
    assert(p.tick({},{},true,false,0,0,.01,side,1,true,true)==-1);
    V localEye{0,0,.54f};
    auto touch=[&](float z,float x=0,bool left=false) {
        V tip{x,.04f,z};
        return p.tick(left?Point{}:tip,left?tip:Point{},true,false,0,0,.014,localEye,.56f);
    };
    for(bool left:{false,true}) {
        for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z,0,left)==-1);
        assert(p.pressed);
        for(int i=0;i<100;i++) assert(touch(0,0,left)==-1);
        assert(touch(.022f,0,left)==0);
        assert(touch(.03f,0,left)==-1);
    }
    for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z)==-1);
    assert(touch(.002f,.032f)==-1 && touch(.023f,.032f)==-1);
    for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z)==-1);
    assert(p.tick({},{},true,false,0,0,.014,localEye,.56f)==-1);
    assert(touch(.022f)==-1);
    assert(p.tick(card,card,true,false,0,0,.014,localEye,.56f)==-1 && !p.visible);
    p.x=141;p.y=-10;assert(p.locate(false,true,4,3)==5);
    p.x=309;p.y=-238;assert(p.locate(false,true,4,3)==Pointer::Back);
    p.x=-235;p.y=-175;assert(p.locate(false,true,4,3)==Pointer::Play);
}
