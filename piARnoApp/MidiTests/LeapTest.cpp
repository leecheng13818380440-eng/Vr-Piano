#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    assert(argc==2 || argc==3);
    RecitalSkin skin;
    std::vector<float> previous;
    float maxShift=0;
    if(argc==3) {
        std::ifstream file(argv[2],std::ios::binary);
        std::string raw((std::istreambuf_iterator<char>(file)),{});
        assert(!raw.empty() && !skin.load(raw.data(),raw.size()-1));
        assert(skin.load(raw.data(),raw.size()));
    }
    std::ifstream in(argv[1]);
    std::string data((std::istreambuf_iterator<char>(in)), {});
    PianoLeap clip;
    assert(!clip.load("FE1 360\n1 101"));
    assert(!clip.load(data.substr(0,data.size()/2)));
    assert(clip.load(data));
    assert(!clip.load(data+" surplus") && clip.frames.size()==360);
    assert(clip.speed()==.5f);
    clip.advance(.05);
    assert(clip.cursor>1.49 && clip.cursor<1.51);
    clip.paused=true;
    double pos=clip.cursor;
    clip.advance(.1);
    assert(clip.cursor==pos);
    clip.restart();
    assert(!clip.paused && clip.index()==0);
    assert(clip.frames.front().keys.test(49));
    HandSurface mesh;
    using V=PianoLeap::V;
    float lo=1, hi=-1;
    int events=0, jumps=0;
    bool jumping=false;
    std::bitset<128> held;
    for(int i=0;i<720;++i) {
        clip.cursor=.5*i;
        const auto& keys=clip.frames[clip.index()].keys;
        events+=int((keys & ~held).count());
        held=keys;
        if (clip.jump() && !jumping) ++jumps;
        jumping=clip.jump();
        lo=std::min(lo,clip.joint(0,1).x);
        hi=std::max(hi,clip.joint(0,1).x);
        mesh.clear();
        if(argc==3) {
            for(int h=0;h<2;++h)
                assert(skin.draw(mesh,h,clip.cursor,OVR::Matrix4f::Identity(),{0,.43f,.46f}));
            assert(mesh.vertices.size()==2380*6 && mesh.indices.size()==4742*6);
            for(size_t j=0;j<previous.size();++j)
                maxShift=std::max(maxShift,std::abs(mesh.vertices[j]-previous[j]));
            previous=mesh.vertices;
        }
        for(int h=0;h<2;++h) {
            V pose[26], trail[10];
            for(int j=0;j<26;++j) pose[j]=clip.joint(h,j);
            for(int j=0;j<10;++j) trail[j]=clip.joint(h,1,2*j)+V{0,.020f,0};
            for(int f=2;f<=22;f+=5) for(int j=f;j<f+3;++j) {
                float len=(pose[j]-pose[j+1]).Length();
                assert(len>.002f && len<.07f);
            }
            mesh.recital(pose,trail,10,{0,.43f,.46f},h==0);
        }
        assert(mesh.vertices.size()>3000 && mesh.indices.size()%3==0);
        assert(mesh.colors.size()*3==mesh.vertices.size()*4);
        for(float x:mesh.vertices) assert(std::isfinite(x) && std::abs(x)<1);
        for(auto k:mesh.indices) assert(k<mesh.vertices.size()/3);
    }
    std::cout<<"Peak coordinate step (mm): "<<maxShift*1000<<std::endl;
    assert(maxShift<.035f);
    assert(hi-lo>.21f && jumps==2 && events==105);
    clip.advance(.05);
    assert(clip.gap() && clip.index()==359);
    clip.rate=2;
    for(int i=0;i<4;++i) clip.advance(.1);
    assert(!clip.gap() && clip.index()<3);
    std::cout<<"Leap OK: 720 poses, "<<events<<" notes, "<<jumps
             <<" motion cues, left wrist range "<<(hi-lo)*1000<<" mm\n";
}
