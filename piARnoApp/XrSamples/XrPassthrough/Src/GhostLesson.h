#pragma once

#include "OVR_Math.h"
#include "WaitGate.h"
#include "HandFit.h"
#include "Melody.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <optional>
#include <sstream>
#include <vector>

namespace ghost {

struct Note {
    int midi;
    int finger; // 1 thumb, 5 little finger
    int beats = 1;
};

enum class Exercise { ThreeFingers = 0, FiveFingers = 1, Full = 2, First = 3, Second = 4,
                      LeftFull = 5, LeftFirst = 6, LeftSecond = 7, Tigers = 8, Star = 9,
    Pulse, ReadSteps, ReadSkips, Thumb, Scale, Broken, Count };
inline constexpr int totalCourses=int(Exercise::Count);
inline bool workshop(Exercise e) {return e>=Exercise::Pulse && e<Exercise::Count;}
inline const std::vector<Note>& material(Exercise e) {
    static const std::vector<Note> notes[]={
        {{60,1},{62,2},{64,3,2},{64,3},{62,2},{60,1,2}},
        {{60,1},{62,2},{64,3},{65,4},{64,3},{62,2},{60,1,2}},
        {{60,1},{64,3},{62,2},{65,4},{64,3},{67,5},{64,3},{60,1}},
        {{60,1},{62,2},{64,3},{65,1},{67,2},{69,3},{71,4}},
        {{60,1},{62,2},{64,3},{65,1},{67,2},{69,3},{71,4},{72,5},
         {71,4},{69,3},{67,2},{65,1},{64,3},{62,2},{60,1,2}},
        {{60,1},{64,3},{67,5},{64,3},{62,2},{65,4},{67,5},{65,4},{60,1},{64,3},{67,5},{64,3},{60,1,2}}
    };
    return notes[int(e)-int(Exercise::Pulse)];
}
// Right-hand onsets in S105, mapped continuously onto slow teaching beats.
inline double thumbFrame(size_t i,double fraction) {
    constexpr int frames[]={104,111,118,126,133,140,146,153};
    i=std::min<size_t>(6,i);
    return frames[i]+std::clamp(fraction,0.,1.)*(frames[i+1]-frames[i]);
}
struct Rhythm {
    static constexpr double beat=.75;
    double t=-3;
    int clicks=-5,onTime=0,early=0,late=0,miss=0,extra=0,held=0;
    bool click=false;
    std::array<bool,6> hit{},down{},longEnough{};
    void advance(double dt,double now,const std::vector<practice::Change>& changes) {
        const auto& notes=material(Exercise::Pulse);
        t+=dt;
        int index=int(std::floor(t/beat));
        click=index!=clicks && index<8;
        clicks=index;
        for(const auto& change:changes) {
            double when=t-std::clamp(now-change.receivedAt,0.,dt),start=0;
            bool consumed=false;
            for(size_t i=0;i<notes.size();++i) {
                const auto& n=notes[i];
                if(n.midi==change.note) {
                    if(!change.down && down[i]) {
                        down[i]=false;
                        if(n.beats==2 && when>=start+1.65*beat) longEnough[i]=true;
                    }
                    if(change.down && !hit[i] && std::abs(when-start)<=.32) {
                        hit[i]=down[i]=consumed=true;
                        if(when<start-.15) ++early;
                        else if(when>start+.15) ++late;
                        else ++onTime;
                    }
                }
                start+=n.beats*beat;
            }
            if(change.down && !consumed && when>=-.32) ++extra;
        }
        double start=0;
        held=miss=0;
        for(size_t i=0;i<notes.size();++i) {
            if(!hit[i] && t>start+.32) ++miss;
            if(notes[i].beats==2 && down[i] && t>=start+1.65*beat) longEnough[i]=true;
            if(longEnough[i]) ++held;
            start+=notes[i].beats*beat;
        }
    }
};

struct Score {
    std::vector<Note> notes;
    size_t split = 0;

    // Two phrases, beat offsets implicit. The demo hand stays in C position.
    bool load(const std::string& text) {
        std::istringstream data(text);
        Score next;
        constexpr int keys[] = {60, 62, 64, 65, 67};
        while (data >> std::ws && !data.eof()) {
            if (data.peek() == '|') {
                if (next.split || next.notes.empty()) return false;
                next.split = next.notes.size();
                data.get();
                continue;
            }
            Note n{};
            if (!(data >> n.midi >> n.finger >> n.beats) || n.finger < 1 || n.finger > 5 ||
                keys[n.finger - 1] != n.midi || n.beats < 1 || n.beats > 4 ||
                next.notes.size() >= 256) return false;
            next.notes.push_back(n);
        }
        if (!next.split || next.split == next.notes.size()) return false;
        *this = std::move(next);
        return true;
    }
};

inline constexpr std::array<Note, 5> threeFingerPhrase{{{60, 1}, {62, 2}, {64, 3}, {62, 2}, {60, 1}}};
inline constexpr std::array<Note, 9> fiveFingerPhrase{{
    {60, 1}, {62, 2}, {64, 3}, {65, 4}, {67, 5}, {65, 4}, {64, 3}, {62, 2}, {60, 1}
}};

using Tips = std::array<std::optional<OVR::Vector3f>, 5>;

struct Key {
    float x, z, halfWidth, halfDepth;
};

enum class Phase { Off, Watch, Follow, Complete };
enum class Verdict { None, WrongKey, WrongFinger, FingerUnclear, Match };
enum class Evidence { None, Midi, Tracking, OutsideKey, WeakMotion, Ambiguous, Contact, ThumbMotion, StableMotion, LeftStroke, PinkyOnset, RingStroke, Personal };

inline const char* name(Phase phase) {
    switch (phase) {
        case Phase::Watch: return "WATCH";
        case Phase::Follow: return "FOLLOW";
        case Phase::Complete: return "COMPLETE";
        default: return "OFF";
    }
}

inline const char* name(Verdict verdict) {
    switch (verdict) {
        case Verdict::WrongKey: return "WRONG KEY";
        case Verdict::WrongFinger: return "WRONG FINGER";
        case Verdict::FingerUnclear: return "FINGER NOT SEEN";
        case Verdict::Match: return "MATCH";
        default: return "";
    }
}

inline const char* name(Evidence evidence) {
    switch (evidence) {
        case Evidence::Midi: return "midi";
        case Evidence::Tracking: return "tracking";
        case Evidence::OutsideKey: return "outside_key";
        case Evidence::WeakMotion: return "weak_motion";
        case Evidence::Ambiguous: return "multiple_fingers";
        case Evidence::Personal: return "personal";
        case Evidence::RingStroke: return "ring_stroke";
        case Evidence::PinkyOnset: return "pinky_onset";
        case Evidence::LeftStroke: return "left_stroke";
        case Evidence::StableMotion: return "stable_motion";
        case Evidence::ThumbMotion: return "thumb_motion";
        case Evidence::Contact: return "contact";
        default: return "none";
    }
}

struct FingerTrace {
    int finger;
    OVR::Vector3f offset;
    float descent;
};

struct Result {
    Verdict verdict = Verdict::None;
    int played = -1;
    Note expected{-1, 0};
    int finger = 0;
    Evidence evidence = Evidence::None;
    std::optional<FingerTrace> nearest;
};

struct Summary {
    int adapted = 0;
    int firstCorrect = 0;
    int direct = 0; // No retry, including tracking retries.
    int wrongKeys = 0;
    int wrongFingers = 0;
    int unclear = 0;
    std::array<int, 5> missedByFinger{};

