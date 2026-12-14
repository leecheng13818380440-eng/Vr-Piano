#include "../XrSamples/XrPassthrough/Src/AlignmentTouch.h"
#include <cassert>
#include <iostream>
int main(){
    using namespace trimui;
    for(auto layout:{Layout(false,false),Layout(true,false),Layout(true,true)}) {
        for(int i=0;i<layout.count;i++){
            const auto& b=layout.cells[i];
            Touch t;
            auto push=[&](float z,int side=0){return t.tick(side,b.x,b.y,z,layout);};
            assert(push(0)==None);
            assert(push(.04f)==None);
            assert(push(.002f)==b.id);
            assert(push(.002f)==None);
            assert(push(.015f)==None);
            assert(push(.003f)==None);
            assert(push(.045f)==None);
            assert(push(.003f,1)==None);
            assert(push(.035f,1)==None);
            assert(push(0,1)==b.id);
        }
    }
    alignkeys::Keyboard k{{0,0,0},.7f,.0236f,.136f,alignkeys::frontMidpoint};
    const auto a=alignkeys::anchorPosition(k);
    alignkeys::Trim t;
    apply(Wide,k,t); apply(Deep,k,t);apply(TurnL,k,t);
    assert(std::abs((k.pitch-.0236f)*43-.002f)<1e-6f);
    assert(std::abs(k.depth-.137f)<1e-6f);
    assert(a.Distance(alignkeys::anchorPosition(k))<1e-6f);
    apply(Left,k,t);apply(Near,k,t);apply(Up,k,t);
    assert(t.x==-1 && t.z==1 && t.h==1 && t.angle==-1);
    apply(Right,k,t);apply(Away,k,t);apply(Down,k,t);
    assert(a.Distance(alignkeys::anchorPosition(k))<1e-6f);
    for(int i=0;i<1000;i++){apply(Wide,k,t);apply(Short,k,t);}
    assert(k.pitch==alignkeys::maxPitch && k.depth==alignkeys::minDepth);
    std::cout<<"PASS alignment tap, release, switching hands, six axes and limits\n";
}
