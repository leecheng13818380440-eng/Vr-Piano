#include "../XrSamples/XrPassthrough/Src/HandSurface.h"
#include "../XrSamples/XrPassthrough/Src/PianoLeap.h"
#include <cassert>
#include <fstream>
#include <iostream>
int main(int argc,char** argv) {
    assert(argc==2);
    std::ifstream input(argv[1],std::ios::binary);
    std::vector<char> bytes(4+400*951);
    input.read(bytes.data(),bytes.size());
    PianoLeap clip;
    assert(clip.loadStudy(bytes.data(),bytes.size()));
    HandSurface body,edge;
    bool valid[26];
    std::fill_n(valid,26,true);
    const HandSurface::V eye{0,.48f,.32f};
    for(auto& frame:clip.frames) {
        body.clear();edge.clear();
        for(auto& hand:frame.hand) {
            body.glove(hand.data(),valid,eye,false,1);
            edge.glove(hand.data(),valid,eye,true,1);
        }
        assert(!body.indices.empty() && body.indices==edge.indices);
        const size_t n=body.vertices.size()/3;
        assert(body.colors.size()==n*4 && edge.colors.size()==n*4);
        assert(*std::max_element(body.indices.begin(),body.indices.end())<n);
        float width=0;
        int minA=255,maxA=0;
        for(size_t i=0;i<n;i++) {
            float d=0;
            for(int j=0;j<3;j++) {
                float delta=body.vertices[3*i+j]-edge.vertices[3*i+j];
                d+=delta*delta;
            }
            assert(std::isfinite(d) && d<.000025f);
            width=std::max(width,std::sqrt(d));
            assert(body.colors[4*i+3]<=74);
            minA=std::min(minA,int(edge.colors[4*i+3]));
            maxA=std::max(maxA,int(edge.colors[4*i+3]));
        }
        assert(width>=.001f && minA<10 && maxA>=160);
    }
    auto pose=clip.frames[110].hand[1];
    valid[1]=false;
    body.clear();body.glove(pose.data(),valid,eye,true,1);
    assert(body.indices.empty());
    valid[1]=true;
    valid[10]=false;
    pose[10].x=NAN;
    body.glove(pose.data(),valid,eye,true,0);
    for(float f:body.vertices) assert(std::isfinite(f));
    for(size_t i=3;i<body.colors.size();i+=4) assert(body.colors[i]==0);
    std::cout<<"PASS glove: 951 two-hand poses, shell width, wrist fade, missing tracking and zero opacity\n";
}
