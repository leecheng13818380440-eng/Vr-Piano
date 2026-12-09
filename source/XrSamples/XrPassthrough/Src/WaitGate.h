#pragma once
#include <algorithm>
#include <bitset>
#include <vector>
#include <cstdint>

namespace practice {
using Keys = std::bitset<128>;
struct Change { int note; bool down; };
struct Target { double time; Keys notes; };

// All times are seconds on the same clock as the visible tiles.
class Gate {
    std::vector<Target> targets;
    size_t next = 0;
    Keys fresh, held;
    bool matched = false;
public:
    void clear() { targets.clear(); next = 0; resetInput(); }
    void resetInput() { held.reset(); fresh.reset(); matched = false; }
    void add(double time, int note) { // chronological input
        if (note < 0 || note > 127) return;
        if (targets.empty() || time - targets.back().time > 0.030)
            targets.push_back({time, {}});
        targets.back().notes.set(note);
    }
    void seek(double time) {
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
            if (!e.down) { held.reset(e.note); fresh.reset(e.note); }
            else if (!held[e.note]) {
                held.set(e.note);
                if (armed) fresh.set(e.note);
            }
            // Latch a short strike even when note-off arrives in the same render frame.
            if (armed && (fresh & required) == required && held == required) matched = true;
            if (armed && (held & ~required).any()) matched = false;
        }
        if (!active) { fresh.reset(); matched = false; return end; }
        if (!waiting(end)) return end;
        const double stop = targets[next].time;
        if (matched) {
            ++next; matched = false; fresh.reset();
            return next < targets.size() ? std::min(end, targets[next].time) : end;
        }
        return stop;
    }
};
}
