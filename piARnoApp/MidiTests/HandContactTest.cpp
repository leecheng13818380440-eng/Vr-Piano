#include "../XrSamples/XrPassthrough/Src/HandContact.h"
#include "../XrSamples/XrPassthrough/Src/AlignmentTouch.h"
#include <cassert>
#include <iostream>
int main() {
    HandContact c;
    using M=OVR::Matrix4f;
    std::vector<float> mesh{0,0,-1, -.1f,0,0, -.2f,.01f,0};
    assert(c.correction(mesh,0).LengthSq()==0);
    c.set(M::Scaling(1.4f,1.4f,1.4f),.2f,.1f,.005f);
    assert(c.atPanel({.27f,.13f,0}) && !c.atPanel({.30f,0,0}));
    assert(std::abs(c.front-.007f)<.00001f && std::abs(c.normal.Length()-1)<.00001f);
    c.set(M::RotationY(1.57079633f),.219f,.089f,.004f);
    assert(c.atPanel({.01f,0,0}));
    assert(!c.atPanel({.01f,-.25f,0}));
    assert(!c.atPanel({.15f,0,0}));
    assert(!HandContact{}.atPanel({0,0,0}));
    auto move=c.correction(mesh,3);
    assert(std::abs(move.x-.2065f)<.00001f);
    HandContact::shift(mesh,3,move);
    assert(mesh[2]==-1 && std::abs(mesh[6]-.0065f)<.00001f);
    assert(std::abs(mesh[3]-mesh[6]-.1f)<.00001f);
    assert(c.correction(mesh,3).Length()<.00001f);
    assert(c.correction({-.2f,-.2f,0},0).LengthSq()==0);
    using namespace trimui;
    Layout layout(true,true);
    auto b=layout.cells[0];
    Touch t;
    auto tap=[&](float z){return t.tick(0,b.x,b.y,z,layout);};
    assert(tap(-.04f)==None && tap(.04f)==None);
    assert(tap(.009f)==b.id && t.pressed==b.id);
    assert(tap(-.1f)==None && tap(.013f)==None);
    assert(tap(.04f)==None && t.pressed==None && tap(.008f)==b.id);
    std::cout<<"HandContact passed\n";
}
