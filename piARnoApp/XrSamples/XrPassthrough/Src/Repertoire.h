#pragma once
#include "MoonPractice.h"
#include "Silence.h"

namespace repertoire {
struct Work {
    int id;
    const char *title, *detail;
    int frames, attacks;
};
inline constexpr Work list[]={
    {81,"月光","德彪西    旋律与和声",16309,1475},
    {57,"A 大调前奏曲","肖邦    Op.28 No.7    和弦",3463,166},
    {51,"C 大调前奏曲","肖邦    Op.28 No.1    分解和弦",2479,325},
    {90,"C 小调前奏曲","巴赫    BWV 847    双手配合",4718,1094},
    {82,"第一号阿拉伯风格曲","德彪西    双手交错",11633,1451},
    // Cropped, full-rate studies. They belong in courses only.
    {106,"哈农","五指回转",110,28},
    {23,"音阶","黑键换指",553,30},
    {107,"车尔尼","琶音接力",106,17},
    {109,"舒曼","童年情景    旋律与伴奏",216,16},
    {137,"巴赫","英国组曲    双手交替",315,43},
    {10,"Bewitched","爵士抒情    真人选段",6660,588},
    {11,"何谓爱情","爵士    真人选段",6033,823},
    {7,"All Blues","蓝调    真人选段",6973,1309},
    {8,"慢船去中国","摇摆    真人选段",6541,1339},
    {15,"小星星变奏曲","莫扎特    K.265    主题与变奏",31446,4214},
    {33,"幻想即兴曲","肖邦    Op.66    双手交错",20766,2999},
    {91,"雨滴前奏曲","肖邦    Op.28 No.15    旋律与伴奏",17726,1518},
    {94,"离别练习曲","肖邦    Op.10 No.3    声部控制",14578,1867},
    {115,"梦幻曲","舒曼    童年情景    歌唱性",12496,456},
    {-1,"Call of Silence","进击的巨人    开头简化版    模拟指法",silence::frames,58}
};
inline constexpr int count=int(std::size(list));
inline size_t header(int i){return 12+400*list[i].frames;}
inline constexpr int firstStudy=5;
inline constexpr int firstJazz=10;
inline constexpr int silenceIndex=count-1;
static_assert(list[silenceIndex].id==-1);
inline constexpr int shelf[]={silenceIndex,14,15,16,17,18,10,11,12,13,1,2,3,4,0};
inline bool study(int i){return i>=firstStudy && i<firstJazz;}
inline int cover(int i){return i==silenceIndex?5:i==0?0:i==3?4:i>=14?(i==14?2:i==18?3:1):i>=firstJazz?2+i-firstJazz:1;}
inline int samples(int i){return study(i)?list[i].frames:(list[i].frames+2)/3;}
inline bool decode(PianoLeap& clip,int i,const void* data,size_t length){
    if(i<=0 || i>=count || !data || length<header(i)) return false;
    auto p=static_cast<const unsigned char*>(data);
    uint32_t dims[2];
    std::memcpy(dims,p+4,8);
    if(std::memcmp(p,"REP1",4) || dims[0]!=unsigned(list[i].frames) || dims[1]!=unsigned(list[i].attacks)) return false;
    return clip.loadCapture(data,length,"REP1",dims[0],dims[1],12);
}
inline std::string suffix(int i,MoonParts::Part part){
    if(i==silenceIndex) return "/call-of-silence-"+std::to_string(int(part))+".v1";
    return i?"/piece"+std::to_string(list[i].id)+"-"+std::to_string(int(part))+".v1":MoonParts::file(part);
}
}
