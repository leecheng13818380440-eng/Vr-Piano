#pragma once
#include "TouchDepth.h"
#include "OVR_Math.h"
#include <optional>
#include <cmath>
#include <algorithm>
namespace practice {
struct PalmMenu {
    using V=OVR::Vector3f;
    using Tip=std::optional<V>;
    enum Action {None,Play,Display,Home,Restart,Align,Close,Layer,Minus,Plus,Staff,Reset,Back};
    bool open=false,settings=false,armed=false,blocked=false;
    double raised=0,lost=0,quiet=0,timeout=0;
    Action hover=None,pressed=None,pending=None;
    V center{0,0,0},rotation{0,0,0};
    Tip cursor;
    static bool facing(V eye,V wrist,V index,V little,V middleTip,V indexTip,V ringTip) {
        // Left palm: little-to-index across the knuckles, fingers pointing up.
        V mid=(index+little)*.5f,normal=(index-little).Cross(mid-wrist),toEye=eye-mid;
        const float range=toEye.Length();
        return range>.18f && range<.77f && mid.y>eye.y-.29f && mid.y<eye.y+.24f &&
            middleTip.y>wrist.y+.075f && middleTip.Distance(wrist)>.135f &&
            indexTip.Distance(wrist)>.122f && ringTip.Distance(wrist)>.115f &&
            normal.Length()>.001f && normal.Dot(toEye)>.60f*normal.Length()*range;
    }
    void release() {hover=pressed=None;armed=false;cursor.reset();}
    void hide(bool latch) {
        release();open=settings=false;raised=0;pending=None;timeout=0;blocked=latch;
    }
    bool update(bool active,bool palm,bool midi,double dt) {
        quiet=midi?.56:std::max(0.,quiet-dt);
        if(!active || quiet>0 || dt<=0 || dt>.1) {hide(false);lost=0;return false;}
        if(!palm) {
            lost+=dt;release();raised=0;pending=None;timeout=0;
            if(lost>=.16) hide(false);
            return false;
        }
        lost=0;
        if(blocked) return false;
        if(timeout>0 && (timeout-=dt)<=0) pending=None;
        if(open) return false;
        raised+=dt;
        if(raised<.38) return false;
        open=true;return true;
    }
    static float x(int i) {return (i%3-1)*106.f;}
    static float y(int i) {return i<3?17.f:-48.f;}
    Action touch(Tip tip) {
        if(!open || lost>0 || !tip || tip->z<-.06f || tip->z>.11f) {release();return None;}
        Action hit=None;
        for(int i=0;i<6;++i) if(std::abs(tip->x*1000-x(i))<49 && std::abs(tip->y*1000-y(i))<28)
            hit=Action((settings?Layer:Play)+i);
        if(hit!=hover) release();
        if(std::abs(tip->x)<.17f && std::abs(tip->y)<.10f) cursor=tip;
        else cursor.reset();
        hover=hit;
        if(hit==None) return None;
        if(tip->z>practice::TouchDepth::approach) armed=true;
        if(armed && tip->z<practice::TouchDepth::press) pressed=hit;
        if(!pressed || tip->z<=practice::TouchDepth::lift) return None;
        release();
        if((hit==Restart || hit==Align) && pending!=hit) {
            pending=hit;timeout=3;return None;
        }
        pending=None;
        if(hit==Display || hit==Back) settings=hit==Display;
        else if(!settings) hide(true);
        return hit;
    }
};
}
