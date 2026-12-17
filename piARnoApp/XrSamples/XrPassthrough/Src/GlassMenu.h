#pragma once
#include "PerformanceScore.h"
#include "PracticeReview.h"
#include "WorkActions.h"
#include <string>

namespace scoreview {
struct MenuRow {
    std::string title,subtitle,action;
    int icon=0;
    bool enabled=true;
    float progress=-1;
    int cover=0;
    bool record=false;
    bool operator==(const MenuRow& v) const {
        return title==v.title && subtitle==v.subtitle && action==v.action &&
            icon==v.icon && enabled==v.enabled && progress==v.progress &&
            cover==v.cover && record==v.record;
    }
};
struct MenuView {
    std::string title,status;
    std::vector<MenuRow> rows;
    int first=0,count=0,selected=0;
    bool home=false,connected=false,library=false;
    int tier=-1, errorCount=-1; // nonnegative on the three hand choices
    std::string switchTo;
    std::string lessonTag;
    float shift=0;
    bool scrolling=false;
    bool operator==(const MenuView& v) const {
        return errorCount==v.errorCount && first==v.first && count==v.count && selected==v.selected &&
            switchTo==v.switchTo && tier==v.tier && shift==v.shift && scrolling==v.scrolling && home==v.home && library==v.library && connected==v.connected &&
            title==v.title && status==v.status && lessonTag==v.lessonTag && rows==v.rows;
    }
};
struct Caption {
    std::string text;
    float x,y,size;
    Ink ink;
    bool centered;
};

// Miniature seen from the bench. A cross marks the actual outside corner.
inline void cornerDiagram(Drawing& d,int step,bool finger=false,int lit=-1) {
    constexpr Ink yellow{255,207,54,255},cyan{87,232,255,255},ink{13,26,48,255};
    constexpr float x=79,y=-13,pitch=5;
    d.z=2;
    d.card(x+107.5f,y+5,232,88,14,{11,28,51,246});
    d.z=3;
    for(int i=0;i<43;i++) {
        d.box(x+(i+.5f)*pitch,y+24,4.4f,48,
            (step==1 && i==0) || (step==2 && i==42) || (step==3 && i==lit)?yellow:
            (step>=2 && i==0) || (step==3 && i==42)?cyan:Ink{228,238,252,255});
    }
    d.z=4;
    for(int i=1;i<43;++i) if(i%7!=1 && i%7!=5)
        d.box(x+i*pitch,y+33,3.2f,30,ink);
    if(step>=2) d.oval(x,y,5,5,cyan);
    if(step==3) {
        d.oval(x+215,y,5,5,cyan);
        d.box(x+107.5f,y,215,2,cyan);
        if(lit>=0) d.oval(x+(lit+.5f)*pitch,y-7,6,6,yellow);
        return;
    }
    const float at=step==1?x+(finger?2.5f:0):x+215-(finger?2.5f:0);
    d.oval(at,y,10,10,ink);
    d.z=5;
    d.box(at,y,15,3,yellow);
    d.box(at,y,3,15,yellow);
    d.line(at,y-30,at,y-14,3,yellow);
    d.line(at-6,y-20,at,y-14,3,yellow);
    d.line(at+6,y-20,at,y-14,3,yellow);
}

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

// Original nocturne, in panel millimetres. All layers share the menu draw call.
inline void nocturne(Drawing& d) {
    d.z=1.4f;
    for(int i=0;i<39;++i) {
        float x=-52+(i*127)%338,y=55+(i*31)%106;
        const float r=i%4?.82f:1.55f;
        d.oval(x,y,r,r,{216,238,255,uint8_t(110+i%6*25)});
    }
    for(int j=0;j<3;++j) {
        float x=52+j*102,y=j==1?150:119;
        d.box(x,y,8,1,paper);
        d.box(x,y,1,9,paper);
    }
    d.z=1.6f;
    auto disc=[&](float radius,Ink center,Ink rim) {
        const int start=int(d.vertices.size()/3);
        d.point(173,97,center);
        for(int i=0;i<=48;++i) {
            float a=i*.130899694f;
            d.point(173+radius*std::cos(a),97+radius*std::sin(a),rim);
            if(i) for(int k:{start,start+i,start+i+1}) d.indices.push_back(uint16_t(k));
        }
    };
    disc(79,{172,229,255,177},{132,201,255,0});
    d.z=1.8f;
    disc(39,{255,255,255,255},{205,241,255,255});
    d.z=2;
    // Layered wave ribbons at dusk.
    for(int j=0;j<3;++j) {
        const Ink tones[]={{170,183,255,172},{103,149,243,229},{36,78,151,237}};
        const int start=int(d.vertices.size()/3);
        for(int i=0;i<=64;++i) {
            float t=i/64.f,x=-98+409*t;
            float y=31+15*std::sin(t*8+j)+11*std::sin(t*14+1.8f*j)-j*14+22*t;
            Ink ink=tones[j];
            ink[3]=uint8_t(ink[3]*std::min(1.f,t*3));
            d.point(x,y,ink);
            d.point(x,-21,{40,89,183,0});
            if(i) {
                int l=start+2*i;
                for(int k:{l-2,l-1,l,l,l-1,l+1}) d.indices.push_back(uint16_t(k));
            }
        }
        d.z+=.22f;
    }
    for(int i=0;i<10;++i) {
        float x=173+std::sin(i*4.f)*i*2;
        d.box(x,35-5*i,(12-i)*3+(i%3)*9,1.6f,{200,247,255,uint8_t(202-i*13)});
    }
}

inline void dashboard(Drawing& d,std::vector<Caption>& labels,const MenuView& menu) {
    const auto& hero=menu.rows[0];
    const bool selected=menu.selected==0, resume=hero.progress>=0;
    constexpr Ink white{249,253,255,255},ice{198,224,255,255},navy{15,37,68,255};
    const auto text=[&](std::string s,float x,float y,float size,Ink ink,bool center=false){
        labels.push_back({s,x,y,size,ink,center});
    };
    d.z=1;
    d.glass(0,73,640,222,32,{52,53,122,224},{13,33,80,235},
            selected?white:Ink{149,175,246,145},selected?3.2f:1.3f);
    nocturne(d);
    text(!menu.lessonTag.empty()?menu.lessonTag:resume?"继续练习":"真人示范",-282,143,17,mint);
    text(hero.title,-283,99,menu.lessonTag.empty()?40:27,white);
    text(hero.subtitle,-282,56,18,ice);
    d.z=3;
    if(resume) {
        const float p=std::clamp(hero.progress,0.f,1.f);
        d.card(-39,5,172,6,3,{105,126,172,211});
        d.z=3.2f;
        d.card(-125+86*p,5,172*p,6,3,mint);
        d.z=3.4f;
        d.oval(-125+172*p,5,5,5,white);
        text(std::to_string(int(p*100))+"%",76,5,16,ice,true);
    }
    if(hero.enabled) {
        d.glass(-220,5,128,43,21,selected?white:Ink{103,137,198,153},
                selected?ice:Ink{55,85,150,164},white,1.4f);
        text((selected?"A   ":"")+hero.action,-220,5,19,selected?navy:white,true);
    }
    const Ink colors[]={mint,{93,220,255,255},{193,161,255,255},mint,{255,193,134,255}};
    for(int i=1;i<=4;++i) {
        const auto& item=menu.rows[i];
        bool on=menu.selected==i;
        float x=(i-2.5f)*163,y=on?-126:-131;
        d.z=1;
        d.glass(x,y,151,144,27,on?white:Ink{104,130,167,129},
                on?Ink{185,221,255,249}:Ink{36,55,89,148},on?white:ice,on?2.5f:1.4f);
        d.z=2;
        d.glass(x,y+31,51,51,18,{43,65,104,225},{17,33,66,242},colors[i],1);
        d.z=3;
        symbol(d,item.icon,x,y+31,colors[i]);
        text(item.title,x,y-14,21,on?navy:white,true);
        const char* desc[]={"","按课学习","示范与跟弹","MIDI 导入","校准与成绩"};
        text(on?"A   "+item.action:std::string(desc[i]),x,y-46,16,on?navy:ice,true);
    }
}

inline const char* layerName(int i) {
    return i==0?"虚拟琴键":i==1?"示范手":i==2?"透明手套":"音块亮度";
}
inline void layerSurface(Drawing& d,std::vector<Caption>& labels,int selected,
                         std::array<int,4> values,int part,bool preview,int completed,int total,
                         int percent,bool staff,const practice::Review& stats={},const std::string& course={},int wrongFingers=0) {
    labels.clear();
    d.clear();
    constexpr Ink white{245,250,255,255},soft{198,218,241,255},navy{16,34,62,255};
    auto text=[&](std::string s,float x,float y,float size,Ink c,bool center=true) {
        labels.push_back({s,x,y,size,c,center});
    };
    d.slate(780,398,38);
    d.z=1;
    d.glass(0,240,766,66,29,{41,73,110,224},{16,30,58,230},soft,1.5f);
    text(stats.score(),-307,240,23,mint);
    text("首次通过 "+std::to_string(stats.clean)+" / "+std::to_string(stats.groups)+
         " 组     错键 "+std::to_string(stats.wrong)+" 次     "+
         (course.empty() || part==0?"和弦重试 "+std::to_string(stats.chords):"错指 "+std::to_string(wrongFingers))+" 次",
         57,254,17,white);
    text(stats.wrong?"常错音    "+stats.frequent():"按首次通过的组数评分",57,226,16,soft);
    d.z=1;
    symbol(d,0,-337,152,{187,191,255,255});
    if(!course.empty()) text(course,-306,153,18,white,false);
    else text("月光",-306,153,29,white,false);
    if(course.empty()) text(preview?"切换预览":"已暂停",-176,152,17,preview?gold:mint);
    float progress=std::clamp(float(completed)/std::max(1,total),0.f,1.f);
    d.card(87,153,216,6,3,navy);
    d.z=2;
    if(progress>0) d.card(-21+108*progress,153,216*progress,6,3,preview?gold:mint);
    text(std::to_string(completed)+" / "+std::to_string(total)+" 组",282,153,18,white);
    d.z=1;
    d.glass(-129,90,460,56,26,{27,48,78,213},{13,31,58,192},soft,1);
    if(!course.empty()) {
        text(part==0?"双手练习    已暂停":part==1?"左手练习    已暂停":"右手练习    已暂停",-129,90,21,mint);
        text("点下方继续",236,90,17,soft);
    } else {
        for(int i=0;i<3;++i) {
            int mode=i==0?1:i==1?0:2;
            float x=-279+150*i;
            if(mode==part) {
                d.z=2;
                d.glass(x,90,148,46,23,white,preview?gold:Ink{164,217,252,255},white,1.6f);
            }
            text(i==0?"左手":i==1?"双手":"右手",x,90,21,mode==part?navy:white);
        }
        text("点按选择手别",236,100,17,soft);
        text(preview?"按 A 从第 "+std::to_string(completed+1)+" 组开始":"各自保存进度",236,76,16,preview?gold:mint);
    }
    for(int i=0;i<4;++i) {
        bool on=i==selected;
        float y=18-i*43.f;
        const Ink colors[]={sky,{196,175,255,255},mint,gold};
        Ink ink=colors[i];
        d.z=1;
        if(on) d.glass(-129,y,460,40,19,{102,155,211,178},{48,83,144,171},ink,1.8f);
        d.z=2;
        d.oval(-335,y,4,4,ink);
        text(layerName(i),-313,y,18,on?white:soft,false);
        float n=209*std::clamp(values[i],0,100)/100.f;
        d.card(-95.5f,y,209,6,3,navy);
        d.z=3;
        d.card(-200+n/2,y,n,6,3,ink);
        d.z=4;
        d.oval(-200+n,y,on?9:5,on?9:5,white);
        text(std::to_string(values[i])+"%",57,y,17,on?white:soft);
    }
    d.z=1;
    d.glass(239,-39,238,164,23,{37,60,100,168},{23,36,75,149},soft,1);
    text("练习速度",145,16,17,white,false);
    text(std::to_string(percent)+"%",305,16,18,mint);
    d.z=2;
    d.card(239,-23,190,7,3,navy);
    const float knob=144+190*std::clamp((percent-20)/80.f,0.f,1.f);
    d.z=3;
    if(knob>144)d.card((144+knob)/2,-23,knob-144,7,3,mint);
    d.z=4;
    d.oval(knob,-23,12,12,white);
    d.z=2;
    d.box(239,-56,191,1,{169,205,247,100});
    text("X   五线谱",145,-87,17,white,false);
    d.card(305,-87,56,28,14,staff?mint:Ink{100,124,155,255});
    d.z=3;
    d.oval(staff?318:292,-87,11,11,white);
    text("食指拖动调节速度和浓淡",-350,-162,15,soft,false);
    text(preview?"B  取消":"B  返回",157,-162,17,white);
    d.glass(284,-162,144,41,20,white,preview?gold:mint,white,1);
    text(preview?"A  切换跟弹":"A  继续",284,-162,18,navy);
}

// Small, self-contained vector covers. No external textures or song files.
inline void album(Drawing& d,float x,float y,int id) {
    constexpr Ink tones[]={{72,88,191,255},{116,66,154,255},{36,109,180,255},
        {214,87,47,255},{24,148,151,255},{143,79,188,255}};
    constexpr Ink white{241,250,255,255},sun{255,207,111,255};
    d.z=1;
    d.glass(x,y,250,239,26,tones[id],{14,24,58,255},white,2);
    d.z=2;
    for(int i=0;i<29;++i) {
        const float r=i%5?.9f:1.7f;
        d.oval(x-106+(i*97)%211,y-94+(i*53)%189,r,r,{247,251,255,146});
    }
    if(id==0) {
        d.oval(x+29,y+32,62,62,{175,219,255,33});
        d.oval(x+29,y+32,46,46,{175,219,255,55});
        d.oval(x+29,y+32,33,33,white);
        for(int i=0;i<9;i++) d.box(x+29+6*std::sin(float(i)*3.7f),y-22-8*i,59-5*i,2,{201,238,255,186});
        for(int j=0;j<4;j++) for(int i=-28;i<28;i++) {
            auto wave=[&](int k){return y-21-j*13+11*std::sin(k*.15f+j*.54f);};
            d.line(x+4*i,wave(i),x+4*i+4,wave(i+1),2,{151,207,255,142});
        }
    } else if(id==1 || id==4) {
        for(int i=-4;i<=4;i++) {
            float h=id==4?110-std::abs(i)*13:90-13*i;
            d.card(x+21*i,y,17,h,8,i==0?sun:white);
        }
        if(id==4) for(int i:{-3,-2,0,1,2}) d.card(x+21*i+10,y+22,9,42,4,dark);
    } else if(id==2) {
        for(int j=-1;j<=1;j++) {
            float a=x+j*68,b=y+(j==0?18:-25),radius=j==0?60:24;
            for(int i=0;i<10;i++) {
                float angle=i*.6283185f;
                auto pt=[&](float t,float size){d.point(a+std::sin(t)*size,b+std::cos(t)*size,sun);};
                int n=int(d.vertices.size()/3);
                pt(0,0);pt(angle+.6283185f,i%2?radius:radius*.47f);pt(angle,i%2?radius*.47f:radius);
                for(int k:{n,n+1,n+2}) d.indices.push_back(uint16_t(k));
            }
        }
    } else if(id==3) {
        for(int j:{-1,1}) {
            float a=x+51*j,b=y-j*16;
            for(int k:{-1,1}) d.oval(a+32*k,b+32,16,16,sun);
            d.oval(a,b,48,44,sun);
            for(int k:{-1,1}) d.oval(a+17*k,b+1,4,6,dark);
            for(int k=-1;k<=1;k++) d.card(a+k*10,b+33,5,17,2,dark);
            d.oval(a,b-14,13,9,white); d.oval(a,b-10,6,4,dark);
        }
    } else {
        for(int j=-1;j<=1;j++) {
            float a=x+j*63,b=y+j*45;
            d.oval(a,b,16,24,white,-.4f);
            for(int i=0;i<4;i++) d.oval(a-17+i*10,b+26-i*i*.65f,5,6,white);
        }
    }
}

inline void librarySurface(Drawing& d,std::vector<Caption>& labels,const MenuView& menu) {
    constexpr Ink white{247,251,255,255},soft{197,218,242,255},navy{15,38,69,255};
    auto text=[&](std::string s,float x,float y,float size,Ink c,bool center=true) {
        labels.push_back({s,x,y,size,c,center});
    };
    const auto& item=menu.rows[menu.selected-menu.first];
    d.slate(790,534,37);
    d.z=1;
    symbol(d,1,-343,219,mint);
    text(menu.title,-312,220,30,white,false);
    if(menu.tier>=0) {
        constexpr const char* levels[]={"初级","中级","高级"};
        for(int i=0;i<3;++i){
            float x=-102.f+i*108;
            d.card(x,219,99,54,18,menu.tier==i?mint:navy);
            text(levels[i],x,219,22,menu.tier==i?navy:white);
        }
    } else text(std::to_string(menu.selected+1)+" / "+std::to_string(menu.count),52,218,17,soft);
    d.oval(223,219,5,5,menu.connected?mint:gold);
    text(menu.status,294,219,17,white);
    album(d,-235,56,item.cover);
    text(item.title,-235,-97,18,white);
    if(item.progress>=0) {
        d.z=3;
        d.card(-235,-133,234,6,3,navy);
        d.z=4;
        d.card(-352+117*item.progress,-133,234*item.progress,6,3,mint);
    }
    if(menu.errorCount>=0){
        const bool saved=item.progress>0;
        const char* actions[]={saved?"A  继续练习":"继续练习",saved?"X  从头开始":"A  从头开始","Y  错段复习"};
        for(int j=0;j<3;++j){
            bool enabled=workui::enabled(j,saved,menu.errorCount);
            bool primary=j==(saved?workui::Continue:workui::Restart);
            d.z=3;
            d.glass(workui::x(j),workui::y,workui::width,workui::height,17,
                primary?white:enabled?Ink{55,104,142,255}:Ink{31,56,81,210},
                primary?Ink{153,222,255,255}:navy,primary?white:Ink{141,194,227,112},1.4f);
            text(actions[j],workui::x(j),workui::y,17,primary?navy:enabled?white:Ink{137,157,176,255});
        }
        text(menu.errorCount?"已记录 "+std::to_string(menu.errorCount)+" 处错音":"暂无错音记录",-235,-174,16,menu.errorCount?mint:soft);
    } else if(item.enabled) {
        d.z=4;
        d.glass(-235,-175,221,43,21,white,{157,222,251,255},white,1.4f);
        text("A   "+item.action,-235,-175,19,navy);
    }
    for(size_t i=0;i<menu.rows.size();i++) {
        auto& row=menu.rows[i];
        const bool on=!menu.scrolling && menu.first+int(i)==menu.selected;
        const float y=workui::rowY(int(menu.rows.size()),int(i))+menu.shift;
        const float fade=std::clamp((194.f-std::abs(y+10))/38.f,0.f,1.f);
        if(fade<=0) continue;
        const size_t start=d.colors.size(),labelStart=labels.size();
        d.z=1;
        if(menu.scrolling) {
            // Continuous focus across row boundaries, without a flashing white selection.
            const float weight=std::max(0.f,1.f-std::abs(y+10)/78.f);
            d.card(141,y,448,70,20,{34,uint8_t(65+48*weight),uint8_t(102+46*weight),214});
            d.card(-72,y,4,32,2,{64,239,229,uint8_t(245*weight)});
        } else d.glass(141,y,448,70,20,on?white:Ink{107,139,178,93},
            on?Ink{182,225,255,255}:Ink{25,46,82,130},on?white:Ink{188,213,247,99},1.5f);
        text(row.title,-56,y+12,21,on?navy:white,false);
        text(row.subtitle,-56,y-15,16,on?Ink{38,74,113,255}:soft,false);
        if(row.progress>=0)
            text(std::to_string(int(row.progress*100))+"%",312,y,18,on?navy:mint);
        else if(row.record) text("记录",315,y,15,on?navy:mint);
        if(fade<1) {
            for(size_t j=start+3;j<d.colors.size();j+=4) d.colors[j]=uint8_t(d.colors[j]*fade);
            for(size_t j=labelStart;j<labels.size();++j) labels[j].ink[3]=uint8_t(labels[j].ink[3]*fade);
        }
    }
    d.z=1;
    if(menu.count>int(menu.rows.size())) {
        const float h=376.f*menu.rows.size()/menu.count;
        const float t=std::clamp((menu.first+menu.shift/78)/(menu.count-menu.rows.size()),0.f,1.f);
        d.card(378,-10,5,376,2,{180,210,248,65});
        d.z=2;
        d.card(378,178-h*.5f-t*(376-h),5,h,2,mint);
    }
    d.box(0,-211,708,1,{205,228,255,106});
    if(!menu.switchTo.empty()) {
        d.card(-235,-238,221,45,15,navy);
        text(menu.switchTo,-235,-238,18,mint);
    } else text(menu.errorCount>=0?"先选跟弹方式    再选练习":"上下滑动    捏边移动",-352,-238,15,soft,false);
    if(item.record) text("查看上次记录",0,-238,17,mint);
    text("B  返回",309,-238,17,white);
}

inline void menuSurface(Drawing& d,std::vector<Caption>& labels,const MenuView& menu) {
    d.clear();
    labels.clear();
    constexpr Ink white{248,252,255,255},soft{195,216,237,255},navy{14,40,66,255};
    if(menu.library && menu.selected>=menu.first && menu.selected-menu.first<int(menu.rows.size())) {
        librarySurface(d,labels,menu);
        return;
    }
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
    if(menu.home && menu.rows.size()==5) {
        dashboard(d,labels,menu);
        text("轻点选择    捏住边框移动    双手捏合缩放",-303,-240,15,soft);
        text("A  确认",265,-240,17,white,true);
        return;
    }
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
            text(std::to_string(int(item.progress*100))+"%",109,y+11,16,active?navy:soft,true);
            d.card(109,y-10,95,5,2,active?Ink{135,177,201,255}:Ink{80,109,138,255});
            d.z=4;
            d.card(61.5f+47.5f*item.progress,y-10,95*item.progress,5,2,active?Ink{0,117,134,255}:mint);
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
    text("轻点选择",-303,-top+31,17,soft);
    text(menu.home?"A  确认":"B  返回",269,-top+31,17,white,true);
    if(menu.count>int(menu.rows.size()))
        text(std::to_string(menu.selected+1)+" / "+std::to_string(menu.count),0,-top+31,16,soft,true);
}

// Pointer motion and the panel's world transform never invalidate the artwork.
struct MenuCache {
    bool valid=false;
    MenuView last;
    std::vector<Caption> labels;
    bool update(const MenuView& view,Drawing& scratch) {
        if(valid && view==last) return false;
        last=view;valid=true;
        menuSurface(scratch,labels,last);
        return true;
    }
};
}
