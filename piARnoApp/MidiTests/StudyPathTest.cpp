#include "../XrSamples/XrPassthrough/Src/StudyPath.h"
#include <cassert>
#include <iostream>
int main(){
    using E=ghost::Exercise;
    for(int flags=0;flags<8;++flags) {
        auto list=study::courses(flags&1,flags&2,flags&4);
        assert(list.size()==2+(flags&1?6:0)+(flags&2?1:0)+(flags&4?1:0));
        assert(list.front()==E::ThreeFingers && list[1]==E::FiveFingers);
        if(flags&1) assert(list[4]==E::Full && list[7]==E::LeftFull);
        std::deque<ghost::Record> history;
        for(int i=0;i<int(list.size());++i){
            assert(*study::goal(list[i]) && *study::stage(list[i]));
            assert(study::next(list,history)==i);
            ghost::Record row{};
            row.exercise=list[i];row.count=5;row.first=3;
            history.push_front(row);
            assert(study::next(list,history)==i);
            row.first=4;row.unclear=2;history.push_front(row);
            assert(study::next(list,history)==i);
            row.unclear=1;history.push_front(row);
        }
        assert(study::next(list,history)==-1);
        auto retry=history.back();
        retry.keys=2;
        history.push_front(retry);
        assert(study::next(list,history)==0);
        assert(std::string(study::coaching(retry))!=study::goal(retry.exercise));
    }
    std::cout<<"PASS eight course catalogs, recommendations and unreliable tracking\n";
}
