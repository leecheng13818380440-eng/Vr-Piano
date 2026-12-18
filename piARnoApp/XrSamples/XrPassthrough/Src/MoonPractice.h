#pragma once
#include "PianoLeap.h"
#include "WaitGate.h"
#include "PracticeReview.h"
#include <array>

// Follow the captured hands. The recording has no authoritative finger labels.
// Require new MIDI strikes, not an optical match or an exact held-key snapshot.
// Bits 0/1 identify left/right hands. Solo clips retain the original clock and
// geometry so crossovers stay aligned with the captured performance.
struct MoonParts {
    enum Part { Both=0, Left=1, Right=2 };
    std::array<size_t,3> saved{};
    practice::Review reviews[3];
    std::array<long long,3> stamp{};
    static int total(Part p) {return p==Both?874:p==Left?564:483;}
    int recent() const {
        int best=-1;
        for(int i=0;i<3;++i)
            if(saved[i] && (best<0 || stamp[i]>stamp[best])) best=i;
        return best;
    }
    int rows() const {return 3;}
    Part partAt(int row) const {return row>=0 && row<3?Part(row):Both;}
    static const char* name(Part p) {return p==Left?"左手":p==Right?"右手":"双手";}
    static const char* file(Part p) {
        return p==Left?"/moon81-left.v1":p==Right?"/moon81-right.v1":"/moon81-progress.v1";
    }
    static int mask(Part p) {return p==Both?3:int(p);}
    static int handAt(const PianoLeap::Frame& f,int k) {
        if(f.finger[k]) return f.finger[k]<=5?Left:Right;
        // Use proximity only to choose a side. Never invent a finger number.
        constexpr float lane[]={0,.5f,1,1.5f,2,3,3.5f,4,4.5f,5,5.5f,6};
        float x=((k/12-5)*7+lane[k%12])*.0236f;
        float y=(lane[k%12]!=int(lane[k%12]))?.014f:.006f;
        float best=1e9f;
        int side=Left;
        for(int h=0;h<2;++h) for(int j=5;j<=25;j+=5) {
            const auto& v=f.hand[h][j];
            float d=(v.x-x)*(v.x-x)+.65f*(v.y-y)*(v.y-y);
            if(d<best) {best=d;side=h+1;}
        }
        return side;
    }
    static void select(PianoLeap& solo,const PianoLeap& original,Part part) {
        solo=original;
        if(part==Both) return;
        practice::Keys previous,keep;
        for(auto& f:solo.frames) {
            keep &= f.keys;
            for(int k=28;k<=100;++k)
                if(f.keys[k] && !previous[k] && handAt(f,k)==part) keep.set(k);
            previous=f.keys;
            f.keys=keep;
            f.mask[part==Left?1:0]=0;
            for(int k=21;k<=108;++k) if(!keep[k]) f.finger[k]=0;
        }
    }
};

