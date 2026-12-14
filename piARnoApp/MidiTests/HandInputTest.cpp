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
    Pointer p;
    V a{0,.0365f,.435f};
    int clicks=0;
    for(int i=0;i<200;++i) if(p.tick(a,true,false,0,0,.01)==0) ++clicks;
    assert(clicks==1);
    p.tick({},false,true,0,0,.21);
    for(int i=0;i<90;++i) if(p.tick(V{.07f,-.005f,.435f},false,true,4,3,.01)==5) ++clicks;
    assert(clicks==2);
}
