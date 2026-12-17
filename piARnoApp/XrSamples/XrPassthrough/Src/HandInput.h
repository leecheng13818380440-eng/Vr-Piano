#pragma once
#include "TouchDepth.h"
#include "WorkActions.h"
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
    std::array<V,14> samples{};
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
        if((age<.090 || count<3) && count<int(samples.size())) return {};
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
    // A partly depressed key can leave one tip above the other. Keep the
    // midpoint for close pairs, limit the downward correction for outliers.
    else front.y-=std::clamp((std::abs(v.y)-.002f)*.5f,0.f,.007f);
    return Keyboard{front-V{-along.z,0,along.x}*(nominalDepth*.5f),yaw,
                    nominalPitch,nominalDepth,frontMidpoint};
}

// One pose per frame shared by both eyes and the fingertip hit test.
struct Window {
    V center{0,0,-1},rotation{0,0,0},grab{0,0,0},goal{0,0,-1};
    bool valid=false,drag=false,returning=false;
    double away=0;
    V dragForward{0,0,-1},dragEye{0,0,0};
    bool moved=false,oriented=false;
    float settle=0;
    // A touch moves in the original panel plane, even while the user looks
    // down or follows their hand with their head.
    void adopt(const Window& other) {
        *this=other;
        drag=returning=false;
        goal=center;
        away=0;
    }
    float distance=.54f, elevation=-.11f;
    static Window menu() {
        Window w;
        w.distance=.46f;
        return w;
    }
    void face(V eye) {
        V d=center-eye;
        rotation={std::atan2(d.y,std::hypot(d.x,d.z)),std::atan2(-d.x,-d.z),0};
    }
    bool update(V eye,V look,bool reset,bool home,Point midpoint,float sx,float sy,float dt,bool single=false) {
        const float horizontal=std::hypot(look.x,look.z);
        if(horizontal<.15f && !(valid && home && midpoint && !reset)) {drag=false;return false;}
        V forward=horizontal<.15f?V{-std::sin(rotation.y),0,-std::cos(rotation.y)}:
            V{look.x/horizontal,0,look.z/horizontal};
        if(drag && midpoint && !reset) forward=dragForward;
        V right{-forward.z,0,forward.x};
        const V target=eye+forward*distance+V{0,elevation,0};
        if(reset || !valid) {
            center=goal=target;oriented=false;valid=true;drag=returning=moved=false;away=settle=0;
            face(eye);
        }
        V d=center-eye;
        const bool stick=home && std::max(std::abs(sx),std::abs(sy))>.3f;
        if(home && (midpoint || stick)) {
            if(midpoint) {
                if(!drag) {
                    grab=*midpoint;
                    goal=center;
                    dragForward=forward;
                    dragEye=eye;
                } else if(grab.Distance(*midpoint)<std::clamp(.065f+2.f*dt,.09f,.18f)) {
                    goal+=(*midpoint-grab)*(single?1.f:1.6f);
                }
                grab=*midpoint;
            } else goal+=(right*sx+V{0,sy,0})*(.43f*dt);
            drag=bool(midpoint);
            const V pivot=drag?dragEye:eye;
            V g=goal-pivot;
            distance=std::clamp(g.Dot(forward),.43f,1.42f);
            elevation=std::clamp(g.y,-.36f,.24f);
            goal=pivot+forward*distance+right*std::clamp(g.Dot(right),-.55f,.55f)+V{0,elevation,0};
            // Filter millimetre jitter more heavily than intentional motion.
            const float gap=goal.Distance(center);
            const float response=14.f+48.f*std::clamp((gap-.001f)/.017f,0.f,1.f);
            center+=(goal-center)*(1-std::exp(-response*std::clamp(dt,0.f,.05f)));
            moved=true;
            if(oriented) settle=0;
            else if(drag) settle=.32f;
            else face(eye);
            away=0;returning=false;
            return true;
        }
        drag=false;
        if(settle>0 && !returning){
            V old=rotation;
            face(eye);
            float t=1-std::exp(-16.f*dt);
            float yaw=rotation.y-old.y;
            rotation.y=old.y+t*std::atan2(std::sin(yaw),std::cos(yaw));
            rotation.x=old.x+t*(rotation.x-old.x);
            settle-=dt;
        }
        // Ignore glances down at the piano. Reposition only after turning away.
        float range=std::hypot(d.x,d.z);
        bool far=range<.33f || range>1.8f || std::abs(d.y)>.65f ||
                 (horizontal>.60f && d.Dot(forward)<range*.63f);
        away=far?away+dt:0;
        if(oriented && range>=.25f && range<=1.8f && std::abs(d.y)<=.65f)return false;
        if(away>.9 && !returning) {oriented=false;goal=target;returning=true;}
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

// Only a pinch at the grip starts a one-handed move. A second pinch
// changes modes without reusing a delta from another hand.
struct Grip {
    int mode=0;
    float zoom=1,span=0,base=1;
    static float bar(bool settings) {return settings?-263.f:-296.f;}
    struct Frame {
        float x,y,r;
        float distance(float u,float v) const {
            float a=std::abs(u)-x+r,b=std::abs(v)-y+r;
            return std::hypot(std::max(a,0.f),std::max(b,0.f))+std::min(std::max(a,b),0.f)-r;
        }
    };
    static Frame frame(bool settings,bool library) {
        return library?Frame{395,267,37}:Frame{347,settings?236.f:274.f,34};
    }
    bool nearby=false;
    static bool over(V p,float factor,bool settings,bool library=false) {
        if(!(factor>0) || !(p.z>-.045f && p.z<.060f)) return false;
        const float mm=.001f*factor;
        const float d=frame(settings,library).distance(p.x/mm,p.y/mm);
        return d*factor>=-4.f && d*factor<=30.f;
    }
    // Only opposing pinches qualify for the wider two-hand capture band.
    static bool pair(Frame f,float scale,V a,V b,float cy=0) {
        auto near=[&](V p) {
            float d=f.distance(p.x*1000,(p.y-cy)*1000)*scale;
            return d>=-40 && d<=65 && p.z>-.085f && p.z<.10f;
        };
        if(!near(a) || !near(b))return false;
        auto opposite=[&](float u,float v,float half) {
            return u*v<0 && std::min(std::abs(u),std::abs(v))>=half*.60f;
        };
        return opposite(a.x,b.x,f.x*.001f) || opposite(a.y-cy,b.y-cy,f.y*.001f);
    }
    static bool pinched(float meters,bool active,bool paired) {
        return meters>=0 && meters<(active?.052f:paired?.036f:.027f);
    }
    using Q=OVR::Quatf;
    float dwell[2]{};
    bool locked=false,anchored=false;
    float pairedTime=0,lost=0;
    V axis{},offset{},mid{};
    Point wristDir;
    Q desired,filtered;
    void release() {mode=0;anchored=false;pairedTime=lost=dwell[0]=dwell[1]=0;}
    Point tick(Point l,Point r,bool onLeft,bool onRight,float dt,bool paired=false,bool occluded=false) {
        if(mode==3 && occluded && (!l || !r) && (lost+=dt)<.14f)return mid;
        if(lost>0 && l && r && mode==3) {
            anchored=false;span=l->Distance(*r);base=zoom;
        }
        lost=0;
        if(locked) {
            if((!l && !r) || (paired && l && r))locked=false;
            else return {};
        }
        if(mode==3 && (!l || !r || l->Distance(*r)<.075f)) {
            release();locked=bool(l || r);return {};
        }
        if((mode==1 && !l) || (mode==2 && !r)){release();return {};}
        // Brief brushes, closed hands in the content and crossing the rim
        // during a scroll cannot initiate a grab.
        dwell[0]=l && onLeft?dwell[0]+std::min(dt,.03f):0;
        dwell[1]=r && onRight?dwell[1]+std::min(dt,.03f):0;
        pairedTime=paired && l && r?pairedTime+std::min(dt,.03f):0;
        bool ready=pairedTime>=.04f;
        bool a=ready || (mode&1) || dwell[0]>=.10f;
        bool b=ready || (mode&2) || dwell[1]>=.10f;
        if(a && b && l && r) {
            float width=l->Distance(*r);
            if(mode!=3) {
                if(width<.12f)return {};
                span=width;base=zoom;anchored=false;
            }
            mode=3;
            float delta=width-span;
            float ratio=1+std::copysign(std::max(0.f,std::abs(delta)-.012f),delta)/span;
            zoom+=(std::clamp(base*ratio,.75f,1.45f)-zoom)*(1-std::exp(-18*dt));
            mid=(*l+*r)*.5f;
            nextAxis=(*r-*l).Normalized();
            return mid;
        }
        if(a && l){mode=1;return l;}
        if(b && r){mode=2;return r;}
        return {};
    }
    V nextAxis{};
    // The pinch span gives two axes of rotation. The wrist-to-pinch
    // direction projected across it resolves twist about that span.
    bool tablet(Window& w,Point wrists,float dt) {
        if(mode!=3)return false;
        if(lost>0)return true;
        Point up;
        if(wrists) {
            V v=mid-*wrists;
            v-=nextAxis*v.Dot(nextAxis);
            if(v.Length()>.045f)up=v.Normalized();
        }
        if(!anchored) {
            const V e=w.rotation;
            filtered=desired=Q(OVR::Axis_Z,e.z)*Q(OVR::Axis_Y,e.y)*Q(OVR::Axis_X,e.x);
            offset=desired.Inverted().Rotate(w.center-mid);
            anchored=true;
        } else {
            Q delta(axis,nextAxis);
            if(up && wristDir) {
                V old=delta.Rotate(*wristDir);
                float twist=std::atan2(nextAxis.Dot(old.Cross(*up)),old.Dot(*up));
                if(std::abs(twist)<.65f)delta=Q(nextAxis,twist)*delta;
            }
            desired=(delta*desired).Normalized();
        }
        axis=nextAxis;wristDir=up;
        float t=1-std::exp(-34*std::clamp(dt,0.f,.05f));
        filtered=filtered.Slerp(desired,t).Normalized();
        filtered.GetEulerAngles<OVR::Axis_Z,OVR::Axis_Y,OVR::Axis_X>(&w.rotation.z,&w.rotation.y,&w.rotation.x);
        w.goal=mid+desired.Rotate(offset)*(zoom/base);
        w.center+=(w.goal-w.center)*t;
        w.drag=w.returning=false;
        w.oriented=w.moved=true;
        w.settle=w.away=0;
        return true;
    }
};

struct Scroll {
    static constexpr float pitch=78.f;
    // Physical millimetres, independent of panel zoom.
    static constexpr float dragMm=12.f;
    int owner=-1;
    float origin=0,last=0,position=0,velocity=0,goal=0,missing=0;
    bool moving=false;
    int catchHand=-1;
    void clear() {*this={};}
    int first(int row,int end) const {
        return moving?std::clamp(int(std::round(position)),0,end):std::clamp(row-2,0,end);
    }
    float shift() const {return moving?(position-std::round(position))*pitch:0;}
    void begin(int hand,float y,int start) {
        clear();owner=hand;origin=last=y;position=goal=float(start);
    }
    // Require a fresh approach before braking. The lift that starts a fling
    // must not also stop it, or open a song under a moving finger.
    void catchTouch(Point right,Point left,float scale) {
        if(!moving || owner>=0)return;
        auto over=[&](Point p){
            return p && p->x>=-.083f*scale && p->x<=.365f*scale &&
                std::abs(p->y+.01f*scale)<.195f*scale && p->z>-.07f && p->z<.105f;
        };
        bool l=over(left),r=over(right);
        if(l==r){catchHand=-1;return;}
        auto p=l?*left:*right;
        if(p.z>.028f)catchHand=int(l);
        if(catchHand==int(l) && p.z<=.013f){
            owner=int(l);last=p.y*1000/scale;goal=position;
            velocity=missing=0;catchHand=-1;
        }
    }
    bool tick(Point tip,float scale,int end,int& row,float dt) {
        if(!(dt>0 && dt<=.08f && scale>0) || end<=0) {clear();return false;}
        if(owner>=0) {
            if(!tip || tip->z<-.08f || std::abs(tip->x)>.44f*scale) {
                if(!moving){clear();return false;}
                missing+=dt;
                velocity=0;
                if(missing<.085f && position>0 && position<end)return true;
                owner=-1;
            } else {
                const float y=tip->y*1000/scale;
                if(tip->z>(moving?.032f:practice::TouchDepth::lift)) {
                    owner=-1;
                    if(!moving)return std::abs(y-origin)*scale>=dragMm;
                } else {
                    if(missing>0){last=y;missing=0;goal=position;}
                    if(!moving){
                        if(std::abs(y-origin)*scale<dragMm)return false;
                        moving=true;
                        last=origin+std::copysign((dragMm-1)/scale,y-origin);
                    }
                    // Keep sub-millimetre noise out of both position and throw speed.
                    float dy=y-last;
                    if(std::abs(dy)*scale<.65f)dy=0;
                    last+=dy;
                    goal=std::clamp(goal+dy/pitch,0.f,float(end));
                    float speed=std::clamp(dy/(pitch*dt),-20.f,20.f);
                    velocity+=(speed-velocity)*(1-std::exp(-32*dt));
                    float response=40.f+65.f*std::min(1.f,std::abs(goal-position)*2);
                    position+=(goal-position)*(1-std::exp(-response*dt));
                    if(goal<=0 || goal>=end){velocity=0;position=goal;}
                }
            }
        }
        if(!moving)return false;
        if(owner<0) {
            // Integrate exponential friction exactly, including variable refresh rates.
            if(std::abs(velocity)>.8f) {
                float decay=std::exp(-5.8f*dt);
                position+=velocity*(1-decay)/5.8f;
                velocity*=decay;
            } else {
                float target=std::round(position);
                position+=(target-position)*(1-std::exp(-22*dt));
                if(std::abs(position-target)<.006f){position=target;moving=false;}
            }
        }
        position=std::clamp(position,0.f,float(end));
        if(position==0 || position==end)velocity=0;
        int top=int(std::round(position));
        if(std::clamp(row-2,0,end)!=top)row=top+2;
        return true;
    }
};

struct Pointer {
    static constexpr int Back=10000,Play=10001,Record=10002,Tier=10003,Shelf=10006,Work=10007;
    struct Box {float x=0,y=0,w=0,h=0;};
    Box box;
    float x=0,y=0,pressure=0;
    int target=-1,owner=-1;
    bool visible=false,nearby=false,armed=false,pressed=false;
    double hover=0,grace=0;
    float contactX=0,contactY=0;
    void clear() { *this={}; }
    static float size(float distance) {
        // Preserve the previous physical button width at arm's reach.
        return std::clamp(distance / .96f,.54f/.96f,1.f);
    }
    int locate(bool home,bool library,int first,int rows,bool graded=false,bool parts=false) {
        auto inside=[&](Box b) {
            if(std::abs(x-b.x)>b.w*.5f || std::abs(y-b.y)>b.h*.5f) return false;
            box=b;return true;
        };
        if(home) {
            if(inside({0,73,640,222})) return 0;
            for(int i=1;i<=4;i++) if(inside({(i-2.5f)*163,-130,150,140})) return i;
        } else {
            if(inside(library?Box{309,-238,106,48}:Box{269,-53-rows*38.f,104,48})) return Back;
            if(library && graded) for(int i=0;i<3;i++)
                if(inside({-102.f+i*108,219,99,54})) return Tier+i;
            if(library && graded && inside({-235,-238,221,45})) return Shelf;
            if(library && inside({0,-238,184,45})) return Record;
            if(library && parts){
                for(int i=0;i<3;++i)
                    if(inside({workui::x(i),workui::y,workui::width,workui::height})) return Work+i;
            } else if(library && inside({-235,-175,221,43})) return Play;
            for(int i=0;i<rows;i++) {
                float cy=library?workui::rowY(rows,i):rows*38.f-48-76*i;
                if(inside({library?141.f:0.f,cy,library?448.f:638.f,68})) return first+i;
            }
        }
        return -1;
    }
    // All distances are physical metres. UI layout is in unscaled millimetres.
    int tick(Point right,Point left,bool home,bool library,int first,int rows,double dt,V eye,float scale,
             bool graded=false,bool parts=false) {
        if(dt<=0 || dt>.08 || eye.z<.18f) {clear();return -1;}
        auto nearPanel=[&](Point p) {return p && p->z<.105f && p->z>-.07f &&
            std::abs(p->x)<.41f*scale && std::abs(p->y)<.28f*scale;};
        // Never fire on loss. Only the pressing hand can finish the tap.
        if(pressed) {
            const Point& active=owner?left:right;
            if(!active && (grace+=dt)<=.070) return -1;
            if(!nearPanel(active)) {clear();return -1;}
        }
        bool l=nearPanel(left),r=nearPanel(right);
        if(pressed) {l=owner==1;r=!l;}
        if(l==r) {clear();return -1;}
        grace=0;
        V p=l?*left:*right;
        visible=true;
        x=p.x*1000/scale;y=p.y*1000/scale;
        // Keep the original contact through small excursions into a gutter.
        // A neighbouring button must never receive the release.
        const Box original=box;
        int hit=locate(home,library,first,rows,graded,parts);
        if(pressed && hit!=target) {
            const float dx=std::max(0.f,std::abs(x-original.x)-original.w*.5f);
            const float dy=std::max(0.f,std::abs(y-original.y)-original.h*.5f);
            if(std::hypot(dx,dy)*scale<=9.f &&
               (hit<0 || p.z<=practice::TouchDepth::lift)) {
                hit=target;box=original;
            }
        }
        if(hit!=target || owner!=int(l)) {
            hover=0;armed=pressed=false;
        }
        target=hit;nearby=true;owner=int(l);
        pressure=0;
        if(hit<0) return -1;
        hover+=dt;
        if(pressed) {
            if((library && target<Back && std::abs(y-contactY)*scale>=Scroll::dragMm) ||
               std::hypot(x-contactX,y-contactY)*scale>20) {armed=pressed=false;return -1;}
            if(p.z>practice::TouchDepth::lift) {clear();return hit;}
        }
        if(p.z>.020f) armed=true;
        pressure=armed?std::clamp((.024f-p.z)/.024f,0.f,1.f):0.f;
        if(armed && !pressed && p.z<=.015f) {
            pressed=true;contactX=x;contactY=y;
        }
        if(pressed) pressure=1.f;
        return -1;
    }
};
}
