#pragma once
#include "PerformanceScore.h"
#include <string>

namespace scoreview {
struct MenuRow {
    std::string title,subtitle,action;
    int icon=0;
    bool enabled=true;
    float progress=-1;
};
struct MenuView {
    std::string title,status;
    std::vector<MenuRow> rows;
    int first=0,count=0,selected=0;
    bool home=false,connected=false;
};
struct Caption {
    std::string text;
    float x,y,size;
    Ink ink;
    bool centered;
};

inline void symbol(Drawing& d,int icon,float x,float y,Ink c) {
    const auto line=[&](float l,float b,float r,float t) {d.line(x+l,y+b,x+r,y+t,2.7f,c);};
    if(icon==0) {
        // Outline of a crescent with a small four-point star.
        for(int i=0;i<22;++i) {
            auto arc=[&](float ox,float oy,float radius,float a,float span) {
                float t=a+i*span/22,u=t+span/22;
                line(ox+radius*std::cos(t),oy+radius*std::sin(t),
                     ox+radius*std::cos(u),oy+radius*std::sin(u));
            };
            arc(-1,-1,13,1.81f,4.23f);
            arc(7,7,12,2.74f,2.35f);
        }
        line(9,6,9,14);line(5,10,13,10);
    } else if(icon==1) {
        line(-7,-7,-7,9);line(-7,9,10,13);line(10,13,10,-3);
        d.oval(x-10,y-8,5,4,c,.2f);d.oval(x+7,y-4,5,4,c,.2f);
    } else if(icon==2) {
        for(int i=-2;i<=2;++i)
            d.card(x+6*i,y,3.4f,i==0?26:i==-1||i==2?17:10,1.7f,c);
    } else if(icon==3) {
        for(int i=-1;i<=1;++i) d.card(x+i*10,y,8,24,2,c);
        for(int i:{-1,1}) d.box(x+i*5,y+6,5,13,dark);
    } else {
        for(int i=-1;i<=1;++i) {
            line(-13,8*i,13,8*i);
            d.oval(x+(i==0?6:-5),y+8*i,3.7f,3.7f,c);
        }
    }
}

inline void menuSurface(Drawing& d,std::vector<Caption>& labels,const MenuView& menu) {
    d.clear();
    labels.clear();
    constexpr Ink white{248,252,255,255},soft{195,216,237,255},navy{14,40,66,255};
    const float top=84+menu.rows.size()*38.f;
    auto text=[&](std::string s,float x,float y,float size,Ink ink,bool center=false) {
        labels.push_back({s,x,y,size,ink,center});
    };
    d.slate(694,top*2,34);
    d.z=1;
    symbol(d,2,-294,top-49,mint);
    text(menu.title,-259,top-48,31,white);
    d.glass(227,top-48,166,37,18,{9,29,49,175},{17,39,62,182},{144,201,222,108},1);
    d.z=2;
    d.oval(167,top-48,4.8f,4.8f,menu.connected?mint:gold);
    text(menu.status,239,top-48,17,white,true);
    for(size_t i=0;i<menu.rows.size();++i) {
        const auto& item=menu.rows[i];
        const bool active=menu.first+int(i)==menu.selected;
        const float y=top-132-i*76;
        d.z=1;
        if(active) d.glass(0,y,638,69,19,{248,254,255,253},{182,226,251,250},white,1.6f);
        else d.glass(0,y,638,69,19,{87,115,148,86},{39,60,88,85},{179,216,245,94},1);
        d.z=2;
        const Ink accents[]={Ink{173,165,255,255},sky,Ink{124,219,245,255},mint,Ink{192,207,232,255}};
        d.glass(-280,y,46,46,15,{38,61,96,240},{14,34,62,238});
        d.z=3;
        if(item.icon==5 || item.icon==6)
            text(item.icon==5?"L":"R",-280,y,24,item.icon==5?rose:sky,true);
        else symbol(d,item.icon,-280,y,accents[item.icon]);
        const bool detail=!item.subtitle.empty();
        text(item.title,-239,y+(detail?12:0),detail?22:23,active?navy:white);
        if(detail) text(item.subtitle,-239,y-14,16,active?Ink{45,77,106,255}:soft);
        if(item.progress>=0) {
            d.box(109,y,95,4,active?Ink{135,177,201,255}:Ink{80,109,138,255});
            d.z=4;
            d.box(61.5f+47.5f*item.progress,y,95*item.progress,4,active?Ink{0,117,134,255}:mint);
        }
        if(active && item.enabled) {
            d.z=4;
            d.glass(239,y,115,39,19,{31,83,149,255},{24,49,103,255});
            text("A   "+item.action,239,y,18,white,true);
        } else if(item.enabled) {
            d.line(276,y+6,282,y,2.4f,soft);
            d.line(282,y,276,y-6,2.4f,soft);
        }
    }
    d.z=1;
    d.box(0,-top+59,606,1,{166,212,255,95});
    text("右摇杆上下选择",-303,-top+31,17,soft);
    text(menu.home?"A  确认":"B  返回",269,-top+31,17,white,true);
    if(menu.count>int(menu.rows.size()))
        text(std::to_string(menu.selected+1)+" / "+std::to_string(menu.count),0,-top+31,16,soft,true);
}
}
