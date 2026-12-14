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
inline const char* stage(E e) {
    switch(e) {
        case E::ThreeFingers: case E::FiveFingers:return "认键与手指";
        case E::First: case E::Second: case E::Full:return "右手乐句";
        case E::LeftFirst: case E::LeftSecond: case E::LeftFull:return "左手独立";
        case E::Star: case E::Tigers:return "换位与节奏";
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
    }
    return "";
}
// A suggestion from completed attempts only. Never lock a course or certify technique.
inline bool ready(const ghost::Record& row) {
    return row.count>0 && row.first*5>=row.count*4 && row.unclear*5<=row.count;
}
inline const char* coaching(const ghost::Record& row) {
    if(row.keys>0 && row.keys>=row.fingers) return "先找亮键再落指    结束后练错句";
    if(row.fingers>0) return "看指号换指    拇指为一小指为五";
    if(row.unclear*5>row.count) return "手指未看清    露出五指再试";
    return goal(row.exercise);
}
inline int next(const std::vector<E>& list,const std::deque<ghost::Record>& records) {
    // Newest first. A recent stumble should be reviewable after an old pass.
    std::array<bool,10> done{},seen{};
    for(const auto& row:records) {
        const auto id=size_t(row.exercise);
        if(seen.at(id)) continue;
        seen[id]=true;
        done[id]=ready(row);
    }
    for(size_t i=0;i<list.size();++i) if(!done.at(size_t(list[i]))) return int(i);
    return -1;
}
inline std::string number(int i) {return std::string(i<9?"0":"")+std::to_string(i+1);}
}
