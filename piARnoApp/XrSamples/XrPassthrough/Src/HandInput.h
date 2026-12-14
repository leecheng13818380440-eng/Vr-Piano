#pragma once
#include "Alignment.h"
#include "WaitGate.h"
#include <array>

namespace handinput {
using V=OVR::Vector3f;
using Point=std::optional<V>;

// A MIDI strike supplies identity. Only use points around the attack, not a
// drifting finger after release. Reject lost tracking instead of reusing a pose.
struct Tap {
    enum class Error {None,Wrong,Lost,Moving};
    Error error=Error::None;
    double age=-1,hold=0;
    std::array<V,10> samples{};
    int count=0;
    Point resting;
    alignkeys::CornerFilter filter;
    void interrupt() {
        age=-1;count=0;hold=0;resting.reset();filter.clear();
    }
    Point tick(Point tip,int target,bool dwell,double dt,const std::vector<practice::Change>& changes) {
        if(dwell) {
            if(!tip) {interrupt();return {};}
            auto p=filter.sample(*tip);
            if(!p) {hold=0;resting.reset();return {};}
            if(!resting || p->Distance(*resting)>.009f) {resting=p;hold=0;}
            hold+=dt;
            if(hold<.75) return {};
            interrupt(); error=Error::None;
            return p;
        }
        int downs=0,key=-1;
        for(auto e:changes) if(e.down) {++downs;key=e.note;}
        if(downs && (downs!=1 || key!=target)) {
            interrupt();error=Error::Wrong;return {};
        }
        if(downs) {age=0;count=0;error=Error::None;}
        if(age<0) return {};
        if(!tip) {interrupt();error=Error::Lost;return {};}
        samples[count++]=*tip;
        age+=dt;
        if((age<.060 || count<3) && count<int(samples.size())) return {};
        // The lowest three samples are closest to the depressed key.
        std::sort(samples.begin(),samples.begin()+count,[](V a,V b){return a.y<b.y;});
        V p=(samples[0]+samples[1]+samples[2])/3.f;
        interrupt();
        for(int i=0;i<3;i++) if(samples[i].Distance(p)>.010f) {
            error=Error::Moving;return {};
        }
        return p;
    }
};

// Index centres on E1 and E7 span 42 intervals. The target on each white
// key is about 12 mm behind its front edge. No change to the locked pitch.
inline std::optional<alignkeys::Keyboard> keyboard(V left,V right,V head,bool dwell) {
    using namespace alignkeys;
    const auto v=right-left;
    float span=std::hypot(v.x,v.z),yaw;
    if(!(std::abs(span-nominalPitch*endKeyGaps)<=.035f) ||
        std::abs(v.y)>maxHeightDifference ||
        !fit(v.x,v.z,head.x-left.x,head.z-left.z,yaw)) return {};
    V along{std::cos(yaw),0,-std::sin(yaw)};
    if(v.Dot(along)<0) return {};
    V front=(left+right)*.5f+V{-along.z,0,along.x}*.012f;
    // Approximate fingertip centre above the surface when not depressing the key.
    if(dwell) front.y-=.008f;
    return Keyboard{front-V{-along.z,0,along.x}*(nominalDepth*.5f),yaw,
                    nominalPitch,nominalDepth,frontMidpoint};
}

struct Pointer {
    float x=0,y=0;
    double time=0,release=0;
    bool locked=false,visible=false;
    int target=-1;
    void clear() { *this={}; }
    int tick(Point local,bool home,bool library,int first,int visibleRows,double dt) {
        visible=local && local->z>.14f && local->z<.64f;
        if(!visible) {
            release+=dt;
            if(release>.20) locked=false;
            time=0;target=-1;return -1;
        }
        release=0;
        // Perspective projection from the cyclopean eye to the menu at 87 cm.
        x=870*local->x/(.87f-local->z);
        y=870*local->y/(.87f-local->z);
        int hit=-1;
        if(home) {
            if(std::abs(x)<320 && std::abs(y-73)<111) hit=0;
            for(int i=1;i<=4;i++)
                if(std::abs(x-(i-2.5f)*163)<75 && std::abs(y+130)<70) hit=i;
        } else for(int i=0;i<visibleRows;i++) {
            float cy=library?(visibleRows-1)*39.f-10.f-78*i:84+visibleRows*38.f-132-76*i;
            if(std::abs(x-(library?141:0))<(library?224:319) && std::abs(y-cy)<34) hit=first+i;
        }
        if(hit!=target || locked) time=0;
        target=hit;
        if(hit<0 || locked) return -1;
        time+=dt;
        if(time<.75) return -1;
        locked=true;time=0;
        return hit;
    }
};
}
