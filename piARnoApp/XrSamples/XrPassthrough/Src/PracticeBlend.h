#pragma once
#include <algorithm>
#include <cmath>

// One setting for the three Moon practice modes. 40 reproduces build 46.
struct PracticeBlend {
    static constexpr int normal=40;
    int percent=normal;
    double hint=0;
    int direction=0;
    double repeat=0;
    bool dirty=false;
    void restore(int n) {percent=(n>=0 && n<=100 && n%5==0)?n:normal;}
    // Keep one tap precise, then repeat while held. Persist only at rest.
    bool update(float axis,bool reset,double dt) {
        hint=std::max(0.,hint-dt);
        int sign=axis>.42f?1:axis<-.42f?-1:0;
        if(reset || !sign) {
            direction=0;
            if(reset) {percent=normal;dirty=true;hint=2;}
            bool save=dirty;
            dirty=false;
            return save;
        }
        hint=2;
        repeat-=dt;
        if(sign!=direction || repeat<=0) {
            repeat=sign!=direction?.32:.085;
            direction=sign;
            const int next=std::clamp(percent+5*sign,0,100);
            dirty|=next!=percent;
            percent=next;
        }
        return false;
    }
    float mix(float atDefault,float maximum) const {
        return percent<=normal ? atDefault*percent/normal :
               atDefault+(maximum-atDefault)*(percent-normal)/(100-normal);
    }
    int bones() const {return int(std::lround(mix(68,230)));}
    int throughHand() const {return int(std::lround(mix(36,255)));}
    float teacher(bool pressed) const {return mix(pressed?.82f:.60f,1.f);}
};
