#pragma once
#include "TapKernel.h"
#include <filesystem>
#include <fstream>
#include <cstdint>
#include <string>

namespace tapmodel {
using Five=std::array<float,5>;
struct Window {
    Kernel::X history{};
    Five rest{};
    float floor=0,score=0;
    int slot=-1,count=0;
    int64_t last=-1,fired=-10000;
    bool edge=false;
    // Camera reach is in palm widths. Estimate a per-finger resting envelope
    // causally. This is a proxy for height, not a stereo measurement.
    void step(const Kernel& model,float cut,int64_t t,int hand,Five reach){
        if(hand!=slot||t-last>180||t<=last)*this={};
        slot=hand;
        float low=99;
        for(int i=0;i<5;i++){
            if(reach[i]<-900)continue;
            if(last<0)rest[i]=reach[i];
            float delta=(rest[i]-reach[i])*80.f;
            rest[i]+=(reach[i]-rest[i])*(delta<0?.48f:.015f);
            low=min(low,reach[i]=clamp(delta,-20.f,60.f));
        }
        last=t;
        Kernel::append(history,1,reach.data(),floor);
        if(low<35)floor+=(low<floor?.48f:.07f)*(clamp(low,-10.f,22.f)-floor);
        float hidden[Kernel::H];
        score=model.forward(history,hidden);
        edge=++count>=6&&score>=cut&&t-fired>=125;
        if(edge)fired=t;
    }
};
struct Shadow {
    Kernel model{};
    Window full,proxy;
    bool ready=false;
    float cut=0;
    std::string tag;
    void reset(){full={};proxy={};}
    bool load(const std::filesystem::path& file){
        reset();ready=false;
        std::ifstream in(file);
        std::string type,extra;
        auto value=[&](float& v){return (in>>v)&&std::isfinite(v)&&std::abs(v)<1000;};
        if(!(in>>type>>tag)||type!="TAP30"||tag.size()!=16||!value(cut)||cut<=0||cut>=1||!value(model.bias))return false;
        for(auto& v:model.out)if(!value(v))return false;
        for(auto& row:model.weight)for(auto& v:row)if(!value(v))return false;
        if(in>>extra)return false;
        return ready=true;
    }
    void step(int64_t t,int slot,const Five& reach){
        if(!ready)return;
        full.step(model,cut,t,slot,reach);
        proxy.step(model,cut,t,slot,{-999,reach[1],-999,-999,-999});
    }
};
}
