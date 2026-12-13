#pragma once
#include "PianoLeap.h"
#include "WaitGate.h"

// Follow the captured hands. The recording has no authoritative finger labels.
// Require new MIDI strikes, not an optical match or an exact held-key snapshot.
class MoonPractice {
    struct Group {
        int first,stop;
        practice::Keys notes;
    };
    std::vector<Group> groups;
    size_t next=0;
    practice::Keys held,hits;
public:
    bool enabled=false;
    int wrong=-1;
    size_t completed() const {return next;}
    size_t count() const {return groups.size();}
    bool done() const {return next>=groups.size();}
    int stop() const {return done()?-1:groups[next].stop;}
    bool waiting(double cursor) const {return !done() && cursor>=stop();}
    practice::Keys target() const {return done()?practice::Keys{}:groups[next].notes;}
    practice::Keys missing() const {return target() & ~hits;}
    void resetInput() {held.reset();hits.reset();wrong=-1;}
    void restart(PianoLeap& clip) {
        clip.restart();
        next=0;
        resetInput();
    }
    void start(PianoLeap& clip) {
        groups.clear();
        practice::Keys previous;
        for(int i=0;i<int(clip.frames.size());++i) {
            const auto& keys=clip.frames[i].keys;
            auto onsets=keys & ~previous;
            previous=keys;
            for(int k=28;k<=100;++k) if(onsets[k]) {
                // Freeze at the last attack in a rolled chord (up to 33 ms).
                if(groups.empty() || i-groups.back().first>2 || groups.back().notes[k] ||
                   (groups.back().notes & ~keys).any()) groups.push_back({i,i,{}});
                groups.back().notes.set(k);
                groups.back().stop=i;
            }
        }
        restart(clip);
        enabled=!groups.empty();
    }
    void update(PianoLeap& clip,double dt,bool online,bool reset,
                const std::vector<practice::Change>& changes) {
        if(reset || !online) resetInput();
        if(done()) return;
        if(!clip.paused) {
            clip.advance(dt);
            clip.cursor=std::min(clip.cursor,double(stop()));
        }
        const bool armed=online && !reset && !clip.paused &&
            clip.cursor+.12*PianoLeap::fps*clip.speed()>=groups[next].first;
        for(const auto& e:changes) {
            if(e.note<0 || e.note>=128) continue;
            if(!e.down) {held.reset(e.note);continue;}
            if(held[e.note]) continue;
            held.set(e.note);
            if(!armed) continue;
            if(target()[e.note]) {hits.set(e.note);wrong=-1;}
            else wrong=e.note;
        }
        if(armed && waiting(clip.cursor) && missing().none()) {
            ++next;
            hits.reset();
            wrong=-1;
        }
    }
};
