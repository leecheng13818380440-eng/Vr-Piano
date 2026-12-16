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
    // Standalone demo only. Lift thin palm and finger surfaces while
    // retaining the wrist fade and the original peak fingertip opacity.
    static float demoAlpha(float alpha) {
        return std::min(1.8f*alpha, 110.f+.52f*alpha);
    }
    float teacher(bool pressed) const {
        return mix(pressed?.78f:.48f,1.f);
    }
};

// The original value controls keyboard fill and passthrough over live hands.
// Older settings seed both additional channels with the same value.
struct PracticeLayers : PracticeBlend {
    PracticeBlend guide,skeleton,notes;
    PracticeLayers() {notes.percent=100;}
    void loadNotes(int value) {
        notes.percent=value>=25 && value<=100 && value%5==0?value:100;
    }
    int selected=0;
    bool armed=false,vertical=false;
    PracticeBlend& channel(int i) {return i==1?guide:i==2?skeleton:i==3?notes:static_cast<PracticeBlend&>(*this);}
    const PracticeBlend& current() const {return selected==1?guide:selected==2?skeleton:selected==3?notes:static_cast<const PracticeBlend&>(*this);}
    void load(int keys,int teacherLevel,int bonesLevel) {
        restore(keys);
        guide.restore(teacherLevel);
        skeleton.restore(bonesLevel);
    }
    bool adjust(float x,float y,bool reset,bool active,double dt) {
        if(!active) {x=y=0;armed=vertical=false;}
        else if(std::max(std::abs(x),std::abs(y))<.28f) {
            armed=true;vertical=false;
        } else if(armed && std::abs(y)>.60f && std::abs(y)>std::abs(x)) {
            selected=(selected+(y>0?3:1))%4;
            armed=false;vertical=true;
            channel(selected).hint=2;
        } else if(std::abs(x)>.42f && std::abs(x)>=std::abs(y)) armed=false;
        bool persist=false;
        for(int i=0;i<4;++i) {
            float axis=i==selected && !vertical && std::abs(x)>=std::abs(y)?x:0;
            persist|=channel(i).update(axis,active && reset && i==selected,dt);
        }
        if(active && reset && selected==3) notes.percent=100;
        notes.percent=std::max(25,notes.percent);
        return persist;
    }
};