    int reviewFinger() const {
        const auto most = std::max_element(missedByFinger.begin(), missedByFinger.end());
        return *most ? static_cast<int>(most - missedByFinger.begin()) + 1 : 0;
    }
};

class Lesson {
public:
    struct Input {
        double time;
        double delta;
        bool ready; // located and visible
        bool midiOnline;
        bool reset;
        Key key;
        const Tips& tips;
        const std::vector<practice::Change>& changes;
        handfit::Pose pose{};
    };

    explicit Lesson(Exercise exercise = Exercise::ThreeFingers) : exercise_(exercise) {}

    bool loadScore(const std::string& text) {
        if (active() || !score_.load(text)) return false;
        // Fixed C position: C3 through G3 under left fingers 5 through 1.
        leftNotes_ = score_.notes;
        for (auto& n : leftNotes_) {
            n.midi -= 12;
            n.finger = 6 - n.finger;
        }
        return true;
    }

    bool leftHand() const {
        return exercise_ == Exercise::LeftFirst || exercise_ == Exercise::LeftSecond ||
               exercise_ == Exercise::LeftFull;
    }
    int thumbMidi() const { return leftHand() ? 55 : 60; }
    int demoSide() const { return leftHand() ? 2 : 1; }

    bool loadSong(const std::string& data, Exercise id) {
        Song next;
        if (active() || (id!=Exercise::Tigers && id!=Exercise::Star) ||
            !next.motion.load(data)) return false;
        auto& strokes=next.motion.notes;
        if (id==Exercise::Star) {
            if (strokes.size()!=42) return false;
            // Prepare G with finger 4 before the A pair. Keep G on 4
            // for the return, then move back to C position for F F E E.
            for(size_t start : {0,28}) {
                for(size_t i=start+2;i<start+7;++i) {
                    auto& n=strokes[i];
                    if (n.midi!=67 && n.midi!=69) return false;
                    n.anchor=1;
                    n.finger=Melody::white(n.midi);
                    n.reach=0;
                }
            }
        }
        for(const auto& n:strokes) next.notes.push_back({n.midi,n.finger,n.eighths});
        (id==Exercise::Star ? star : tigers)=std::move(next);
        return true;
    }
    bool loadTigers(const std::string& data) { return loadSong(data,Exercise::Tigers); }
    bool hasTigers() const { return !tigers.notes.empty(); }
    bool hasStar() const { return !star.notes.empty(); }
    bool melodySong() const { return !fit && (exercise_==Exercise::Tigers || exercise_==Exercise::Star); }
    void skipWatch() {
        if (phase_!=Phase::Watch) return;
        phase_=Phase::Follow;
        step_=0;
        elapsed_=0;
        rhythm={};
        travel_=scoreLead();
        clearInput();
    }
    struct Placement { float shift=0, lift=0, reach=0; };
    Placement placement() const {
        if (!target()) return {};
        if(!fit && (exercise_==Exercise::Thumb || exercise_==Exercise::Scale)) {
            auto shift=[](size_t i){return i>=3 && i<12 ? 3.f:0.f;};
            float t=std::clamp(float(elapsed_/.23),0.f,1.f);
            t=t*t*(3-2*t);
            const float a=shift(step_?step_-1:0),b=shift(step_);
            return {a+(b-a)*t,a==b?0.f:.045f*t*(1-t),0};
        }
        if (!melodySong()) return {};
        const auto& tune=song().motion;
        const auto& n=tune.notes[step_];
        const auto& prev=tune.notes[step_ ? step_-1 :
            (phase_==Phase::Follow ? tune.notes.size()-1 : 0)];
        const float t=std::clamp(float(elapsed_/.19),0.f,1.f);
        const float blend=t*t*(3-2*t);
        const float arc=4*t*(1-t);
        return {prev.anchor+(n.anchor-prev.anchor)*blend,
                arc*(n.anchor!=prev.anchor ? .016f : .002f),
                prev.reach+(n.reach-prev.reach)*blend};
    }
    bool hasScore() const { return !score_.notes.empty(); }

    void start(Exercise exercise) {
        stop();
        if (exercise==Exercise::Star) {
            if (!hasStar()) return;
        } else if (exercise==Exercise::Tigers) {
            if (!hasTigers()) return;
        } else if (!workshop(exercise) && !hasScore() && exercise!=Exercise::ThreeFingers && exercise!=Exercise::FiveFingers) return;
        exercise_ = exercise;
        phase_ = Phase::Watch;
    }

