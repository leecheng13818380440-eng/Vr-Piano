#pragma once
#include "PianoLeap.h"

// Original playback frames from the bundled FürElise extracts, not the raw
// dataset timeline. 'first' and 'last' are inclusive attack bounds.
// Hands use the same bits as MoonParts. Finger labels are contact estimates.
namespace recorded {
enum Source { Study105, Moon81, Chopin100 };
struct Lesson {
    const char *title,*goal;
    Source source;
    int hands,first,last;
};
inline constexpr Lesson list[]={
    {"右手三音","右手 1 2 3    中央 C 起",Study105,2,104,118},
    {"左手三音","左手 5 4 3    低音 C 起",Study105,1,56,70},
    {"右手回落","右手 3 2 1    向下走",Study105,2,431,447},
    {"两手同步","双手同向    相隔八度",Study105,3,55,70},
    {"右手分解和弦","右手 1 2 3    C E G",Study105,2,501,517},
    {"月光双音","左手先落    右手回答",Moon81,3,55,91},

    {"拇指穿越","右手中指后换拇指",Study105,2,104,140},
    {"一组音阶","右手上行一个八度",Study105,2,104,153},
    {"琶音换位","右手沿和弦连续上行",Study105,2,475,527},
    {"月光旋律","右手黑白键交替",Moon81,2,1279,1369},
    {"月光和声","双手和弦接单音",Moon81,3,1219,1353},
    {"琶音折返","双手到顶后一起回落",Study105,3,551,599},

    {"长琶音","右手跨三个八度",Study105,2,475,552},
    {"月光双声部","左手双音托住右手旋律",Moon81,3,1219,1436},
    {"和弦连接","左手八度配右手和弦",Study105,3,735,846},
    {"肖邦左手跳跃","先看手腕移向低音",Chopin100,1,59,146},
    {"肖邦双手衔接","双手错开与同时触键",Chopin100,3,29,99},
    {"肖邦综合乐句","双手跳进接连续和弦",Chopin100,3,59,166}
};
inline constexpr int count=int(std::size(list));
inline int tier(int i){return i/6;}
inline int firstRow(int t){return t*6;}
inline const char* sourceName(Source s){return s==Study105?"技巧 105":s==Moon81?"月光":"肖邦";}
inline int rate(int row){return list[row].source==Moon81?1:0;}
inline int offset(const Lesson& l){return std::max(0,l.first-4);}
inline bool extract(PianoLeap& clip,const PianoLeap& source,const Lesson& l){
    if(l.first<0 || l.last<l.first || l.last>=int(source.frames.size())) return false;
    int start=offset(l),end=std::min(int(source.frames.size()),l.last+6);
    clip.frames.assign(source.frames.begin()+start,source.frames.begin()+end);
    std::bitset<128> keep;
    bool found=false;
    for(int i=start;i<end;++i){
        auto& frame=clip.frames[i-start];
        keep&=frame.keys;
        frame.mask[0]=frame.mask[1]=0;
        for(int k=21;k<=108;++k){
            int digit=frame.finger[k];
            bool attack=frame.keys[k] && (!i || !source.frames[i-1].keys[k]);
            if(attack && i>=l.first && i<=l.last && digit && (l.hands&(1<<((digit-1)/5)))) {
                keep.set(k);
                found=true;
            }
            if(!keep[k]) frame.finger[k]=0;
            else if(digit) frame.mask[(digit-1)/5]|=1u<<((digit-1)%5);
        }
        frame.keys=keep;
    }
    clip.restart();
    return found;
}
}
