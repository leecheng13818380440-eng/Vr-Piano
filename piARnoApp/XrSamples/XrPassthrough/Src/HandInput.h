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

// One pose per frame shared by both eyes and the fingertip hit test.
struct Window {
    V center{0,0,-1},rotation{0,0,0},grab{0,0,0},goal{0,0,-1};
    bool valid=false,drag=false,returning=false;
    double away=0;
    float distance=.54f, elevation=-.11f;
    void face(V eye) {
        V d=center-eye;
        rotation={std::atan2(d.y,std::hypot(d.x,d.z)),std::atan2(-d.x,-d.z),0};
    }
    bool update(V eye,V look,bool reset,bool home,Point midpoint,float sx,float sy,float dt) {
        const float horizontal=std::hypot(look.x,look.z);
        if(horizontal<.15f) {drag=false;return false;}
        V forward{look.x/horizontal,0,look.z/horizontal};
        V right{-forward.z,0,forward.x};
        const V target=eye+forward*distance+V{0,elevation,0};
        if(reset || !valid) {
            center=goal=target;valid=true;drag=returning=false;away=0;
            face(eye);
        }
        V d=center-eye;
        const bool stick=home && std::max(std::abs(sx),std::abs(sy))>.3f;
        if(home && (midpoint || stick)) {
            if(midpoint) {
                if(!drag) grab=*midpoint;
                else if(grab.Distance(*midpoint)<.10f) goal+=(*midpoint-grab)*1.6f;
                grab=*midpoint;
            } else goal+=(right*sx+V{0,sy,0})*(.43f*dt);
            drag=bool(midpoint);
            V g=goal-eye;
            distance=std::clamp(g.Dot(forward),.43f,1.42f);
            elevation=std::clamp(g.y,-.36f,.24f);
            goal=eye+forward*distance+right*std::clamp(g.Dot(right),-.55f,.55f)+V{0,elevation,0};
            center+=(goal-center)*(1-std::exp(-23*dt));
            face(eye);away=0;returning=false;
            return true;
        }
        drag=false;
        // Ignore glances down at the piano. Reposition only after turning away.
        float range=std::hypot(d.x,d.z);
        bool far=range<.33f || range>1.8f || std::abs(d.y)>.65f ||
                 (horizontal>.60f && d.Dot(forward)<range*.63f);
        away=far?away+dt:0;
        if(away>.9 && !returning) {goal=target;returning=true;}
        if(returning) {
            if(std::hypot(goal.x-eye.x,goal.z-eye.z)<.39f) goal=target;
            // Swing around the viewer rather than cutting through their head.
            V g=goal-eye;
            float t=1-std::exp(-5*dt),a=std::atan2(d.x,-d.z);
            float turn=std::atan2(g.x,-g.z)-a;
            a+=std::atan2(std::sin(turn),std::cos(turn))*t;
            range=std::max(.40f,range+(std::hypot(g.x,g.z)-range)*t);
            center=eye+V{std::sin(a)*range,d.y+(g.y-d.y)*t,-std::cos(a)*range};
            face(eye);
            if(center.Distance(goal)<.004f) {returning=false;away=0;}
            return true;
        }
        goal=center;
        return false;
    }
};

struct Pointer {
    static constexpr int Back=10000,Play=10001;
    struct Box {float x=0,y=0,w=0,h=0;};
    Box box;
    float x=0,y=0,pressure=0;
    int target=-1,owner=-1;
    bool visible=false,nearby=false,armed=false,pressed=false;
    double hover=0,grace=0;
    float contactX=0,contactY=0;
    void clear() { *this={}; }
    static float size(float distance) {return std::clamp(distance / .96f,.49f,1.f);}
    int locate(bool home,bool library,int first,int rows) {
        auto inside=[&](Box b) {
            if(std::abs(x-b.x)>b.w*.5f || std::abs(y-b.y)>b.h*.5f) return false;
            box=b;return true;
        };
        if(home) {
            if(inside({0,73,640,222})) return 0;
            for(int i=1;i<=4;i++) if(inside({(i-2.5f)*163,-130,150,140})) return i;
        } else {
            if(inside(library?Box{309,-238,106,48}:Box{269,-53-rows*38.f,104,48})) return Back;
            if(library && inside({-235,-175,221,43})) return Play;
            for(int i=0;i<rows;i++) {
                float cy=library?(rows-1)*39.f-10.f-78*i:rows*38.f-48-76*i;
                if(inside({library?141.f:0.f,cy,library?448.f:638.f,68})) return first+i;
            }
        }
        return -1;
    }
    // All distances are physical metres. UI layout is in unscaled millimetres.
    int tick(Point right,Point left,bool home,bool library,int first,int rows,double dt,V eye,float scale,
             bool pinching=false,bool accept=false) {
        if(dt<=0 || dt>.08 || eye.z<.18f) {clear();return -1;}
        auto nearPanel=[&](Point p) {return p && p->z<.105f && p->z>-.07f &&
            std::abs(p->x)<.41f*scale && std::abs(p->y)<.28f*scale;};
        bool l=nearPanel(left),r=nearPanel(right);
        if(l && r) {clear();return -1;}
        if(!l && !r && (pinching || accept) && !nearby && target>=0 && hover>=.07) {
            grace+=dt;
            if(grace>.52) {clear();return -1;}
            pressure=std::min(1.f,float(grace*4));
            if(accept) {int result=target;clear();return result;}
            return -1;
        }
        if(pinching || accept || (!l && !r && !right)) {clear();return -1;}
        grace=0;
        V p=l?*left:*right;
        const bool direct=l || r;
        if(!direct) {
            if(p.z<.105f || eye.z-p.z<.15f || eye.z-p.z>.85f) {clear();return -1;}
            p=eye+(p-eye)*(eye.z/(eye.z-p.z));
        }
        visible=true;
        x=p.x*1000/scale;y=p.y*1000/scale;
        int hit=locate(home,library,first,rows);
        if(hit!=target || direct!=nearby || owner!=int(l)) {
            hover=0;armed=pressed=false;
        }
        target=hit;nearby=direct;owner=int(l);
        pressure=0;
        if(hit<0) return -1;
        hover+=dt;
        if(!direct) return -1;
        if(pressed) {
            if(std::hypot(x-contactX,y-contactY)*scale>20) {armed=pressed=false;return -1;}
            if(p.z>.018f) {clear();return hit;}
        }
        if(p.z>.029f) armed=true;
        pressure=armed?std::clamp((.024f-p.z)/.024f,0.f,1.f):0.f;
        if(armed && !pressed && p.z<=.004f && hover>=.035) {
            pressed=true;contactX=x;contactY=y;
        }
        return -1;
    }
};
}