    void openProfiles(const std::string& base) {
        paths = {base+"/right-hand.v1", base+"/left-hand.v1"};
        for(int i=0;i<2;++i) profiles[i].read(paths[i]);
    }
    void practiceMode(bool requireFinger, bool continuous=false) {
        continuous_=continuous;
        strict_=requireFinger;
        extended_=true;
    }
    bool strict() const { return strict_; }
    bool fitting() const { return fit; }
    bool hasProfile(bool left) const { return profiles[left].ready; }
    bool fitted() const { return hasProfile(leftHand()); }
    bool observedLonger() const { return settleSeconds>.070; }
    bool fitSaved() const { return stored; }
    void beginFit() {
        if (!active()) return;
        start(exercise_);
        fit=true;
        draft={};
        phase_=Phase::Follow;
    }
    void stop() {
        fit=false;
        trouble_.clear();
        drillBegin_=drillEnd_=0;
        phase_ = Phase::Off;
        travel_=0;
        rhythm={};
        elapsed_ = 0;
        step_ = 0;
        last_ = {};
        flowHit=false;skipped=0;
        summary_ = {};
        missedStep_ = retried_ = false;
        trace_.clear();
        clearInput();
    }

    void clearPendingKeys() { clearInput(); }
    // Audition the score without advancing into a scored attempt.
    bool advanceDemo(double delta) {
        elapsed_+=delta;
        while(elapsed_>=duration()) {
            if(step_+1>=noteCount()) {
                elapsed_=std::max(0.,duration()-.001);
                return true;
            }
            elapsed_-=duration();
            ++step_;
        }
        return false;
    }
    void seekPractice(size_t index,Phase mode,bool restart=false) {
        if(fit || index>=noteCount() || (mode!=Phase::Watch && mode!=Phase::Follow)) return;
        clearInput();
        trace_.clear();summary_={};last_={};missedStep_=retried_=false;
        drillBegin_=drillEnd_=0;
        trouble_.clear();
        flowHit=false;skipped=0;
        phase_=mode;step_=index;elapsed_=0;
        travel_=restart?scoreLead():0.;
    }
    // Each score position has its own counter, even for repeated pitches.
    // Uncertain tracking and strikes during the approach never count here.
    bool drilling() const {return drillEnd_!=0;}
    size_t firstShown() const {return drillBegin_;}
    size_t endShown() const {return drilling()?drillEnd_:noteCount();}
    std::optional<size_t> troubleSpot() const {
        if(trouble_.empty()) return {};
        return size_t(std::max_element(trouble_.begin(),trouble_.end())-trouble_.begin());
    }
    bool restorePhrase(int spot) {
        if(spot<0 || size_t(spot)>=noteCount() || !continuous_ || fit || pulse() || phase_!=Phase::Watch) return false;
        trouble_.assign(noteCount(),0);
        trouble_[spot]=1;
        phase_=Phase::Complete;
        return reviewPhrase();
    }
    bool reviewPhrase() {
        if(phase_!=Phase::Complete || !continuous_ || fit) return false;
        const auto spot=troubleSpot();
        if(!spot && !drilling()) return false;
        const size_t width=std::min<size_t>(4,noteCount());
        const size_t start=drilling()?drillBegin_:std::min(*spot?*spot-1:0,noteCount()-width);
        seekPractice(start,Phase::Follow,true);
        drillBegin_=start;
        drillEnd_=start+width;
        return true;
    }
    Phase phase() const { return phase_; }
    bool active() const { return phase_ != Phase::Off; }
    Exercise exercise() const { return exercise_; }
    size_t noteCount() const { return fit ? 5 : noteCount(exercise_); }
    size_t noteCount(Exercise mode) const {
        if(workshop(mode)) return material(mode).size();
        switch (mode) {
            case Exercise::LeftFirst:
            case Exercise::First: return score_.split;
            case Exercise::LeftSecond:
            case Exercise::Second: return score_.notes.size() - score_.split;
            case Exercise::LeftFull:
            case Exercise::Full: return score_.notes.size();
            case Exercise::Star: return star.notes.size();
            case Exercise::Tigers: return tigers.notes.size();
            case Exercise::FiveFingers: return fiveFingerPhrase.size();
            default: return threeFingerPhrase.size();
        }
    }
    const Note& scoreNote(size_t index) const {
        static const Note leftFit[]={{48,5},{50,4},{52,3},{53,2},{55,1}};
        static const Note rightFit[]={{60,1},{62,2},{64,3},{65,4},{67,5}};
        if (fit) return leftHand() ? leftFit[index] : rightFit[index];
        if(workshop(exercise_)) return material(exercise_)[index];
        if (melodySong()) return song().notes[index];
        if (exercise_ == Exercise::ThreeFingers) return threeFingerPhrase[index];
        if (exercise_ == Exercise::FiveFingers) return fiveFingerPhrase[index];
        const bool second = exercise_ == Exercise::Second || exercise_ == Exercise::LeftSecond;
        return (leftHand() ? leftNotes_ : score_.notes)[index + (second ? score_.split : 0)];
    }
    double scoreDuration(size_t i) const {
        if(pulse()) return Rhythm::beat*scoreNote(i).beats;
        return (melodySong() ? .40 : secondsPerNote) * scoreNote(i).beats;
    }
    // The target is the next onset. Approach it from below in score time,
    // then hold exactly at zero until a fresh strike passes judgement.
    Rhythm rhythm;
    bool pulse() const {return !fit && exercise_==Exercise::Pulse;}
    bool reading() const {return !fit && phase_==Phase::Follow && (exercise_==Exercise::ReadSteps || exercise_==Exercise::ReadSkips);}
    bool timed() const {return pulse() && phase_==Phase::Follow;}
    double scoreLead() const {if(timed()) return 3.;return continuous_ && !fit && phase_==Phase::Follow ? secondsPerNote : 0.;}
    bool approaching() const {return travel_>0.;}
    // S105 is recorded for the seven-note thumb crossing only. Derive the
    // cursor from lesson time so pauses, retries and seeks never drift.
    std::optional<double> thumbCapture() const {
        if(fit || exercise_!=Exercise::Thumb || !target())return {};
        if(phase_==Phase::Watch)return thumbFrame(step_,elapsed_/duration());
        const double onset=thumbFrame(step_,0);
        if(!approaching())return onset;
        // Use just the pickup before the first note of a phrase.
        const bool pickup=step_==firstShown();
        const double from=pickup?onset-3:thumbFrame(step_-1,0);
        const double span=pickup?scoreLead():scoreDuration(step_-1);
        return from+(onset-from)*std::clamp(1.-travel_/span,0.,1.);
    }
    double scoreElapsed() const {if(timed()) return rhythm.t-elapsedBeat();return phase_==Phase::Watch?elapsed_:-travel_;}
    double elapsedBeat() const {
        double start=0;
        for(size_t i=0;i<step_;++i) start+=scoreDuration(i);
        return start;
    }
    size_t step() const { return step_; }
    const Result& result() const { return last_; }
    const Summary& summary() const { return summary_; }
    struct Observation {
        double time; // relative to MIDI arrival
        Tips tips;   // relative to target key, in metres
    };
    const std::vector<Observation>& trace() const { return trace_; }
    bool checkingFinger() const { return pending_.has_value(); }

