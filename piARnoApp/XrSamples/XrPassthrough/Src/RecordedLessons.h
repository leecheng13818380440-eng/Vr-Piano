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
    int hands,first,last,slot; // Stable v1.61 score index, independent of teaching order.
};
inline constexpr Lesson list[]={
    {"右手听上行","听唱 C D E 再用 1 2 3",Study105,2,55,70,18},
    {"左手回应","低八度 C 起 用 5 4 3",Study105,1,56,70,1},
    {"双手同起","听成三拍 每拍两手一起",Study105,3,55,70,3},
    {"原路返回","从 E 回到 C 轻唱下行",Study105,2,431,447,2},
    {"换高八度","在中央 C 重现前三音",Study105,2,104,118,0},
    {"听辨跳进","同一位置 改弹 C E G",Study105,2,501,517,4},
    {"拇指接高音","看 G 到高音 C 的移动",Study105,2,475,501,19},
    {"高八度模仿","听唱后移高八度再弹",Study105,2,501,527,20},
    {"音阶换指","中指弹 E 拇指准备 F",Study105,2,104,140,6},
    {"连到高音","听换指前后是否均匀",Study105,2,104,153,7},
    {"连续换位","每次到 G 提前看下个 C",Study105,2,475,527,8},
    {"长琶音","听三次上行 保持连贯",Study105,2,475,552,12},
    {"月光问答","先听两组双音 左问右答",Moon81,3,55,91,5},
    {"月光低声部","单听左手两组双音",Moon81,1,1219,1353,21},
    {"月光高声部","先唱旋律 再弹右手",Moon81,2,1219,1353,22},
    {"月光合手","听左手第二次进入",Moon81,3,1219,1353,10},
    {"旋律接续","唱出最高音后的回落",Moon81,2,1279,1369,9},
    {"月光双声部","轻弹左手 听清右手",Moon81,3,1219,1436,13},
    {"琶音折返","听顶音 再一起转向",Study105,3,551,599,11},
    {"和弦连接","先找共同音 再换和弦",Study105,3,735,846,14},
    {"肖邦左手","先看落点 再移动手腕",Chopin100,1,59,146,15},
    {"肖邦右手","听高声部的和弦变化",Chopin100,2,29,99,23},
    {"肖邦合手","分辨齐奏和交替落键",Chopin100,3,29,99,16},
    {"肖邦乐句","先默唱 再连起整句",Chopin100,3,59,166,17},
};
inline constexpr int count=int(std::size(list));
inline int tier(int i){return i/8;}
inline int firstRow(int t){return t*8;}
inline int slot(int row,bool recall=false){return list[row].slot+(recall?count:0);}
template<class Scores> int suggest(const Scores& best,int base){
    // Revisit the weakest phrase within this unit before adding a new skill.
    for(int start=0;start<count;start+=4){
        for(int i=start;i<start+4;i++) if(best[base+slot(i)]<0) return i;
        int weak=-1;
        for(int i=start;i<start+4;i++)
            if(best[base+slot(i,true)]<80 && (weak<0 || best[base+slot(i,true)]<best[base+slot(weak,true)])) weak=i;
        if(weak>=0) return weak;
    }
    return 0;
}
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
