#pragma once
#include "PianoLeap.h"
#include "WaitGate.h"
#include <array>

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
    enum class Light {None,Early,Correct,Wrong};
private:
    struct Flash {Light light=Light::None; double left=0;};
    std::array<Flash,128> flashes{};
public:
    Light light(int note) const {
        if(note<28 || note>100) return Light::None;
        const auto& flash=flashes[note];
        // A new attack on the same key must remain visible after a group change.
        if(!done() && missing()[note] && flash.light!=Light::Early) return Light::None;
        return held[note] || flash.left>0 ? flash.light : Light::None;
    }
    bool enabled=false;
    int wrong=-1;
    size_t completed() const {return next;}
    size_t count() const {return groups.size();}
    bool done() const {return next>=groups.size();}
    int stop() const {return done()?-1:groups[next].stop;}
    bool waiting(double cursor) const {return !done() && cursor>=stop();}
    practice::Keys target() const {return done()?practice::Keys{}:groups[next].notes;}
    practice::Keys missing() const {return target() & ~hits;}
    void resetInput() {held.reset();hits.reset();flashes={};wrong=-1;}
    void restart(PianoLeap& clip) {
        clip.restart();
        next=0;
        resetInput();
    }
    void start(PianoLeap& clip,size_t resume=0) {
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
        if(resume && resume<groups.size()) {
            next=resume;
            clip.cursor=stop();
        }
    }
    void update(PianoLeap& clip,double dt,bool online,bool reset,
                const std::vector<practice::Change>& changes) {
        if(reset || !online) resetInput();
        for(auto& flash:flashes) flash.left=std::max(0.,flash.left-dt);
        if(wrong>=0 && light(wrong)!=Light::Wrong) wrong=-1;
        if(done()) {
            for(auto& e:changes) if(!e.down && e.note>=0 && e.note<128) held.reset(e.note);
            return;
        }
        if(!clip.paused) {
            clip.advance(dt);
            clip.cursor=std::min(clip.cursor,double(stop()));
        }
        const bool armed=online && !reset && !clip.paused &&
            clip.cursor+.12*PianoLeap::fps*clip.speed()>=groups[next].first;
        for(const auto& e:changes) {
            if(e.note<0 || e.note>=128) continue;
            if(!e.down) {
                auto& f=flashes[e.note];
                if(held[e.note] && f.light!=Light::None)
                    f.left=std::max(f.left,f.light==Light::Wrong?.30:.12);
                held.reset(e.note);
                continue;
            }
            if(held[e.note]) continue;
            held.set(e.note);
            if(!online || reset || clip.paused) continue;
            auto& flash=flashes[e.note];
            if(!armed) {flash={Light::Early,.22}; continue;}
            if(target()[e.note]) {
                hits.set(e.note);
                flash={Light::Correct,.40};
                wrong=-1;
            } else {
                wrong=e.note;
                flash={Light::Wrong,.85};
            }
        }
        if(armed && waiting(clip.cursor) && missing().none()) {
            ++next;
            hits.reset();
            wrong=-1;
        }
    }
};