    const Note* target() const {
        return (phase_ == Phase::Watch || phase_ == Phase::Follow) ? &currentNote() : nullptr;
    }

    double duration() const {
        return scoreDuration(step_);
    }
    float press() const {
        if (!target() || approaching()) return 0.f;
        const double period = duration();
        if (melodySong()) {
            const double loop=phase_==Phase::Follow ? std::max(.85,period) : period;
            const float time=float(std::fmod(elapsed_,loop));
            const float a=std::clamp(std::min((time-.09f)/.11f,(float(loop)-time)/.12f),0.f,1.f);
            return a*a*(3-2*a);
        }
        const float cycle = static_cast<float>(std::fmod(elapsed_, period));
        const float amount = std::clamp(std::min(cycle / .25f, (float(period) - .09f - cycle) / .24f), 0.f, 1.f);
        return amount * amount * (3.f - 2.f * amount);
    }

    // Returns a freshly scored attempt for logging. The visible result persists until the next one.
    // Continuous MIDI practice grades pitch, independent of optical finger evidence.
    bool flowHit=false;
    int skipped=0;
    template<class Mark>
    void playThrough(const Input& input,Mark mark) {
        if(!input.ready || !input.midiOnline || input.reset || phase_!=Phase::Follow || fit) return;
        travel_-=std::clamp(input.delta,0.,.1);
        if(travel_<=-std::min(.15,duration()/2)) {
            if(!flowHit){++skipped;mark(int(step_));}
            travel_+=duration();
            flowHit=missedStep_=retried_=false;
            if(++step_==endShown()){phase_=Phase::Complete;clearInput();return;}
        }
        for(auto e:input.changes) if(e.down) {
            if(!flowHit && e.note==currentNote().midi && travel_<=.15) {
                flowHit=true;
                if(!missedStep_) ++summary_.firstCorrect;
            } else {
                mark(int(step_));
                report(Verdict::WrongKey,e.note,0,Evidence::Midi);
            }
        }
    }
    std::optional<Result> update(const Input& input) {
        trace_.clear();
        rhythm.click=false;
        if (!active() || phase_ == Phase::Complete) return {};
        if(timed()) {
            if(!input.ready || !input.midiOnline || input.reset) {
                rhythm={};step_=0;travel_=3.;return {};
            }
            rhythm.advance(input.delta,input.time,input.changes);
            travel_=std::max(0.,-rhythm.t);
            while(step_<noteCount() && rhythm.t>=elapsedBeat()+duration()) ++step_;
            if(step_==noteCount()) {
                summary_.firstCorrect=summary_.direct=std::max(0,rhythm.onTime-rhythm.extra-(2-rhythm.held));
                summary_.wrongKeys=rhythm.extra;
                phase_=Phase::Complete;
            }
            return {};
        }
        if (!input.ready || input.reset) {
            clearInput();
            if (!input.ready) return {};
        }
        elapsed_ += input.delta;
        if (phase_ == Phase::Watch) {
            if(advanceDemo(0)) skipWatch();
            return {};
        }

        if (approaching()) {
            travel_=std::max(0.,travel_-input.delta);
            if (!approaching()) {
                elapsed_=0;
                last_={};
            }
        }
        if (!input.midiOnline) {
            clearInput();
            return {};
        }

        samples_.push_back({input.time, input.tips, input.pose});
        while (samples_.front().time < input.time - historySeconds)
            samples_.pop_front();
        // Keep pre-contact hand samples, never queue keys played during travel.
        if (approaching()) return {};
        const auto& expected = currentNote();
        if (!input.reset) {
            const auto currentStrike = [&](const auto& change) {
                return change.down && change.receivedAt >= input.time - historySeconds;
            };
            // A new onset during the extra frames belongs to the next decision.
            // Finish this one without borrowing motion from the new strike.
            for (const auto& change:input.changes)
                if (currentStrike(change)) queued_.push_back(change);
            while (!queued_.empty() && !currentStrike(queued_.front())) queued_.pop_front();
            const bool stopEarly=pending_ && !queued_.empty() &&
                queued_.front().receivedAt>=*pending_+.070 && extended_ && !fit;
            if (!stopEarly) {
                for (const auto& change:queued_) {
                    if (change.note != expected.midi) {
                        const int played=change.note;
                        pending_.reset();
                        queued_.clear();
                        return report(Verdict::WrongKey, played, 0, Evidence::Midi);
                    }
                }
                if (!pending_ && !queued_.empty()) pending_=queued_.front().receivedAt;
                queued_.clear();
            }
        }

        if (!pending_ || input.time < *pending_ + .070) return {};
        const bool delayed=extended_ && !fit && queued_.empty() && input.time>=*pending_+.115;
        settleSeconds=delayed ? .115 : .070;
        const auto stroke = (fit || fitted()) ?
            handfit::Stroke::measure(samples_, *pending_, input.key, settleSeconds) : std::nullopt;
        if (fit) {
            const int f=expected.finger-1;
            clearInput();
            if (!stroke || !stroke->plausible(f,input.key)) {
                last_={Verdict::FingerUnclear,expected.midi,expected,0,Evidence::Tracking,{}};
                return {};
            }
            draft.strokes[f]=*stroke;
            last_={};
            elapsed_=0;
            if (++step_==5) {
                draft.ready=true;
                profiles[leftHand()]=draft;
                stored=draft.write(paths[leftHand()]);
                start(exercise_);
            }
            return {};
        }
        auto contact = identifyFinger(input.key, *pending_);
        bool learn=false;
        if (stroke) {
            bool confident=false;
            const int personal=profiles[leftHand()].infer(*stroke,input.key,&confident);
            learn=confident && personal==contact.finger && personal==expected.finger &&
                contact.evidence==Evidence::Contact && !retried_ && !delayed;
            const bool pair = (personal==4 && contact.finger==5) ||
                              (personal==5 && contact.finger==4);
            if (personal && (!contact.finger || pair)) {
                // Preserve a clearly centred competing fingertip.
                if (pair && std::abs(stroke->d[contact.finger-1].x)<input.key.halfWidth*.6f)
                    contact={0,Evidence::Ambiguous,contact.nearest};
                else contact={personal,Evidence::Personal,contact.nearest};
            }
        }
        if (!contact.finger && extended_ && !delayed && queued_.empty()) return {};
        if (expected.finger == 1 || expected.finger == 5 || contact.finger != expected.finger) {
            for (const auto& sample : samples_) {
                const double t = sample.time - *pending_;
                if (t < -.21 || t > settleSeconds) continue;
                auto offsets = sample.tips;
                for (auto& tip : offsets)
                    if (tip) *tip -= OVR::Vector3f{input.key.x, 0, input.key.z};
                trace_.push_back({t, offsets});
            }
        }
        pending_.reset();
        const auto verdict=!contact.finger ? Verdict::FingerUnclear :
            contact.finger==expected.finger ? Verdict::Match : Verdict::WrongFinger;
        const Result match=report(verdict,expected.midi,contact.finger,contact.evidence,contact.nearest);
        if (verdict!=Verdict::Match && strict_) return match;
        if (learn) {
            profiles[leftHand()].blend(contact.finger,*stroke);
            ++summary_.adapted;
        }
        missedStep_=retried_=false;
        if (continuous_ && !fit) {
            travel_=step_+1<endShown() ? duration() : 0.;
            clearInput();
        }
        ++step_;
        elapsed_ = 0;
        if (step_ == endShown()) {
            if (summary_.adapted) stored=profiles[leftHand()].write(paths[leftHand()]);
            phase_ = Phase::Complete;
            clearInput();
        }
        return match;
    }

private:
    static constexpr double secondsPerNote = .85;
    bool strict_=true, extended_=false, continuous_=false;
    double travel_=0;
    size_t drillBegin_=0,drillEnd_=0;
    std::vector<int> trouble_;
    double settleSeconds=.070;
    std::deque<practice::Change> queued_;
    static constexpr double historySeconds = .32;
    static constexpr double contactLeadSeconds = .080;

