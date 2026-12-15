#pragma once
#include "PianoLeap.h"
#include "FingerDemo.h"
#include "StudyPath.h"
#include <string_view>

namespace coordination {
inline constexpr const char* studies[]={"音阶","琶音","和弦"};
inline constexpr const char* look[]={"注意拇指怎样穿过手掌","看手腕怎样带动换位","听两手怎样一起落键"};
// Equal subdivisions at 60 fps. 1..5 = C..G, a/b/c = thirds, d = fifth, e = triad.
struct Piece {const char *title,*goal; std::string_view left,right; int step;};
inline constexpr Piece pieces[]={
    {"双手轮答","左手先弹两音    右手接上","12..32..","..12..32",60},
    {"双手齐落","两手一起落键    松开再弹","1.2.3.1.","1.2.3.1.",60},
    {"左手保持","按住左手    右手换音","1.5.1.5.","12323212",60},
    {"反向五指","由内向外展开    再合拢","543212345","123454321",42},
    {"分解和弦伴奏","左手均匀分解    右手唱旋律","1353135313531353","5.4.3.2.3.5.1...",32},
    {"三度双音","右手成对落键    左手落强拍","1...5...1...5.1.","a.b.c.b.a.c.b.a.",25},
    {"柱式和弦","左手三和弦    右手连续行进","e...b...c...e...","1234543235432321",26},
    {"弱拍切分","左手稳住拍点    右手错开","1.5.1.5.1.5.1.5.","1..3.5.43..2.3.1",24},
    {"三对二","左手两下    右手三下","1..5..2..4..3..5..5..1..","1.2.3.2.3.4.3.4.5.3.2.1.",20},
    {"卡农模仿","右手先行    左手晚四格进入","....1235321243211351","1235321243211351....",28},
    {"双声部综合练习","分解伴奏接切分    和弦收束","15351535242415351.5.1.5.a.b.e...","3.4.5.3.2.4.3.1.1..3.5.4c.b.e...",24}
};
inline constexpr int count=sizeof(pieces)/sizeof(*pieces);
inline constexpr int advanced=5;
inline int total(int singles){return singles+study::extra+count;}
inline int row(int singles,int id){return singles+id+(id>=3?study::extra:0);}
inline int duetAt(int singles,int index){
    int i=index-singles;
    if(i>=3 && i<3+study::extra) return -1;
    return i<0 || index>=total(singles)?-1:i<3?i:i-study::extra;
}
inline int startRow(int singles,int tier){return tier==0?0:tier==1?singles:row(singles,advanced);}
inline int level(int singles,int index){return index<singles?0:index<startRow(singles,2)?1:2;}
inline int notes(char c){
    constexpr int chords[]={5,10,20,17,21};
    return c=='.'?0:c>='a' && c<='e'?chords[c-'a']:1<<(c-'1');
}
inline void build(PianoLeap& clip,int lesson) {
    const auto& piece=pieces[lesson];
    const int beat=piece.step,lead=60,n=int(piece.left.size());
    clip.frames.clear();
    clip.frames.resize(lead+n*beat+15);
    for(int h=0;h<2;h++) {
        auto line=h?piece.right:piece.left;
        for(int i=0;i<int(clip.frames.size());i++){
            auto& frame=clip.frames[i];
            auto* joints=frame.hand[h].data();
            FingerDemo demo;
            demo.side=h?1:2;
            demo.pose(joints,.0236f);
            for(int b=0;b<n;++b) {
                int t=i-lead-b*beat;
                int length=lesson==2 && !h?105:beat*2/3-1;
                int lift=std::min(8,beat/6),reach=std::min(13,beat/6+1);
                if(t< -reach || t>=length+lift) continue;
                int keys=notes(line[b]);
                for(int j=0;j<5;j++) if(keys&(1<<j)) {
                    constexpr int scale[]={0,2,4,5,7};
                    int note=48+12*h+scale[j],f=h?j+1:5-j;
                    demo.finger=f;
                    float u=std::min(1.f,std::min(float(t+reach)/reach,float(length+lift-t)/lift));
                    demo.press=u*u*(3-2*u);
                    FingerDemo::V pose[26];
                    demo.pose(pose,.0236f);
                    for(int k=5*f-3;k<=5*f;k++) joints[k]=pose[k];
                    if(t>=0 && t<length) {
                        frame.keys.set(note);
                        frame.finger[note]=5*h+f;
                        frame.mask[h]|=1u<<(f-1);
                    }
                }
            }
            if(!h) for(auto& v:frame.hand[h]) v.x-=3*.0236f;
        }
    }
    clip.restart();
    clip.rate=2;
}
}
