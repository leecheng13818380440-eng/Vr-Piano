#pragma once
#include "Alignment.h"
#include "TouchDepth.h"
#include <array>
namespace trimui {
enum Id {None,Back,Retry,Expand,Confirm,Reset,Left,Right,Away,Near,Down,Up,
         Narrow,Wide,Short,Deep,TurnL,TurnR};
struct Button { Id id; float x,y,w,h; };
struct Layout {
    std::array<Button,16> cells{};
    int count=0;
    Layout(bool preview,bool expanded) {
        const float y=expanded?-103.f:-49.f;
        cells[count++]={Back,-168,y,76,43};
        cells[count++]={Retry,-84,y,76,43};
        if(!preview) return;
        cells[count++]={expanded?Reset:Expand,0,y,76,43};
        cells[count++]={Confirm,128,y,156,43};
        if(!expanded) return;
        for(int r=0;r<3;r++)for(int col=0;col<2;col++) {
            const int id=Left+2*(col*3+r);
            const float mid=col?108.f:-108.f;
            for(int i=0;i<2;i++)
                cells[count++]={Id(id+i),mid+(i?72:-72),63.f-54*r,54,44};
        }
    }
    Id hit(float x,float y) const {
        for(int i=0;i<count;i++){
            const auto& b=cells[i];
            if(std::abs(x-b.x)<b.w/2+3.5f && std::abs(y-b.y)<b.h/2+4)return b.id;
        }
        return None;
    }
};
struct Touch {
    int owner=-1;
    float x=0,y=0;
    bool armed=false;
    float gap=0,depth=0;
    Id hover=None,pressed=None;
    Id tick(int hand,float px,float py,float z,const Layout& layout) {
        if(hand!=owner) {armed=false;pressed=None;}
        gap=0;depth=z;
        owner=hand;x=px;y=py;hover=layout.hit(x,y);
        if(z>practice::TouchDepth::lift) {armed=true;pressed=None;}
        // Allow a shallow slide from the gutter, never a sweep behind the panel.
        if(hover==None && z<-.006f)armed=false;
        if(armed && hover!=None && z<=.014f) {
            armed=false;
            pressed=hover;
            return hover;
        }
        return None;
    }
};
// Keep independent approach histories. Only the chosen pointer is drawn.
struct PanelTouch : Touch {
    Touch fingers[2]{};
    void miss(int side,float dt) {
        auto& f=fingers[side];
        f.gap+=dt;
        if(f.gap>.075f) f={};
    }
    int select() const {
        int best=-1;
        float score=-1000;
        for(int i=0;i<2;i++) {
            const auto& f=fingers[i];
            if(f.owner<0 || f.gap>0)continue;
            float s=(f.hover!=None?2.f:0.f)+(f.armed?1.f:0.f)-std::abs(f.depth)+(i==owner?.004f:0.f);
            if(s>score){score=s;best=i;}
        }
        return best;
    }
    void show(int side) {
        static_cast<Touch&>(*this)=side<0?Touch{}:fingers[side];
    }
};
inline void apply(Id id,alignkeys::Keyboard& k,alignkeys::Trim& trim) {
    if(id<Left || id>TurnR)return;
    int dir=(id-Left)%2?1:-1;
    float mm=dir*.001f;
    switch((id-Left)/2) {
        case 0: trim.x+=dir;alignkeys::adjust(k,mm,0,0,0);break;
        case 1: trim.z+=dir;alignkeys::adjust(k,0,mm,0,0);break;
        case 2: trim.h+=dir;k.center.y+=mm;break;
        case 3: alignkeys::adjust(k,0,0,2*mm/alignkeys::whiteCount,0);break;
        case 4: alignkeys::adjust(k,0,0,0,mm);break;
        case 5: trim.angle+=dir;alignkeys::adjust(k,0,0,0,0,dir*.001745329f);break;
    }
}
}