    struct Sample {
        double time;
        Tips tips;
        handfit::Pose pose;
    };

    bool fit=false, stored=false;
    std::array<handfit::Profile,2> profiles{};
    std::array<std::string,2> paths{};
    handfit::Profile draft{};
    std::deque<Sample> samples_;
    std::optional<double> pending_;
    Score score_;
    struct Song {
        Melody motion;
        std::vector<Note> notes;
    };
    Song tigers, star;
    const Song& song() const { return exercise_==Exercise::Star ? star : tigers; }
    std::vector<Note> leftNotes_;
    Exercise exercise_;
    Phase phase_ = Phase::Off;
    Result last_;
    Summary summary_;
    bool missedStep_ = false;
    bool retried_ = false;
    std::vector<Observation> trace_;
    size_t step_ = 0;
    double elapsed_ = 0;

    void clearInput() {
        queued_.clear();
        samples_.clear();
        pending_.reset();
    }

    Result report(Verdict verdict, int played, int finger, Evidence evidence,
                  std::optional<FingerTrace> nearest = {}) {
        if(continuous_ && !fit && (verdict==Verdict::WrongKey || verdict==Verdict::WrongFinger)) {
            if(trouble_.empty()) trouble_.resize(noteCount());
            ++trouble_[step_];
        }
        // Only a definite error spends the first attempt on this step.
        if (verdict != Verdict::Match && verdict != Verdict::None) retried_ = true;
        switch (verdict) {
            case Verdict::WrongKey:
                ++summary_.wrongKeys;
                missedStep_ = true;
                break;
            case Verdict::WrongFinger:
                ++summary_.wrongFingers;
                ++summary_.missedByFinger[currentNote().finger - 1];
                missedStep_ = true;
                break;
            case Verdict::FingerUnclear:
                ++summary_.unclear;
                break;
            case Verdict::Match:
                if (!retried_) ++summary_.direct;
                retried_ = false;
                if (!missedStep_) ++summary_.firstCorrect;
                missedStep_ = false;
                break;
            case Verdict::None: break;
        }
        last_ = {verdict, played, currentNote(), finger, evidence, nearest};
        return last_;
    }

    const Note& currentNote() const { return scoreNote(step_); }


    struct Contact {
        int finger;
        Evidence evidence;
        std::optional<FingerTrace> nearest;
    };

