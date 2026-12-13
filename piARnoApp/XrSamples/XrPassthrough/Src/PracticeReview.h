#pragma once
#include <array>
#include <istream>
#include <ostream>
#include <string>

namespace practice {
struct Review {
    int groups=0,clean=0,wrong=0,chords=0;
    bool missed=false;
    std::array<int,128> pitches{};
    void mistake(int key) {
        if(key<0 || key>=128) return;
        ++wrong; ++pitches[key]; missed=true;
    }
    void broken() { ++chords; missed=true; }
    void finish() { ++groups; if(!missed) ++clean; missed=false; }
    static std::string grade(int correct,int count) {
        return count>0?std::to_string((correct*100+count/2)/count)+" 分":"待评分";
    }
    std::string score() const {return grade(clean,groups);}
    std::string frequent(int limit=3) const {
        constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        std::string text;
        auto left=pitches;
        for(int i=0;i<limit;++i) {
            int k=0;
            for(int j=1;j<128;++j) if(left[j]>left[k]) k=j;
            if(!left[k]) break;
            if(i) text+="    ";
            text+=std::string(names[k%12])+std::to_string(k/12-1)+" x"+std::to_string(left[k]);
            left[k]=0;
        }
        return text;
    }
    void write(std::ostream& out) const {
        out<<"R1 "<<groups<<" "<<clean<<" "<<wrong<<" "<<chords<<" "<<missed;
        for(int n:pitches) out<<" "<<n;
        out<<"\n";
    }
    bool load(std::istream& in,int completed) {
        Review s;
        std::string tag;
        if(!(in>>tag>>s.groups>>s.clean>>s.wrong>>s.chords>>s.missed) || tag!="R1" ||
           s.clean<0 || s.groups<s.clean || s.groups>completed || s.wrong<0 || s.wrong>10000000 ||
           s.chords<0 || s.chords>10000000) return false;
        long long total=0;
        for(auto& n:s.pitches) {
            if(!(in>>n) || n<0) return false;
            total+=n;
        }
        if(total!=s.wrong) return false;
        *this=s;
        return true;
    }
};
}
