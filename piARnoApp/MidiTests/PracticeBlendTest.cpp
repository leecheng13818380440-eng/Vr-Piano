#include "../XrSamples/XrPassthrough/Src/PracticeBlend.h"
#include "../XrSamples/XrPassthrough/Src/PerformanceScore.h"
#include <cassert>
#include <iostream>

int main() {
    PracticeBlend b;
    assert(b.percent==40 && b.bones()==68 && b.throughHand()==36);
    assert(std::abs(b.teacher(false)-.48f)<1e-6f && std::abs(b.teacher(true)-.78f)<1e-6f);
    assert(b.demoAlpha(0)==0);
    assert(int(b.demoAlpha(84))==151 && int(b.demoAlpha(116))==170);
    assert(int(b.demoAlpha(252))==int(252*.96f));
    for(int a=1;a<=255;++a)
        assert(b.demoAlpha(a)>=b.demoAlpha(a-1) && b.demoAlpha(a)<=255);
    for(int i=0;i<=100;i+=5) {
        PracticeBlend guide;
        guide.restore(i);
        assert(guide.teacher(false)<=guide.teacher(true) && guide.teacher(true)<=1.f);
    }
    const double dt=1./72.;
    for(int i=0;i<100;++i) assert(!b.update(.2f,false,dt));
    assert(b.percent==40);
    assert(!b.update(-1,false,dt) && b.percent==35);
    assert(b.update(0,false,dt) && !b.update(0,false,dt));
    for(int i=0;i<250;++i) assert(!b.update(-1,false,dt));
    assert(b.update(0,false,dt) && b.percent==0 && b.bones()==0 && b.throughHand()==0);
    assert(!b.teacher(false) && !b.teacher(true));
    for(int i=0;i<250;++i) b.update(1,false,dt);
    assert(b.percent==100 && b.update(0,false,dt));
    assert(b.throughHand()==255 && b.bones()==230 && b.teacher(true)==1.f);
    assert(b.update(0,true,dt) && b.percent==40);
    b.restore(123);
    assert(b.percent==40);
    PracticeLayers layers;
    layers.load(40,65,15);
    layers.adjust(0,0,false,true,dt);
    layers.adjust(.5f,-1,false,true,dt);
    layers.adjust(.9f,-.1f,false,true,dt);
    assert(layers.selected==1 && layers.guide.percent==65);
    layers.adjust(0,0,false,true,dt);
    layers.adjust(1,0,false,true,dt);
    assert(layers.adjust(0,0,false,true,dt));
    assert(layers.guide.percent==70 && layers.percent==40 && layers.skeleton.percent==15);
    layers.adjust(0,-1,false,true,dt);
    assert(layers.selected==2 && layers.adjust(0,0,true,true,dt));
    assert(layers.skeleton.percent==40 && layers.guide.percent==70);
    layers.adjust(1,0,false,false,dt);
    assert(layers.skeleton.percent==40);
    assert(layers.notes.percent==100);
    layers.adjust(0,0,false,true,dt);
    layers.adjust(0,-1,false,true,dt);
    layers.adjust(0,0,false,true,dt);
    assert(layers.selected==3);
    for(int i=0;i<250;i++) layers.adjust(-1,0,false,true,dt);
    assert(layers.notes.percent==25 && layers.skeleton.percent==40);
    assert(layers.adjust(0,0,true,true,dt) && layers.notes.percent==100);
    layers.loadNotes(5);
    assert(layers.notes.percent==100);
    layers.loadNotes(65);
    assert(layers.current().percent==65);
    scoreview::Drawing d;
    int last=-1;
    for(int v=0;v<=100;v+=5) {
        b.restore(v);
        assert(b.percent==v && b.bones()>last);
        last=b.bones();
        d.staff({},0);
        d.blendSlider(v,true);
        for(auto i:d.indices) assert(i<d.vertices.size()/3);
        for(auto f:d.vertices) assert(std::isfinite(f));
    }
    std::cout<<"Blend OK: 21 levels, hold, tap, dead zone, save, reset and geometry"<<std::endl;
}
