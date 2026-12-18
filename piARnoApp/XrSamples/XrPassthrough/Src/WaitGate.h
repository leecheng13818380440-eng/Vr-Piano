#pragma once
#include <algorithm>
#include "PracticeReview.h"
#include <bitset>
#include <vector>
#include <cstdint>

namespace practice {
using Keys = std::bitset<128>;
struct Change { int note; bool down; double receivedAt = 0; };
constexpr double chordWindow=.120;
// Use MIDI receipt time, independent of playback speed and render batching.
struct AttackTimes {
    double at[128]{};
    bool together(Keys notes,double window=chordWindow) const {
        if(notes.count()<2) return true;
        double first=1e30,last=0;
        for(int k=0;k<128;++k) if(notes[k]) {
            first=std::min(first,at[k]);
            last=std::max(last,at[k]);
        }
        return last-first<=window+1e-8;
    }
};
struct Target { double time; Keys notes; };

// All times are seconds on the same clock as the visible tiles.
class Gate {
    std::vector<Target> targets;
    size_t next = 0;
    Keys fresh, held;
    AttackTimes attacks;
    bool matched = false;
public:
    Review review;
    void clear() { review={}; targets.clear(); next = 0; resetInput(); }
    void resetInput() { held.reset(); fresh.reset(); matched = false; }
    void add(double time, int note) { // chronological input
        if (note < 0 || note > 127) return;
        if (targets.empty() || time - targets.back().time > 0.030)
            targets.push_back({time, {}});
        targets.back().notes.set(note);
    }
    void seek(double time) {
        review={};
        next = std::lower_bound(targets.begin(), targets.end(), time - 0.00001,
            [](const Target& t, double x){ return t.time < x; }) - targets.begin();
        fresh.reset(); matched = false;
    }
    size_t completed() const { return next; }
    size_t count() const { return targets.size(); }
    Keys expected() const { return next < targets.size() ? targets[next].notes : Keys{}; }
    Keys pressed() const { return held; }
    bool waiting(double time) const {
        return next < targets.size() && time >= targets[next].time;
    }
    double step(double now, double delta, bool active, const std::vector<Change>& input) {
        const double end = now + delta;
        const bool armed = active && next < targets.size() && end + 0.10 >= targets[next].time;
        const Keys required = expected();
        for (const Change& e : input) {
            if (e.note < 0 || e.note >= 128) continue;
            if (!e.down) {
                if(armed && !matched && fresh[e.note] && required[e.note] && required.count()>1 &&
                   (fresh & required).any()) {
                    review.broken();
                    // Keep held notes eligible for the original gate logic.
                }
                held.reset(e.note); fresh.reset(e.note);
            }
            else if (!held[e.note]) {
                held.set(e.note);
                if (armed) {
                    if(!required[e.note]) review.mistake(e.note);
                    fresh.set(e.note); attacks.at[e.note]=e.receivedAt;
                }
            }
            // Latch a short strike even when note-off arrives in the same render frame.
            if (armed && (fresh & required) == required && held == required && attacks.together(required)) matched = true;
            if (armed && (held & ~required).any()) matched = false;
        }
        if (!active) { fresh.reset(); matched = false; return end; }
        if (!waiting(end)) return end;
        const double stop = targets[next].time;
        if (matched) {
            review.finish();
            ++next; matched = false; fresh.reset();
            return next < targets.size() ? std::min(end, targets[next].time) : end;
        }
        return stop;
    }
};
}