    // Fallback for a short independent stroke near the front of the key.
    // All five tips must be visible and no other tip may cross this key.
    bool stableMotion(const Key& key, double strike, size_t f) const {
        int run = 0;
        double start = 0, last = 0;
        bool nearStrike = false, qualified = false;
        for (const auto& frame : samples_) {
            if (frame.time < strike - contactLeadSeconds || frame.time > strike + settleSeconds)
                continue;
            for (size_t i = 0; i < frame.tips.size(); ++i) {
                if (!frame.tips[i] || (i != f &&
                    std::abs(frame.tips[i]->x - key.x) <= key.halfWidth + .007f))
                    return false;
            }
            const auto& tip = *frame.tips[f];
            int baselines = 0;
            if (std::abs(tip.x - key.x) <= .90f * key.halfWidth &&
                std::abs(tip.z - key.z) <= key.halfDepth && tip.y >= -.018f && tip.y <= .026f) {
                for (const auto& prior : samples_) {
                    if (prior.time > frame.time - .022) break;
                    if (prior.time < strike - .14 || !prior.tips[f]) continue;
                    const auto delta = *prior.tips[f] - tip;
                    if (std::abs(delta.x) > .005f || std::abs(delta.z) > .008f ||
                        delta.y < .0011f) continue;
                    int peers = 0;
                    for (size_t i = 0; i < frame.tips.size(); ++i) {
                        if (i == f || !prior.tips[i]) continue;
                        const float drop = prior.tips[i]->y - frame.tips[i]->y;
                        if (delta.y - drop >= .001f) ++peers;
                    }
                    if (peers >= 3 && ++baselines == 3) break;
                }
            }
            if (baselines < 3 || frame.time - last > .025) run = 0;
            if (baselines < 3) continue;
            if (!run) {
                start = frame.time;
                nearStrike = false;
            }
            last = frame.time;
            nearStrike |= std::abs(last - strike) <= .040;
            if (++run >= 3 && last - start >= .020 && nearStrike) qualified = true;
        }
        return qualified;
    }

    // A raised left fingertip estimate can cross the MIDI onset before
    // reaching the standard contact band. Require a distinct local stroke.
    bool leftStroke(const Key& key, double strike, size_t f) const {
        int run = 0;
        double last = 0;
        bool found = false;
        for (const auto& frame : samples_) {
            if (frame.time < strike - .040 || frame.time > strike + settleSeconds) continue;
            for (size_t i = 0; i < frame.tips.size(); ++i) {
                if (!frame.tips[i] || (i != f &&
                    std::abs(frame.tips[i]->x - key.x) < key.halfWidth + .003f))
                    return false;
            }
            const auto& tip = *frame.tips[f];
            int support = 0;
            if (std::abs(tip.x - key.x) <= key.halfWidth &&
                std::abs(tip.z - key.z) <= key.halfDepth + .006f &&
                tip.y >= -.018f && tip.y <= .062f) {
                for (const auto& prior : samples_) {
                    if (prior.time > std::min(strike, frame.time - .022)) break;
                    if (prior.time < strike - .14 || !prior.tips[f]) continue;
                    const auto delta = *prior.tips[f] - tip;
                    if (std::abs(delta.x) > .016f || delta.y < .008f) continue;
                    int peers = 0;
                    for (size_t i = 0; i < frame.tips.size(); ++i) {
                        if (i == f || !prior.tips[i]) continue;
                        if (delta.y - (prior.tips[i]->y - frame.tips[i]->y) >= .004f) ++peers;
                    }
                    if (peers >= 3 && ++support == 2) break;
                }
            }
            if (support < 2 || frame.time - last > .025) run = 0;
            if (support < 2) continue;
            last = frame.time;
            if (++run >= 2 && frame.time >= strike) found = true;
        }
        return found;
    }

    // At the first strike the curled left pinky may drift inward as it
    // descends. Require an approach from the key edge and a separate ring finger.
    bool pinkyOnset(const Key& key, double strike) const {
        int run = 0;
        double last = -1;
        bool found = false;
        for (const auto& frame : samples_) {
            const double t = frame.time - strike;
            if (t < -.080 || t > settleSeconds) continue;
            for (const auto& tip : frame.tips) if (!tip) return false;
            const auto& p = *frame.tips[4];
            for (size_t i = 0; i < 4; ++i)
                if (frame.tips[i]->x - key.x < .029f || frame.tips[i]->x - p.x < .009f)
                    return false;
            if (t < 0) continue;
            int support = 0;
            if (p.x >= key.x && p.x - key.x <= .028f &&
                std::abs(p.z - key.z) <= key.halfDepth + .005f &&
                p.y >= -.015f && p.y <= .019f) {
                for (const auto& prior : samples_) {
                    const double dt = prior.time - strike;
                    if (dt < -.080 || dt > -.020) continue;
                    const auto& start = *prior.tips[4];
                    const float drop = start.y - p.y;
                    if (std::abs(start.x - key.x) > key.halfWidth + .007f ||
                        std::abs(start.x - p.x) > .014f || std::abs(start.z - p.z) > .014f ||
                        drop < .014f || drop - (prior.tips[3]->y - frame.tips[3]->y) < .003f)
                        continue;
                    int peers = 0;
                    for (size_t i = 0; i < 4; ++i)
                        if (drop - (prior.tips[i]->y - frame.tips[i]->y) >= .003f) ++peers;
                    if (peers >= 3) ++support;
                }
            }
            if (support < 2 || frame.time - last > .026) run = 0;
            if (support < 2) continue;
            last = frame.time;
            if (++run >= 2) found = true;
        }
        return found;
    }

