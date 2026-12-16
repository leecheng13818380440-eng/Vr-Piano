#pragma once
#include "MoonPractice.h"

// Original playback frames from the bundled FürElise extracts, not the raw
// dataset timeline. 'first' and 'last' are inclusive attack bounds.
// Hands use the same bits as MoonParts. Finger labels are contact estimates.
namespace recorded {
enum Source { Study105, Moon81, Chopin100, Hanon=5, Scale=6, Czerny=7, Schumann=8, Bach=9 };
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
    {"哈农右手回转","右手 C E D E C 先唱后弹",Hanon,2,22,50,24},
    {"哈农左手回转","左手 5 3 4 3 5",Hanon,1,22,50,25},
    {"哈农双手回转","看两手中指一起落下",Hanon,3,22,50,26},
    {"哈农右手延伸","回到 C 后 食指接 E",Hanon,2,22,78,27},
    {"换高八度","在中央 C 重现前三音",Study105,2,104,118,0},
    {"听辨跳进","同一位置 改弹 C E G",Study105,2,501,517,4},
    {"拇指接高音","看 G 到高音 C 的移动",Study105,2,475,501,19},
    {"高八度模仿","听唱后移高八度再弹",Study105,2,501,527,20},
    {"音阶换指","中指弹 E 拇指准备 F",Study105,2,104,140,6},
    {"连到高音","听换指前后是否均匀",Study105,2,104,153,7},
    {"连续换位","每次到 G 提前看下个 C",Study105,2,475,527,8},
    {"长琶音","听三次上行 保持连贯",Study105,2,475,552,12},
    {"右手黑键换指","B 起 两个黑键后拇指弹 E",Scale,2,15,171,28},
    {"左手黑键换指","左手 4 3 2 1 接 3",Scale,1,17,172,29},
    {"双手黑键上行","两手拇指同时落在 E",Scale,3,15,172,30},
    {"双手黑键回程","从升 F 回到 B",Scale,3,394,536,31},
    {"右手从高音下行","从 B 下行 小指起 拇指落在 E",Scale,2,285,432,56},
    {"左手拇指起步","从 B 下行 依次用 1 2 3 4 1",Scale,1,285,432,57},
    {"双手下行五音","从高音 B 到 E 两手拇指同落",Scale,3,285,432,58},
    {"双手下行八度","到 E 接上回程 弹到低音 B",Scale,3,285,536,59},
    {"右手跳进再上行","食指弹 E 中指接 F",Hanon,2,50,80,60},
    {"左手跳进再上行","小指从 C 起 无名指落在 E",Hanon,1,50,80,61},
    {"双手同步跳进","两手一起跳到 E 再弹 F G A",Hanon,3,50,80,62},
    {"回转接跳进","回到 C 再跳到 E 时换指",Hanon,3,22,80,63},
    {"右手找到顶音","右手 C6 起 到小指停住",Study105,2,552,575,38},
    {"右手折返","右手小指到顶 原路返回",Study105,2,552,598,39},
    {"左手折返","左手低八度 同一走向",Study105,1,551,599,40},
    {"琶音折返","听顶音 再一起转向",Study105,3,551,599,11},
    {"左手八度移动","只练左手 先向右再向左",Study105,1,735,846,41},
    {"右手和弦两步","小指留在 C 其他指换键",Study105,2,735,769,42},
    {"右手和弦四步","慢看第三组的四个音",Study105,2,735,846,43},
    {"和弦连接","先找共同音 再换和弦",Study105,3,735,846,14},
    {"右手四音上行","中央 C 起 小指到高音 C",Czerny,2,16,35,32},
    {"小指换拇指","小指落下后 拇指回到 E",Czerny,2,16,61,33},
    {"左手和弦起步","左手和弦与右手首音一起",Czerny,3,16,61,34},
    {"右手八度跳进","B 回到 G 再跳到高音 G",Schumann,2,16,131,44},
    {"左手双音接单音","先同时弹 G 和 B 再接 D",Schumann,1,16,131,45},
    {"双手轮流接音","一起开始 左手接 D 右手接 G",Schumann,3,16,131,46},
    {"旋律接下一句","高音 G 到升 F 听左手换位",Schumann,3,16,205,47},
    {"左手上行五音","G D G 再接降 B 和 C",Bach,1,17,100,48},
    {"右手邻音回转","降 B 到 A 再回降 B",Bach,2,17,100,49},
    {"双手对齐首音","左手上行 右手多弹两音",Bach,3,17,100,50},
    {"双手接到降 E","左手到 D 两手再一起落键",Bach,3,17,139,51},
    {"左手六音下行","F 降 E D C 降 B A",Bach,1,151,200,52},
    {"右手两音回应","先弹降 E 再回到 C",Bach,2,151,200,53},
    {"双手错开进入","左手先弹三音 右手再进",Bach,3,151,200,54},
    {"双手交替收尾","左手接上 C 右手跳到 D",Bach,3,151,251,55},
    {"低音跳到黑键","左小指弹 E3 再移向升 C4",Chopin100,1,59,80,35},
    {"左手连续跳进","先看落点 再移动手腕",Chopin100,1,59,146,15},
    {"右手和弦旋律","听高声部的和弦变化",Chopin100,2,29,99,23},
    {"双手齐奏与交替","分辨齐奏和交替落键",Chopin100,3,29,99,16},
    {"连起完整乐句","先默唱 再连起整句",Chopin100,3,59,166,17},
};
// Preserve all previous guided and recall scores, including retired Moon clips.
inline constexpr int scoreCount=128;
inline constexpr int count=int(std::size(list));
inline int tier(int i){return i<12?0:i<28?1:2;}
inline int firstRow(int t){return t==0?0:t==1?12:t==2?28:count;}
// Existing files store 24 guided scores followed by 24 recall scores.
inline int slot(int row,bool recall=false){
    int id=list[row].slot;
    return id<24?id+(recall?24:0):48+(id-24)*2+int(recall);
}
// A prerequisite always points to a shorter version or the first hand
// of this same phrase. Rows are zero-based, unlike the displayed numbers.
inline int bridge(int i){
    switch(i){
        case 2:return 0;
        case 6:case 7:return 4;
        case 13:return 12;
        case 15:return 14;
        case 18:case 19:return 16;
        case 22:return 20;
        case 23:return 22;
        case 26:return 24;
        case 27:return 26;
        case 29:return 28;
        case 31:return 29;
        case 34:return 33;
        case 35:return 32;
        case 37:case 38:return 36;
        case 41:return 39;
        case 42:return 41;
        case 45:return 43;
        case 46:return 45;
        case 49:return 47;
        case 50:return 49;
        case 52:return 51;
        case 54:return 52;
        case 55:return 54;
        default:return -1;
    }
}
inline int asset(Source s){return s>=Hanon?int(s):0;}
inline int recordingId(Source s){
    constexpr int ids[]={105,81,100,0,0,106,23,107,109,137};
    return ids[int(s)];
}
// Keep review groups aligned with the musical phrase.
inline int unitEnd(int i){
    if(i<36)return (i/4+1)*4;
    if(i<39)return 39;
    if(i<51)return 43+(i-39)/4*4;
    return count;
}
inline const char* unit(int i){
    return i<24?"音阶下行":i<28?"哈农跳进":i<32?"琶音折返":i<36?"和弦换位":i<39?"车尔尼接力":
        i<43?"舒曼旋律":i<47?"巴赫上行":i<51?"巴赫交替":"肖邦跳进";
}
template<class Scores> int suggest(const Scores& best,int base){
    // Revisit the weakest phrase within this unit before adding a new skill.
    for(int start=0;start<count;start=unitEnd(start)){
        for(int i=start;i<unitEnd(start);i++) if(best[base+slot(i)]<0) return i;
        int weak=-1;
        for(int i=start;i<unitEnd(start);i++)
            if(best[base+slot(i,true)]<80 && (weak<0 || best[base+slot(i,true)]<best[base+slot(weak,true)])) weak=i;
        if(weak>=0) return weak;
    }
    return 0;
}
inline const char* sourceName(Source s){return s==Schumann?"舒曼":s==Bach?"巴赫":s==Hanon?"哈农":s==Scale?"音阶":s==Czerny?"车尔尼":s==Study105?"技巧 105":s==Moon81?"月光":"肖邦";}
inline int rate(int row){return list[row].source==Moon81 || list[row].source==Scale?1:0;}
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

