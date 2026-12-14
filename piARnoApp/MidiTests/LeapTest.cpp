#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include "../XrSamples/XrPassthrough/Src/FingerDemo.h"
#include <cassert>
#include <fstream>
#include <iostream>

int main(int argc, char** argv) {
    assert(argc==2 || argc==3);
    for(int side:{1,2}) for(int finger=1;finger<=5;++finger) for(float press:{0.f,.5f,1.f}) {
        FingerDemo demo;
        demo.side=side;
        demo.finger=finger;
        demo.press=press;
        FingerDemo::V pose[26]{};
        demo.pose(pose,.0235f);
        HandSurface guide;
        guide.recital(pose,nullptr,0,{0,.43f,.46f},side==2,1u<<(finger-1));
        assert(guide.vertices.size()>1500 && guide.colors.size()*3==guide.vertices.size()*4 && !guide.indices.empty());
        for(float x:guide.vertices) assert(std::isfinite(x) && std::abs(x)<1);
        for(auto k:guide.indices) assert(k<guide.vertices.size()/3);
    }
    std::string raw;
    RecitalSkin skin;
    std::vector<float> previous;
    float maxShift=0;
    if(argc==3) {
        std::ifstream file(argv[2],std::ios::binary);
        raw.assign(std::istreambuf_iterator<char>(file),std::istreambuf_iterator<char>());
        assert(raw.size()>4 && raw.substr(0,4)=="SKN1" && !skin.load(raw.data()+4,raw.size()-4-1));
        assert(skin.load(raw.data()+4,raw.size()-4));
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
        const auto& frame=clip.frames[clip.index()];
        unsigned active[2]{};
        for(int k=28;k<=100;++k) {
            assert(bool(frame.finger[k])==keys[k]);
            if(!keys[k]) continue;
            int f=frame.finger[k]-1;
            assert(f>=0 && f<10);
            unsigned bit=1u<<(f%5);
            assert(!(active[f/5]&bit));
            active[f/5]|=bit;
            if(held[k] && i%2==0) assert(clip.frames[clip.index()-1].finger[k]==f+1);
        }
        for(int h=0;h<2;++h) assert(active[h]==frame.mask[h]);
        held=keys;
        if (clip.jump() && !jumping) ++jumps;
        jumping=clip.jump();
        lo=std::min(lo,clip.joint(0,1).x);
        hi=std::max(hi,clip.joint(0,1).x);
        mesh.clear();
        if(argc==3) {
            for(int h=0;h<2;++h)
                assert(skin.draw(mesh,h,clip.cursor,OVR::Matrix4f::Identity(),{0,.43f,.46f},active[h],clip.fingerLight(h)));
            for(int h=0;h<2;++h) for(int v=0;v<2380;++v) {
                int digit=chopin::digits[h][v]-48;
                bool lit=digit && (active[h] & (1u<<(digit-1)));
                const int alpha=mesh.colors[4*(2380*h+v)+3];
                constexpr int tips[]={745,317,444,556,673};
                if(!lit) assert(alpha<248);
                if(lit && v==tips[digit-1]) assert(alpha==252);
                if(!digit) assert(alpha<=148);
            }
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