    // The left pinky often follows the ring finger down. Compare simultaneous
    // samples, independent of the requested finger, and reject a shared drop.
    bool ringStroke(const Key& key, double strike) const {
        int run = 0;
        bool confirmed = false;
        double last = -1;
        for (const auto& frame : samples_) {
            const double t = frame.time - strike;
            if (t < -.100 || t > settleSeconds) continue;
            const auto& tips = frame.tips;
            for (const auto& tip : tips) if (!tip) return false;
            if (t < -.025) continue;
            for (size_t i = 0; i < 3; ++i)
                if (tips[i]->x - key.x <= key.halfWidth + .001f ||
                    (tips[i]->x - tips[3]->x < .010f && tips[i]->y < tips[3]->y + .015f)) return false;
            const auto& ring = *tips[3];
            const auto& pinky = *tips[4];
            if (pinky.x > key.x - .007f || ring.x - pinky.x < .013f) return false;
            int support = 0;
            if (std::abs(ring.x - key.x) <= key.halfWidth &&
                std::abs(ring.z - key.z) <= key.halfDepth + .004f &&
                ring.y >= -.018f && ring.y <= .052f) {
                for (const auto& prior : samples_) {
                    const double dt = prior.time - strike;
                    if (dt < -.100 || dt > -.025 || frame.time - prior.time < .035) continue;
                    const auto& start = *prior.tips[3];
                    const float drop = start.y - ring.y;
                    const bool centered = std::abs(ring.x - key.x) <= .006f &&
                        std::abs(start.x - key.x) <= .006f && pinky.x < key.x - key.halfWidth &&
                        std::abs(start.x - ring.x) < .004f && ring.y <= .045f;
                    if (drop < (centered ? .003f : .006f) || std::abs(start.x - ring.x) > .012f ||
                        std::abs(start.z - ring.z) > .014f ||
                        drop - (prior.tips[4]->y - pinky.y) < .003f) continue;
                    int peers = 0;
                    for (size_t i = 0; i < 3; ++i)
                        if (drop - (prior.tips[i]->y - tips[i]->y) >= .002f) ++peers;
                    if (peers >= 2 || (peers == 1 && centered)) ++support;
                }
            }
            if (support < 2 || frame.time - last > .026) run = 0;
            if (support < 2) continue;
            last = frame.time;
            if (++run >= 2 && t >= 0) confirmed = true;
        }
        return confirmed;
    }

    // A lower pinky can win the contact score while its pad is outside
    // the key. Check both horizontal axes before trusting that decision.
    Evidence ringEdge(const Key& key, double strike) const {
        int conflict = 0, motion = 0;
        double last = -1;
        Evidence result = Evidence::None;
        for (const auto& frame : samples_) {
            const double t = frame.time - strike;
            if (t < -.100 || t > settleSeconds) continue;
            for (const auto& tip : frame.tips) if (!tip) return Evidence::None;
            if (t < -.020) continue;
            const auto& r = *frame.tips[3];
            const auto& p = *frame.tips[4];
            const float px = key.x - p.x;
            const float pz = std::abs(p.z - key.z);
            // Never override a centrally placed pinky or a competing middle finger.
            if (px < .5f * key.halfWidth || r.x - p.x < .012f)
                return Evidence::None;
            for (size_t i = 0; i < 3; ++i)
                if (frame.tips[i]->x - key.x < key.halfWidth &&
                    frame.tips[i]->y < r.y + .010f) return Evidence::None;
            const bool edge = px > key.halfWidth || pz > key.halfDepth + .003f;
            const bool aligned = edge && std::abs(r.x - key.x) <= .8f * key.halfWidth &&
                std::abs(r.z - key.z) <= key.halfDepth + .002f &&
                r.y >= -.015f && r.y <= .055f;
            if (!aligned || frame.time - last > .026) conflict = motion = 0;
            last = frame.time;
            if (!aligned) continue;
            int support = 0;
            for (const auto& prior : samples_) {
                const double dt = prior.time - strike;
                if (dt < -.100 || dt > -.020 || frame.time - prior.time < .035) continue;
                const auto& start = *prior.tips[3];
                const float drop = start.y - r.y;
                if (drop < .005f || std::abs(start.x - r.x) > .009f ||
                    std::abs(start.z - r.z) > .012f ||
                    drop - (prior.tips[4]->y - p.y) < .002f) continue;
                for (size_t i = 0; i < 3; ++i) {
                    if (drop - (prior.tips[i]->y - frame.tips[i]->y) >= .002f) {
                        ++support;
                        break;
                    }
                }
            }
            motion = support >= 2 ? motion + 1 : 0;
            if (++conflict >= 2 && t >= 0) {
                if (motion >= 2) result = Evidence::RingStroke;
                else if (result == Evidence::None) result = Evidence::Ambiguous;
            }
        }
        return result;
    }