// Each phrase keeps the source recording and hand filter of the selected lesson.
// Start with its original motif, then answer it, connect it and revisit it.
struct Session {
    std::vector<int> frames,groups,sourceFrames;
    int phrase(int index,bool demo) const {
        const auto& starts=demo?frames:groups;
        return std::max(0,int(std::upper_bound(starts.begin(),starts.end(),index)-starts.begin())-1);
    }
    int jump(int index,bool demo,int direction) const {
        const auto& starts=demo?frames:groups;
        int n=phrase(index,demo);
        if(direction>0) n=std::min(n+1,int(starts.size())-1);
        else if(index==starts[n] && n>0) --n;
        return starts[n];
    }
    double sourceTime(double t) const {
        int i=std::clamp(int(t),0,int(sourceFrames.size())-1);
        return sourceFrames[i]+(i+1<int(sourceFrames.size()) && sourceFrames[i+1]==sourceFrames[i]+1?t-i:0.);
    }
    bool build(PianoLeap& out,const PianoLeap& source,int row) {
        // Related phrases, indexed by zero-based lesson. Reuse timing only,
        // never copy the other lesson's hand selection or score slot.
        constexpr int answer[]={
            3,3,3,0, 24,25,26,4, 0,11,9,10, 8,12,10,14,
            19,19,19,18, 19,19,19,22, 4,5,6,26,
            29,28,28,28, 33,34,33,33, 37,36,36,
            42,42,42,41, 46,46,46,45, 50,50,50,49, 52,51,54,53,54};
        static_assert(std::size(answer)==count);
        *this={};out.frames.clear();
        const auto& seed=list[row];
        int total=0;
        for(int pass=0;total<18 || pass<2;++pass) {
            auto l=seed;
            if(pass%2) {
                auto& reply=list[answer[row]];
                if(reply.source!=seed.source)return false;
                l.first=reply.first;l.last=reply.last;
                // Include the slightly staggered left-hand onset.
                if(row==1 || row==2)l.first=430;
                if(row==30)l.first=551;
                if(row==32){l.first=770;l.last=846;}
            }
            PianoLeap part;
            if(!extract(part,source,l))return false;
            MoonPractice check;
            check.start(part);
            if(!check.count()) return false;
            frames.push_back(int(out.frames.size()));
            groups.push_back(total);
            total+=int(check.count());
            for(int i=0;i<int(part.frames.size());++i) {
                out.frames.push_back(part.frames[i]);
                sourceFrames.push_back(offset(l)+i);
            }
            // Explicit release prevents tied keys carrying over the splice.
            auto rest=part.frames.back();
            rest.keys.reset();rest.finger.fill(0);rest.mask[0]=rest.mask[1]=0;
            out.frames.insert(out.frames.end(),8,rest);
            sourceFrames.insert(sourceFrames.end(),8,offset(l)+int(part.frames.size())-1);
        }
        out.restart();
        return true;
    }
};
}
