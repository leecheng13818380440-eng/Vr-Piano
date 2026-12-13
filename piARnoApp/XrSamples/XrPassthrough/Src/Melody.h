#pragma once
#include "midi/MidiFile.h"
#include <array>
#include <vector>
#include <sstream>
#include <cmath>

namespace ghost {
// A right-hand white-key study. One comfortable hand position per bar,
// allowing the thumb to reach down one extra white key.
struct Melody {
    struct Stroke { int midi, finger, eighths, anchor, reach; };
    std::vector<Stroke> notes;
    static int white(int midi) {
        constexpr int scale[]={0,-99,1,-99,2,3,-99,4,-99,5,-99,6};
        return (midi/12-5)*7+scale[midi%12];
    }
    bool load(const std::string& bytes) {
        std::istringstream input(bytes);
        smf::MidiFile file;
        if (!file.readSmf(input) || file.getTrackCount()!=1) return false;
        const int unit=file.getTicksPerQuarterNote()/2;
        if (unit<=0 || unit*2!=file.getTicksPerQuarterNote()) return false;
        file.linkNotePairs();
        std::vector<Stroke> plan;
        int tick=0, previous=0;
        size_t begin=0;
        for(int i=0;i<file.getNumEvents(0);++i) {
            const auto& event=file[0][i];
            if (!event.isNoteOn()) continue;
            const int key=event.getKeyNumber(), duration=event.getTickDuration();
            if (key<55 || key>69 || white(key)<-3 || event.tick!=tick ||
                duration<=0 || duration%unit || duration>4*unit || plan.size()>=256) return false;
            plan.push_back({key,0,duration/unit,0,0});
            if ((tick/unit)%8+duration/unit>8) return false;
            tick+=duration;
            if ((tick/unit)%8) continue;
            int best=10000, anchor=0;
            for(int a=-3;a<=1;++a) {
                int cost=std::abs(a)+std::abs(a-previous);
                for(size_t j=begin;j<plan.size();++j) {
                    int offset=white(plan[j].midi)-a;
                    if (offset< -1 || offset>4) cost+=10000;
                    if (offset==-1) cost+=5;
                }
                if (cost<best) { best=cost; anchor=a; }
            }
            if (best>=10000) return false;
            for(;begin<plan.size();++begin) {
                auto& n=plan[begin];
                int offset=white(n.midi)-anchor;
                n.finger=std::max(1,offset+1);
                n.anchor=anchor;
                n.reach=std::min(0,offset);
            }
            previous=anchor;
        }
        if (plan.empty() || begin!=plan.size()) return false;
        notes.swap(plan);
        return true;
    }
};
}
