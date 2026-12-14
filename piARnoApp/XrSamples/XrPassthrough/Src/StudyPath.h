#pragma once
#include "LessonHistory.h"

namespace study {
using E=ghost::Exercise;
inline std::vector<E> courses(bool score,bool star,bool tigers) {
    std::vector<E> list{E::ThreeFingers,E::FiveFingers};
    if(score) list.insert(list.end(),{E::First,E::Second,E::Full,E::LeftFirst,E::LeftSecond,E::LeftFull});
    if(star) list.push_back(E::Star);
    if(tigers) list.push_back(E::Tigers);
    return list;
}
inline constexpr int extra=ghost::totalCourses-int(E::Pulse);
inline E courseAt(const std::vector<E>& list,int row) {
    return row<int(list.size()) ? list.at(row) : E(int(E::Pulse)+row-int(list.size())-3);
}
inline int rowOf(const std::vector<E>& list,E e) {
    if(ghost::workshop(e)) return int(list.size())+3+int(e)-int(E::Pulse);
    auto it=std::find(list.begin(),list.end(),e);
    return it==list.end()?-1:int(it-list.begin());
}
inline const char* stage(E e) {
    if(e==E::Pulse) return "节奏考场";
    if(e==E::ReadSteps || e==E::ReadSkips) return "独立读谱";
    if(ghost::workshop(e)) return "进阶技巧";
    switch(e) {
        case E::ThreeFingers: case E::FiveFingers:return "认键与手指";
        case E::First: case E::Second: case E::Full:return "右手乐句";
        case E::LeftFirst: case E::LeftSecond: case E::LeftFull:return "左手独立";
        case E::Star: case E::Tigers:return "换位与节奏";
        default:break;
    }
    return "";
}
inline const char* goal(E e) {
    switch(e) {
        case E::ThreeFingers:return "中间两黑键左边的白键用拇指弹";
        case E::FiveFingers:return "每指对一白键    小指后原路返回";
        case E::First:return "看准隔开的两个白键再跳过去";
        case E::Second:return "右手听清长音再换指";
        case E::Full:return "连起两句    中间不停";
        case E::LeftFirst:return "中央 C 左边一组 C 用小指弹";
        case E::LeftSecond:return "左手换指    保持均匀";
        case E::LeftFull:return "左手独立弹完两句";
        case E::Star:return "弹到高音 A 前全手右移一键";
        case E::Tigers:return "听出半拍和低音跳进";
        case E::Pulse:return "预备四拍    听拍弹奏    不等音";
        case E::ReadSteps:return "跟弹只看谱    错后再亮键";
        case E::ReadSkips:return "只看谱    注意隔一个白键";
        case E::Thumb:return "中指弹 E 后拇指穿到 F";
        case E::Scale:return "上行拇指穿过    下行中指跨回";
        case E::Broken:return "先找 C E G    再逐音弹开";
        default:break;
    }
    return "";
}
// A suggestion from completed attempts only. Never lock a course or certify technique.
inline bool ready(const ghost::Record& row) {
    return row.count>0 && row.first*5>=row.count*4 && row.unclear*5<=row.count;
}
inline const char* coaching(const ghost::Record& row) {
    if(row.exercise==E::Pulse) return "先听四拍    两个长音各按两拍";
    if(row.keys>0 && row.keys>=row.fingers) return "先找亮键再落指    结束后练错句";
    if(row.fingers>0) return "看指号换指    拇指为一小指为五";
    if(row.unclear*5>row.count) return "手指未看清    露出五指再试";
    return goal(row.exercise);
}
inline int next(const std::vector<E>& list,const std::deque<ghost::Record>& records) {
    // Newest first. A recent stumble should be reviewable after an old pass.
    std::array<bool,ghost::totalCourses> done{},seen{};
    for(const auto& row:records) {
        const auto id=size_t(row.exercise);
        if(seen.at(id)) continue;
        seen[id]=true;
        done[id]=ready(row);
    }
    for(size_t i=0;i<list.size();++i) if(!done.at(size_t(list[i]))) return int(i);
    return -1;
}
// Persist a single unresolved position per exercise, independent of history eviction.
struct Notebook {
    int spots[ghost::totalCourses]{};
    std::string path;
    bool saved=true;
    void open(const std::string& file) {
        path=file;
        std::ifstream in(file);
        int id,pos;
        while(in>>id>>pos) if(id>=0 && id<ghost::totalCourses && id!=int(E::Pulse) && pos>=1 && pos<=256)
            spots[id]=pos;
    }
    int get(E e) const {return spots[int(e)]-1;}
    void record(E e,int spot) {
        if(e==E::Pulse || spots[int(e)]==spot+1) return;
        spots[int(e)]=spot+1;
        if(path.empty()) return;
        auto tmp=path+".tmp";
        std::ofstream out(tmp);
        for(int i=0;i<ghost::totalCourses;++i) if(spots[i]) out<<i<<" "<<spots[i]<<"\n";
        out.close();
#ifdef _WIN32
        std::error_code error;
        if(out) std::filesystem::rename(tmp,path,error);
        saved=bool(out) && !error;
#else
        saved=bool(out) && std::rename(tmp.c_str(),path.c_str())==0;
#endif
    }
    int pending(const std::vector<E>& list,const ghost::Lesson& lesson) const {
        for(int i=0;i<ghost::totalCourses;++i) if(spots[i] && rowOf(list,E(i))>=0 &&
            size_t(spots[i])<=lesson.noteCount(E(i))) return rowOf(list,E(i));
        return -1;
    }
};
inline int today(const std::deque<ghost::Record>& records,std::time_t now) {
    auto p=std::localtime(&now);
    if(!p) return 0;
    auto date=*p;
    int count=0;
    for(auto& r:records) {
        auto t=std::time_t(r.timestamp);
        auto day=std::localtime(&t);
        if(day && day->tm_year==date.tm_year && day->tm_yday==date.tm_yday) ++count;
    }
    return count;
}
inline std::string number(int i) {return std::string(i<9?"0":"")+std::to_string(i+1);}
}
