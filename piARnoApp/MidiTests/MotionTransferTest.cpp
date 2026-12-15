#include "../XrSamples/XrPassthrough/Src/Duet.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include <fstream>
#include <cassert>
#include <iostream>
int main(int argc,char** argv){
    assert(argc==2);
    std::ifstream input(argv[1],std::ios::binary|std::ios::ate);
    assert(input);
    std::vector<char> data(size_t(input.tellg()));
    input.seekg(0);
    input.read(data.data(),data.size());
    PianoLeap original;
    assert(original.loadMoon(data.data(),data.size()));
    auto n=PianoLeap::moonHeader;
    RecitalSkin skin;
    assert(skin.load(data.data()+n,data.size()-n,PianoLeap::moonFrames));
    using V=OVR::Vector3f;
    HandSurface surface;
    int checks=0;
    const auto model=OVR::Matrix4f::Translation(.1f,.3f,-.2f)*OVR::Matrix4f::RotationY(.4f);
    auto verify=[&](int h,const V* pose,unsigned mask){
        surface.clear();
        assert(skin.draw(surface,h,0,model,{0,.8f,.4f},mask,{},pose));
        assert(surface.vertices.size()==2380*3 && surface.indices.size()==4742*3);
        for(auto v:surface.vertices) assert(std::isfinite(v));
        const int tip[]={745,317,444,556,673};
        for(int f=0;f<5;f++) {
            auto v=model.Transform(pose[5+5*f]);
            for(int k=0;k<3;k++)assert(std::abs(surface.vertices[tip[f]*3+k]-v[k])<.0001f);
            if(mask&(1<<f))assert(surface.colors[tip[f]*4+3]>230);
        }
        ++checks;
    };
    for(int h=0;h<2;h++){
        surface.clear();
        assert(skin.draw(surface,h,400,model,{0,.8f,.4f}));
        auto native=surface.vertices;
        for(int f=1;f<=5;f++) for(int j=0;j<=10;j++){
            FingerDemo demo;
            demo.side=h?1:2;demo.finger=f;demo.press=j/10.f;
            V pose[26];
            demo.pose(pose,.0236f);
            verify(h,pose,1<<(f-1));
        }
        for(int i=0;i<coordination::count;i++) {
            PianoLeap clip;
            coordination::build(clip,i);
            unsigned prev=0;
            for(auto& frame:clip.frames) {
                auto mask=frame.mask[h];
                if(mask && mask!=prev)verify(h,frame.hand[h].data(),mask);
                prev=mask;
            }
        }
        surface.clear();
        assert(skin.draw(surface,h,400,model,{0,.8f,.4f}));
        assert(native==surface.vertices);
    }
    std::cout<<"PASS "<<checks<<" poses, fingertip positions, highlights and original playback"<<std::endl;
}
