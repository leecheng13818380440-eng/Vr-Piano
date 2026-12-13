#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include "../XrSamples/XrPassthrough/Src/GrandPiano.h"
#include <cassert>
#include <fstream>
#include <iostream>

static std::vector<char> bytes(const char* name) {
    std::ifstream in(name,std::ios::binary|std::ios::ate);
    assert(in);
    std::vector<char> data(in.tellg());
    in.seekg(0);
    assert(in.read(data.data(),data.size()));
    return data;
}

int main(int argc,char** argv) {
    assert(argc==3);
    auto raw=bytes(argv[1]), pcm=bytes(argv[2]);
    GrandPiano piano;
    assert(piano.load(pcm.data(),pcm.size()));
    PianoLeap clip;
    constexpr auto start=PianoLeap::moonHeader;
    assert(!clip.loadMoon(raw.data(),start-1));
    assert(clip.loadMoon(raw.data(),raw.size()));
    RecitalSkin skin;
    auto load=[&](size_t n) {return skin.load(raw.data()+start,n,clip.frames.size());};
    assert(!load(raw.size()-start-1) && load(raw.size()-start));
    HandSurface mesh;
    std::bitset<128> prev;
    int strikes=0,unknown=0,bass=0;
    for(size_t i=0;i<clip.frames.size();++i) {
        const auto& f=clip.frames[i];
        strikes+=piano.keys(f.keys);
        if(f.keys[27] && !prev[27]) ++bass;
        for(int k=27;k<=100;++k)
            if(f.keys[k] && !prev[k] && !f.finger[k]) ++unknown;
        prev=f.keys;
        float sound[800];
        piano.render(sound,800);
        for(float v:sound) assert(std::isfinite(v));
        clip.cursor=i+.5;
        mesh.clear();
        for(int h=0;h<2;++h) {
            const auto weight=clip.fingerLight(h);
            assert(skin.draw(mesh,h,i+.5,OVR::Matrix4f::Identity(),{0,.4f,.5f},f.mask[h],weight));
            constexpr int tips[]={745,317,444,556,673};
            for(int j=0;j<5;++j) {
                assert(weight[j]>=0 && weight[j]<=.52f && clip.fingerLight(h,true)[j]==0);
                int a=mesh.colors[4*(2380*h+tips[j])+3];
                assert((a==252)==bool(f.mask[h]&(1u<<j)));
            }
        }
        assert(mesh.vertices.size()==2*2380*3 && mesh.indices.size()==2*4742*3);
        for(float v:mesh.vertices) assert(std::isfinite(v) && std::abs(v)<1);
    }
    std::cout<<"Moon81 attacks "<<strikes<<" unknown "<<unknown<<" bass "<<bass<<std::endl;
    assert(strikes==1475 && unknown==57 && bass>0);
}
