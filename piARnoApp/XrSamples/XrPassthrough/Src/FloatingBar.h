#pragma once
#include "HandInput.h"

namespace handinput {
// The bar and the panel use the same world pose for both eyes and hit tests.
struct FloatingBar {
    enum Action {None,Move,Back,Play,Alternate,Staff,Older,Newer,More,Align,Restart,Visibility,Help,Flip,Wait,Slow,Fast,ScrollDown,ScrollUp,
                 PrevSong,NextSong,Rewind,Forward,Ghost,Side,Bones,ResetTime,Mark,Black,Close,NextLesson,Bridge,Listen,Again,Drill};
    Window pose;
    Grip edge;
    Grip::Frame region{};
    float regionY=0;
    bool dockVisible=false,split=false;
    static constexpr float staffHandleY=.303f;
    // Stand and transport are independent world anchors, not offsets on a
    // shared panel. Face each towards the seated player once, not every frame.
    void place(V eye,V right,V forward,bool left) {
        pose={};
        pose.valid=pose.oriented=true;
        pose.center=pose.goal=origin=eye+(left?right*(-.46f)+forward*.35f+V{0,-.07f,0}:
                                              forward*.53f+V{0,-.09f,0});
        pose.face(eye);
        edge={}; edge.zoom=left?.74f:1.f;
        shift={};
        release(); clearLayer();
    }
    void movePanel(const Point (&tips)[2],V eye,V look,float dt,const OVR::Matrix4f& rotation) {
        const auto grab=dragPoint(tips,pose,rotation);
        if(!pose.drag && !pose.returning)pose.goal=pose.center;
        pose.update(eye,look,false,true,grab,0,0,dt,true);
        shift=pose.center-origin;
    }
    // Only normalize the surface. Contact and pinch depths stay in real metres.
    V local(V tip) const {return {tip.x/edge.zoom,tip.y/edge.zoom,tip.z};}
    bool manipulate(const Point (&world)[2],const Point (&tips)[2],const float (&pinch)[2],
                    V eye,V look,float dt,Point wrists={}) {
        Point fingers[2];
        bool on[2]{},inside[2]{};
        const int before=edge.mode;
        bool paired=tips[0] && tips[1] && region.x>0 && !grid &&
            Grip::pair(region,edge.zoom,*tips[0],*tips[1],regionY);
        bool lost=(!world[0] || !world[1] || pinch[0]<0 || pinch[1]<0) &&
            pinch[0]<.052f && pinch[1]<.052f;
        const float drop=grid?.027f*((count+3)/4):0;
        for(int i=0;i<2;i++) {
            if(!world[i] || !tips[i] || !Grip::pinched(pinch[i],before&(1<<i),paired))continue;
            fingers[i]=world[i];
            auto p=*tips[i];
            if(p.z<-.045f || p.z>.060f)continue;
            auto check=[&](Grip::Frame f,float cy) {
                float d=f.distance(p.x*1000,(p.y-cy)*1000)*edge.zoom;
                inside[i]|=d<-4.f;
                on[i]|=d>=-4.f && d<=30;
            };
            if(region.x>0 && !grid)check(region,regionY);
            check({half()*1000,27+drop*1000,18},y-drop);
            if(dockVisible && !grid)check({243,66,25},dockY);
        }
        dockVisible=false;
        if(!before && (quiet>0 || held!=None || layerHeld)){edge.release();return false;}
        for(int i=0;i<2;i++)on[i]&=!inside[i];
        auto grab=edge.tick(fingers[0],fingers[1],on[0],on[1],dt,paired,lost);
        if(!before && !edge.mode)return false;
        if(!before){release();clearLayer();}
        if(before!=edge.mode)pose.drag=false;
        near=true;quiet=.20;
        if(!edge.tablet(pose,wrists,dt))pose.update(eye,look,false,true,grab,0,0,dt,true);
        shift=pose.center-origin;
        return true;
    }
    static constexpr float layerScale=.66f, layerY=.136f, dockY=-.144f;
    // Shared panel coordinates in metres. Compact artwork occupies y=94..174 mm.
    static constexpr float barY=-.038f;
    static constexpr float scoreY(bool compact) {
        return compact?layerY-(.175f+.094f)*layerScale:layerY;
    }
    static_assert(layerY-.199f*layerScale>barY+.027f+.012f);
    static_assert(barY-.027f>dockY+.066f);
    Action pressedFace=None;
    float travel=0,linger=0;
    float depth(Action id) const {return pressedFace==id?travel:0.f;}
    void animate(float dt) {
        if(pressedFace==None)return;
        linger=std::max(0.f,linger-dt);
        const bool down=held==pressedFace || linger>0;
        travel+=((down?1.f:0.f)-travel)*(1.f-std::exp(-(down?72.f:31.f)*dt));
        if(!down && travel<.01f){travel=0;pressedFace=None;}
    }
    static int setting(float u,float w,bool parts) {
        if(std::abs(u)<360 && std::abs(w+162)<22) {
            if(u>=210)return 20;
            if(u>=100)return 21;
        }
        if(parts && std::abs(w-90)<25)
            for(int i=0;i<3;i++)if(std::abs(u-(-279+150*i))<74)return 10+i;
        if(u>120 && u<358) {
            if(std::abs(w+87)<26)return 22;
            if(std::abs(w+23)<26)return 5;
        }
        if(u>=-359 && u<=101)for(int i=0;i<4;i++)if(std::abs(w-(18-i*43))<21)return 1+i;
        return 0;
    }
    bool layers=false,layerNear=false;
    float sx=0,sy=0;
    int layerOwner=-1,layerHeld=0;
    bool layerArmed=false;
    void clearLayer(){layerOwner=-1;layerArmed=layerNear=false;layerHeld=0;}
    int touchLayer(const Point (&tips)[2],bool parts) {
        int best=-1;float rank=1;
        for(int i=0;i<2;i++)if(tips[i]) {
            const auto p=*tips[i];
            if(std::abs(p.x)>.39f*layerScale || std::abs(p.y-layerY)>.199f*layerScale ||
               p.z<-.10f || p.z>.12f) continue;
            float score=std::abs(p.z)-(i==layerOwner?.018f:0);
            if(score<rank){best=i;rank=score;}
        }
        if(best<0){clearLayer();return 0;}
        if(layerOwner!=best)clearLayer();
        layerOwner=best;layerNear=true;
        auto p=*tips[best];sx=p.x*1000/layerScale;sy=(p.y-layerY)*1000/layerScale;
        if(p.z>.028f){layerArmed=true;layerHeld=0;}
        if(p.z<=.016f && layerArmed) {
            layerArmed=false;
            layerHeld=setting(sx,sy,parts);
            return layerHeld;
        }
        if(layerHeld==5 && std::abs(sy+23)<32)return 5;
        if(layerHeld>=1 && layerHeld<=4 && sx>=-212 && sx<=24 &&
           std::abs(sy-(18-(layerHeld-1)*43))<29)return layerHeld;
        return 0;
    }
    int page=0,owner=-1,count=0;
    bool expanded=false,grid=false;
    Action ids[24]{},hover=None,held=None;
    const char* labels[24]{};
    bool armed=false,pinched=false,near=false;
    float y=0,x=0,v=0;
    double quiet=0;
    float missing=0;
    // During a short occlusion hold the panel still. Rebase when tracking
    // resumes, never integrate a jump from the last observed fingertip.
    Point dragPoint(const Point (&tips)[2],Window& panel,const OVR::Matrix4f& rotation) const {
        if(held!=Move || owner<0 || !tips[owner] || missing>0) return {};
        V p=*tips[owner];p.x*=edge.zoom;p.y*=edge.zoom;
        if(!pinched)p.z=0;
        return panel.center+rotation.Transform(p);
    }
    V origin{};
    V shift{};
    void release() {missing=0;owner=-1;armed=near=pinched=false;held=hover=None;pose.drag=false;}
    void setup(int next,float top) {
        if(page!=next) {
            const auto previous=pose;
            const auto anchor=origin;
            const float zoom=edge.zoom;
            *this={};edge.zoom=zoom;page=next;pose.distance=.48f;pose.elevation=-.105f;
            if(previous.valid && previous.moved) {
                pose.adopt(previous);
                origin=anchor;
                shift=pose.center-origin;
            }
        }
        if(y!=top){release();y=top;}
        count=0;
    }
    void add(Action id,const char* label) {
        if(count<(grid?24:5)){ids[count]=id;labels[count++]=label;}
    }
    float half() const {return grid?.234f:.055f+.047f*count;}
    float handle() const {return grid?0.f:.055f-half();}
    float button(int i) const {return grid?(i%4-1.5f)*.113f:.157f-half()+i*.094f;}
    float buttonY(int i) const {return grid?y-.054f*(1+i/4):y;}
    Action hit(float u,float w) const {
        if(grid) {
            for(int i=0;i<count;i++) if(std::abs(w-buttonY(i))<.024f && std::abs(u-button(i))<.054f)return ids[i];
            return std::abs(w-y)<.025f && std::abs(u)<.054f?Move:None;
        }
        if(std::abs(w-y)>.026f)return None;
        if(std::abs(u-handle())<.052f)return Move;
        for(int i=0;i<count;i++)if(std::abs(u-button(i))<.046f)return ids[i];
        return None;
    }
    // Local coordinates in metres. A touch drag stays on the panel plane;
    // grabbing the handle like the home window also permits depth motion.
    Action tick(const Point (&tips)[2],const float (&pinch)[2],float dt) {
        animate(dt);
        quiet=std::max(0.,quiet-dt);
        near=false;
        if(held==Move) {
            const auto& p=tips[owner];
            if(!p || (pinched && pinch[owner]<0)){
                missing+=dt;
                if(missing<=.11f){near=true;return None;}
                release();quiet=.16;return None;
            }
            missing=0;
            if(pinched?pinch[owner]>.045f:p->z>.055f || p->z<-.15f) {
                release();quiet=.18;return None;
            }
            near=true;x=p->x;v=p->y;
            return None;
        }
        int best=-1;
        float rank=1;
        for(int i=0;i<2;i++)if(tips[i]) {
            auto p=*tips[i];
            if(p.z<-.095f || p.z>.115f || hit(p.x,p.y)==None)continue;
            float score=std::abs(p.z)-(owner==i?.012f:0);
            if(score<rank){best=i;rank=score;}
        }
        if(best<0){release();return None;}
        if(best!=owner){release();owner=best;}
        const auto p=*tips[best];
        near=true;x=p.x;v=p.y;
        hover=hit(x,v);
        if(quiet>0)return None;
        if(p.z>.026f){held=None;armed=true;}
        const bool grab=hover==Move && pinch[best]>=0 && pinch[best]<.028f && std::abs(p.z)<.055f;
        const bool touchMove=hover==Move && p.z>=-.035f && p.z<=.020f;
        if(!held && (grab || touchMove || (armed && p.z<=.016f))) {
            armed=false;held=hover;pinched=grab;
            pressedFace=held;travel=.46f;linger=.060f;
            quiet=.14;
            return held;
        }
        return None;
    }
};
}