    Contact identifyFinger(const Key& key, double strike) const {
        // Use a common, headset-local clock even for MIDI forwarded over Wi-Fi.
        constexpr float widthTolerance = .007f;
        constexpr float depthTolerance = .011f;
        constexpr float scoreMargin = .004f;
        // Ignore one briefly hidden finger only if it was clearly away from
        // the target. Missing tips never supply contact positions.
        std::array<std::optional<double>, 5> lastAway{};
        std::vector<const Sample*> frames;
        bool sawStrike = false;
        // A side-on thumb tip may sit above the pad touching the key.
        // Only use this fallback if the whole strike window is uncontested.
        bool isolatedThumb = true;
        for (const auto& sample : samples_) {
            if (sample.time > strike + settleSeconds) break;
            bool reliable = true;
            int visible = 0;
            for (size_t i = 0; i < sample.tips.size(); ++i) {
                const auto& tip = sample.tips[i];
                if (sample.time >= strike - contactLeadSeconds &&
                    (!tip || (i != 0 && std::abs(tip->x - key.x) <= key.halfWidth + widthTolerance)))
                    isolatedThumb = false;
                if (tip) {
                    ++visible;
                    if (std::abs(tip->x - key.x) > key.halfWidth + .018f)
                        lastAway[i] = sample.time;
                    else
                        lastAway[i].reset();
                } else if (!lastAway[i] || sample.time - *lastAway[i] > .095) {
                    reliable = false;
                }
            }
            if (sample.time < strike - contactLeadSeconds || !reliable || visible < 4) continue;
            frames.push_back(&sample);
            if (std::abs(sample.time - strike) <= .040) sawStrike = true;
        }
        if (frames.size() < 2 || !sawStrike)
            return {0, Evidence::Tracking, {}};

        int thumbFrames = 0;
        bool thumbAtStrike = false;
        int chosen = 0;
        float best = std::numeric_limits<float>::infinity();
        float second = best;
        float nearestCost = best;
        std::optional<FingerTrace> nearest;
        bool tipNearKey = false;
        for (size_t f = 0; f < Tips{}.size(); ++f) {
            int lightFrames = 0;
            bool strongContact = false;
            float firstFrame = std::numeric_limits<float>::infinity(), secondFrame = firstFrame;
            for (const auto* frame : frames) {
                const auto& sample = *frame;
                if (!sample.tips[f]) continue;
                // Require two earlier observations. A single tracking spike
                // must not turn a stationary finger into a strike.
                float highest = -std::numeric_limits<float>::infinity();
                float beforeY = highest;
                int lightBaselines = 0;
                int independentBaselines = 0;
                for (const auto& prior : samples_) {
                    if (prior.time > sample.time - .022) break;
                    if (prior.time < strike - .21 || !prior.tips[f]) continue;
                    const float y = prior.tips[f]->y;
                    beforeY = std::max(beforeY, std::min(highest, y));
                    highest = std::max(highest, y);

                    const float drop = y - sample.tips[f]->y;
                    if (drop < .0013f) continue;
                    // A whole-hand descent can exceed the strong-strike threshold too.
                    int peers = 0;
                    for (size_t i = 0; i < sample.tips.size(); ++i) {
                        if (i == f || !prior.tips[i] || !sample.tips[i]) continue;
                        const float peerDrop = prior.tips[i]->y - sample.tips[i]->y;
                        if (drop - peerDrop >= .001f) ++peers;
                    }
                    if (peers >= 2) {
                        ++independentBaselines;
                        if (prior.time >= strike - .11) ++lightBaselines;
                    }
                }
                const auto offset = *sample.tips[f] - OVR::Vector3f{key.x, 0, key.z};
                const float x = std::abs(offset.x);
                const float z = std::max(0.f, std::abs(offset.z) - key.halfDepth);
                const float distance = x + 1.5f * z + .55f * std::abs(offset.y - .008f);
                const float descent = std::max(0.f, beforeY - offset.y);
                if (distance < nearestCost) {
                    nearest = FingerTrace{static_cast<int>(f) + 1, offset, descent};
                    nearestCost = distance;
                }
                // Retain independent motion, MIDI timing and lateral bounds.
                // Never infer a thumb from the lesson's requested finger.
                if (f == 0 && isolatedThumb && x <= .75f * key.halfWidth && z <= .003f &&
                    offset.y >= -.018f && offset.y <= .046f && lightBaselines >= 2) {
                    ++thumbFrames;
                    if (std::abs(sample.time - strike) <= .040) thumbAtStrike = true;
                }
                if (x > key.halfWidth + widthTolerance || z > depthTolerance ||
                    offset.y < -.028f || offset.y > .043f)
                    continue;
                tipNearKey = true;
                // A small press is eligible only near the centre of the key and its surface.
                const bool centered = x < .65f * key.halfWidth && z < .003f &&
                    offset.y >= -.018f && offset.y <= .026f;
                if (independentBaselines < 2) continue;
                if (descent < .003f) {
                    if (!centered || lightBaselines < 2) continue;
                    ++lightFrames;
                } else {
                    strongContact = true;
                }
                const float frameCost = distance - .5f * std::min(descent, .025f);
                if (frameCost < firstFrame) {
                    secondFrame = firstFrame;
                    firstFrame = frameCost;
                } else {
                    secondFrame = std::min(secondFrame, frameCost);
                }
            }
            if (!std::isfinite(secondFrame) || (!strongContact && lightFrames < 3)) continue;
            const float cost = (firstFrame + secondFrame) / 2;
            if (cost < best) {
                second = best;
                best = cost;
                chosen = static_cast<int>(f) + 1;
            } else {
                second = std::min(second, cost);
            }
        }
        if (!chosen && thumbAtStrike && thumbFrames >= 3)
            return {1, Evidence::ThumbMotion, nearest};
        if (!chosen && tipNearKey) {
            for (size_t f : {size_t(0), size_t(4)})
                if (stableMotion(key, strike, f))
                    return {static_cast<int>(f) + 1, Evidence::StableMotion, nearest};
        }
        if (!chosen && leftHand()) {
            for (size_t f = 0; f < Tips{}.size(); ++f)
                if (leftStroke(key, strike, f))
                    return {static_cast<int>(f) + 1, Evidence::LeftStroke, nearest};
        }
        if (!chosen && leftHand() && step_ == 0 && target() && target()->midi == 48 &&
            pinkyOnset(key, strike))
            return {5, Evidence::PinkyOnset, nearest};
        if (leftHand() && (!chosen || ((chosen == 4 || chosen == 5) &&
            second - best < scoreMargin)) && ringStroke(key, strike))
            return {4, Evidence::RingStroke, nearest};
        if (leftHand() && (chosen == 5 || !chosen)) {
            const auto edge = ringEdge(key, strike);
            if (edge == Evidence::RingStroke) return {4, edge, nearest};
            if (chosen == 5 && edge == Evidence::Ambiguous) return {0, edge, nearest};
        }
        if (!tipNearKey) return {0, Evidence::OutsideKey, nearest};
        if (!chosen) return {0, Evidence::WeakMotion, nearest};
        if (second - best < scoreMargin) return {0, Evidence::Ambiguous, nearest};
        return {chosen, Evidence::Contact, nearest};
    }
};

} // namespace ghost