class MoonPractice {
    struct Group {
        int first,stop;
        practice::Keys notes;
    };
    std::vector<Group> groups;
    size_t next=0;
    practice::Keys held,hits;
    practice::AttackTimes attacks;
    double elapsed=0,age=0;
    bool retry=false;
    bool sustainLesson=false, priorClean=false;
    int requiredBass(const PianoLeap& clip) const {
        if(!sustainLesson || done() || next%2==0) return -1;
        return clip.frames[stop()].keys[48]?48:55;
    }
    void replayPair(PianoLeap& clip,bool penalty) {
        --next;
        --review.groups;
        if(priorClean) --review.clean;
        review.missed=review.missed || !priorClean || penalty;
        if(penalty) ++earlyLifts;
        clip.cursor=stop();
        resetInput();
    }
    void discardChord() {
        hits.reset();
        retry=(target() & held).any();
    }
public:
    enum class Light {None,Early,Correct,Wrong,Partial};
private:
    struct Flash {Light light=Light::None; double left=0;};
    std::array<Flash,128> flashes{};
public:
    Light light(int note) const {
        if(note<28 || note>100) return Light::None;
        if(hits[note] && missing().any()) return Light::Partial;
        const auto& flash=flashes[note];
        // A new attack on the same key must remain visible after a group change.
        if(!done() && missing()[note] && flash.light!=Light::Early) return Light::None;
        return held[note] || flash.left>0 ? flash.light : Light::None;
    }
    enum class Difficulty { Beginner, Normal, Strict };
    Difficulty difficulty=Difficulty::Strict;
    double windowSeconds() const {return difficulty==Difficulty::Normal?.4:practice::chordWindow;}
    practice::Review review;
    bool enabled=false;
    int wrong=-1,earlyLifts=0;
    size_t completed() const {return next;}
    size_t count() const {return groups.size();}
    bool done() const {return next>=groups.size();}
    // Read-only access for visual cues. Use the exact same grouping as MIDI grading.
    practice::Keys groupKeys(size_t i) const {return i<count()?groups[i].notes:practice::Keys{};}
    int onset(size_t i) const {return i<count()?groups[i].first:-1;}
    int stop() const {return done()?-1:groups[next].stop;}
    bool waiting(double cursor) const {return !done() && cursor>=stop();}
    practice::Keys target() const {return done()?practice::Keys{}:groups[next].notes;}
    practice::Keys missing() const {return target() & ~hits;}
    bool retryChord() const {return retry;}
    void resetInput() {held.reset();hits.reset();flashes={};wrong=-1;retry=false;}
    void seekPractice(PianoLeap& clip,size_t index) {
        if(index>=groups.size()) return;
        next=sustainLesson?index-index%2:index;
        clip.cursor=stop();
        omissions=0;review={};earlyLifts=0;priorClean=false;age=0;attacks={};
        resetInput();
    }
    void restart(PianoLeap& clip) {
        clip.restart();
        next=0;
        omissions=0;
        earlyLifts=0;
        review={};
        resetInput();
    }
    void start(PianoLeap& clip,size_t resume=0,bool sustain=false) {
        sustainLesson=sustain;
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
    // Judge each attack once, between midpoints of neighbouring groups.
    // Keep transport independent of strikes, including when the player is silent.
    int omissions=0;
    template<class Mark>
    void playThrough(PianoLeap& clip,double dt,bool online,bool reset,
                     const std::vector<practice::Change>& changes,Mark mark,int limit) {
        if(done())return;
        if(!online || reset || clip.paused){
            held.reset();flashes={};wrong=-1;
            return;
        }
        dt=std::clamp(dt,0.,.1);
        elapsed+=dt;
        for(auto& f:flashes) f.left=std::max(0.,f.left-dt);
        if(wrong>=0 && light(wrong)!=Light::Wrong) wrong=-1;
        const double rate=PianoLeap::fps*clip.speed();
        clip.cursor=std::min(double(clip.frames.size()-1),clip.cursor+dt*rate);
        const auto deadline=[&](){
            double end=groups[next].stop+.16*rate;
            if(next+1<count()) end=std::min(end,.5*(groups[next].stop+groups[next+1].first));
            return std::min(end,double(clip.frames.size()-1));
        };
        while(!done() && int(next)<=limit && clip.cursor>=deadline()){
            if(missing().any()){
                omissions+=int(missing().count());
                review.missed=true;
                if(hits.any()) review.broken();
            }
            if(review.missed) mark(int(next));
            review.finish();
            ++next;hits.reset();attacks={};
        }
        if(done() || int(next)>limit) return;
        for(auto e:changes) {
            if(e.note<0 || e.note>=128) continue;
            if(!e.down){held.reset(e.note);continue;}
            if(held[e.note]) continue;
            held.set(e.note);
            if(clip.cursor+.16*rate>=groups[next].first && target()[e.note] && !hits[e.note]){
                attacks.at[e.note]=e.receivedAt>0?e.receivedAt:elapsed;
                hits.set(e.note);
                if(!attacks.together(hits)) {review.broken();mark(int(next));}
                flashes[e.note]={Light::Correct,.25};
            } else {
                mark(int(next));review.mistake(e.note);wrong=e.note;
                flashes[e.note]={Light::Wrong,.36};
            }
        }
    }
    void update(PianoLeap& clip,double dt,bool online,bool reset,
                const std::vector<practice::Change>& changes) {
        elapsed+=dt;
        if(reset || !online) resetInput();
        if(clip.paused) discardChord();
        int bass=requiredBass(clip);
        if(bass>=0 && !held[bass]) {
            replayPair(clip,false);
            return;
        }
        if(hits.any()) age+=dt;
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
                if(e.note==bass && (!hits.any() || !waiting(clip.cursor))) {
                    replayPair(clip,!clip.paused && !reset && online);
                    return;
                }
                auto& f=flashes[e.note];
                if(held[e.note] && f.light!=Light::None)
                    f.left=std::max(f.left,f.light==Light::Wrong?.30:.12);
                held.reset(e.note);
                // A short, complete chord may release before the next video frame.
                if(difficulty!=Difficulty::Beginner && hits[e.note] && missing().any()) {review.broken();discardChord();}
                if(retry && (held & target()).none()) retry=false;
                continue;
            }
            if(held[e.note]) continue;
            held.set(e.note);
            if(!online || reset || clip.paused) continue;
            auto& flash=flashes[e.note];
            if(!armed) {flash={Light::Early,.22}; continue;}
            if(target()[e.note]) {
                if(retry) continue;
                if(hits.none()) age=0;
                attacks.at[e.note]=e.receivedAt>0?e.receivedAt:elapsed;
                hits.set(e.note);
                if(difficulty!=Difficulty::Beginner && !attacks.together(hits,windowSeconds())) {review.broken();discardChord();continue;}
                flash={Light::Correct,.40};
                wrong=-1;
            } else {
                review.mistake(e.note);
                wrong=e.note;
                flash={Light::Wrong,.85};
            }
        }
        if(difficulty!=Difficulty::Beginner && hits.any() && missing().any() && age>windowSeconds()) {review.broken();discardChord();}
        if(armed && waiting(clip.cursor) && missing().none()) {
            if(sustainLesson && next%2==0 && !held[target()[48]?48:55]) {
                hits.reset();
                ++earlyLifts;
                review.missed=true;
                return;
            }
            priorClean=!review.missed;
            review.finish();
            ++next;
            hits.reset();
            wrong=-1;
        }
    }
};
