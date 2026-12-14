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
        assert(win.center.Length()>.75f);
    }
    assert(win.center.z>1 && !win.returning);
    win.update(eye,ahead,true,true,{},0,0,.01f);
    for(int i=0;i<30;i++) win.update(eye,ahead,false,true,V{i*.005f,0,-.4f},0,0,.01f);
    assert(win.drag && win.center.x>.15f);
    V placed=win.center;
    win.update(eye,ahead,false,true,{},0,0,.01f);
    assert(!win.drag && win.center.Distance(placed)<1e-6f);
    Pointer off;
    V side{.22f,.07f,1.25f},card{0,.073f,0};
    assert(off.tick(side+(card-side)*.35f,true,false,0,0,.01,side)==-1);
    assert(std::abs(off.x)<.01f && std::abs(off.y-73)<.01f && off.target==0);
    Pointer p;
    V a{0,.0365f,.435f};
    int clicks=0;
    for(int i=0;i<200;++i) if(p.tick(a,true,false,0,0,.01)==0) ++clicks;
    assert(clicks==1);
    p.tick({},false,true,0,0,.21);
    for(int i=0;i<90;++i) if(p.tick(V{.07f,-.005f,.435f},false,true,4,3,.01)==5) ++clicks;
    assert(clicks==2);
}
