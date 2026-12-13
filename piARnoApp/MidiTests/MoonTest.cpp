#include "../XrSamples/XrPassthrough/Src/Moonlight.h"
#include "../XrSamples/XrPassthrough/Src/HandSurface.h"
#include <cassert>
#include <cstdio>
#include <fstream>
int main(int argc,char** argv) {
    PianoLeap clip;
    moon::build(clip);
    std::bitset<128> prior;
    HandSurface surface;
    int attacks=0;
    float step=0;
    for(size_t i=0;i<clip.frames.size();++i) {
        auto& fr=clip.frames[i];
        attacks+=int((fr.keys & ~prior).count());
        prior=fr.keys;
        surface.clear();
        for(int h=0;h<2;++h) {
            auto& p=fr.hand[h];
            surface.recital(p.data(),nullptr,0,{0,.42f,.5f},!h,fr.mask[h]);
            if(i) for(int j=1;j<26;++j)
                step=std::max(step,(p[j]-clip.frames[i-1].hand[h][j]).Length());
        }
        for(float x:surface.vertices) assert(std::isfinite(x));
        for(int k=28;k<=100;++k) if(fr.keys[k]) {
            int f=fr.finger[k]-1;
            assert(f>=0 && f<10 && (fr.mask[f/5] & (1u<<(f%5))));
            const auto tip=fr.hand[f/5][5+5*(f%5)];
            assert(std::abs(tip.x*1000-moon::x(k))<1.5f);
        }
    }
    assert(attacks==52 && prior.none() && step<.025f);
    if(argc==2) {
        std::ifstream notes(argv[1]);
        int start,end,n,part,found=0;
        while(notes>>start>>end>>n>>part && start<25000) {
            int i=int(std::ceil((start+650)*clip.fps/1000.));
            const auto& frame=clip.frames[i];
            assert(frame.keys[n] && !clip.frames[i-1].keys[n]);
            assert((frame.finger[n]<=5)==(part==2));
            ++found;
        }
        assert(found==attacks);
    }
    printf("Moonlight: %d attacks, peak step %.2f mm\n",attacks,step*1000);
}
