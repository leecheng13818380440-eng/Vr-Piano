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
    {-1,"Call of Silence","进击的巨人    开头简化版    模拟指法",silence::frames,58},
    {-2,"梦中的婚礼","全曲    模拟指法",11941,1354}
};
inline constexpr int count=int(std::size(list));
inline size_t header(int i){return 12+400*list[i].frames;}
inline constexpr int firstStudy=5;
inline constexpr int firstJazz=10;
inline constexpr int silenceIndex=19, weddingIndex=20;
inline bool simulated(int i){return i>=silenceIndex;}
static_assert(list[weddingIndex].id==-2);
static_assert(list[silenceIndex].id==-1);
inline constexpr int shelf[]={weddingIndex,silenceIndex,14,15,16,17,18,10,11,12,13,1,2,3,4,0};
inline bool study(int i){return i>=firstStudy && i<firstJazz;}
inline int cover(int i){return i==weddingIndex?3:i==silenceIndex?5:i==0?0:i==3?4:i>=14?(i==14?2:i==18?3:1):i>=firstJazz?2+i-firstJazz:1;}
inline int samples(int i){return study(i)?list[i].frames:(list[i].frames+2)/3;}
// Private two-staff arrangement. Each record is onset in ms + five finger slots.
template<size_t N>
inline bool readPart(const unsigned char*& data,moon::Shape (&seq)[N],int& attacks){
    for(size_t i=0;i<N;++i,data+=9){
        auto& s=seq[i];
        std::memcpy(&s.ms,data,4);
        if(s.ms<0 || s.ms>197911 || (i && s.ms-seq[i-1].ms<120)) return false;
        s.repeat=31;
        int before=attacks;
        for(int f=0;f<5;++f){
            int k=s.key[f]=data[4+f];
            if(k && (k<28 || k>100)) return false;
            attacks+=k!=0;
        }
        if((before==attacks)!=(i==N-1)) return false;
    }
    return true;
}
inline bool wedding(PianoLeap& clip,const void* data,size_t length){
    moon::Shape left[511]{},right[651]{};
    if(!data || length!=4+1021*6+9*(std::size(left)+std::size(right)) || std::memcmp(data,"MAD1",4)) return false;
    auto p=static_cast<const unsigned char*>(data)+4;
    int attacks=0;
    if(!readPart(p,left,attacks) || !readPart(p,right,attacks) || attacks!=list[weddingIndex].attacks) return false;
    std::vector<PianoLeap::Pulse> grid;
    for(int i=0;i<=1020;++i,p+=6){
        uint32_t ms;
        std::memcpy(&ms,p,4);
        if(!p[4] || p[4]>12 || (p[5]!=4 && p[5]!=8) || ms>199000 ||
           (i && ms*.001<=grid.back().time)) return false;
        grid.push_back({ms*.001,p[4],p[5]});
    }
    clip.sixteenths=std::move(grid);
    // A held octave must free its lower key before the other hand plays it.
    auto transfer=[](auto& part,const auto& other){
        size_t j=0;
        for(size_t i=0;i+1<std::size(part);++i){
            while(j<std::size(other) && other[j].ms<=part[i].ms) ++j;
            for(;j<std::size(other) && other[j].ms<part[i+1].ms;++j)
                for(int k:other[j].key) if(k)
                    for(int f=0;f<5;++f) if(part[i].key[f]==k && !part[i].release[f])
                        part[i].release[f]=other[j].ms-80;
        }
    };
    transfer(left,right);
    transfer(right,left);
    clip.frames.assign(list[weddingIndex].frames,PianoLeap::Frame{});
    for(size_t i=0;i<clip.frames.size();++i){
        float t=float(i*1000./PianoLeap::fps-650.);
        moon::hand(clip.frames[i],0,t,left);
        moon::hand(clip.frames[i],1,t,right);
    }
    clip.restart();
    return true;
}
inline bool decode(PianoLeap& clip,int i,const void* data,size_t length){
    if(i==weddingIndex) return wedding(clip,data,length);
    if(i<=0 || i>=count || !data || length<header(i)) return false;
    auto p=static_cast<const unsigned char*>(data);
    uint32_t dims[2];
    std::memcpy(dims,p+4,8);
    if(std::memcmp(p,"REP1",4) || dims[0]!=unsigned(list[i].frames) || dims[1]!=unsigned(list[i].attacks)) return false;
    return clip.loadCapture(data,length,"REP1",dims[0],dims[1],12);
}
inline std::string suffix(int i,MoonParts::Part part){
    if(i==weddingIndex) return "/mariage-amour-"+std::to_string(int(part))+".v1";
    if(i==silenceIndex) return "/call-of-silence-"+std::to_string(int(part))+".v1";
    return i?"/piece"+std::to_string(list[i].id)+"-"+std::to_string(int(part))+".v1":MoonParts::file(part);
}
}
