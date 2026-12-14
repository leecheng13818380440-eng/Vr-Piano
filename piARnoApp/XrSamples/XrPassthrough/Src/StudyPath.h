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
inline const char* goal(E e) {
    switch(e) {
        case E::ThreeFingers:return "找中央 C    拇指起步";
        case E::FiveFingers:return "五指依次弹到小指再返回";
        case E::First:return "右手跳过一个白键";
        case E::Second:return "右手听清长音再换指";
        case E::Full:return "连起两句    中间不停";
        case E::LeftFirst:return "左手小指从低音 C 开始";
        case E::LeftSecond:return "左手换指    保持均匀";
        case E::LeftFull:return "左手独立弹完两句";
        case E::Star:return "右移一键再回原位";
        case E::Tigers:return "听出半拍和低音跳进";
    }
    return "";
}
// A suggestion from completed attempts only. Never lock a course or certify technique.
inline bool ready(const ghost::Record& row) {
    return row.count>0 && row.first*5>=row.count*4 && row.unclear*5<=row.count;
}
inline int next(const std::vector<E>& list,const std::deque<ghost::Record>& records) {
    std::array<bool,10> done{};
    for(const auto& row:records) if(ready(row)) done.at(size_t(row.exercise))=true;
    for(size_t i=0;i<list.size();++i) if(!done.at(size_t(list[i]))) return int(i);
    return -1;
}
inline std::string number(int i) {return std::string(i<9?"0":"")+std::to_string(i+1);}
}
