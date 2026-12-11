#pragma once

#include "OVR_Math.h"
#include "WaitGate.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <deque>
#include <limits>
#include <optional>

namespace ghost {

struct Note {
    int midi;
    int finger; // 1 thumb, 5 little finger
};

inline constexpr std::array<Note, 5> phrase{{{60, 1}, {62, 2}, {64, 3}, {62, 2}, {60, 1}}};

using Tips = std::array<std::optional<OVR::Vector3f>, 5>;

struct Key {
    float x, z, halfWidth, halfDepth;
};

enum class Phase { Off, Watch, Follow, Complete };
enum class Verdict { None, WrongKey, WrongFinger, FingerUnclear, Match };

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

struct Result {
    Verdict verdict = Verdict::None;
    int played = -1;
    Note expected{-1, 0};
    int finger = 0;
    const char* evidence = "none";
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
    };

    void start() {
        stop();
        phase_ = Phase::Watch;
    }

    void stop() {
        phase_ = Phase::Off;
        elapsed_ = 0;
        step_ = 0;
        last_ = {};
        clearInput();
    }

    Phase phase() const { return phase_; }
    bool active() const { return phase_ != Phase::Off; }
    size_t step() const { return step_; }
    const Result& result() const { return last_; }

    const Note* target() const {
        return (phase_ == Phase::Watch || phase_ == Phase::Follow) ? &phrase[step_] : nullptr;
    }

    float press() const {
        const float cycle = static_cast<float>(std::fmod(elapsed_, secondsPerNote));
        const float amount = std::clamp(std::min(cycle / .25f, (.76f - cycle) / .24f), 0.f, 1.f);
        return amount * amount * (3.f - 2.f * amount);
    }

    // Returns a freshly scored attempt for logging. The visible result persists until the next one.
    std::optional<Result> update(const Input& input) {
        if (!active() || phase_ == Phase::Complete) return {};
        if (!input.ready || input.reset) {
            clearInput();
            if (!input.ready) return {};
        }
        elapsed_ += input.delta;
        if (phase_ == Phase::Watch) {
            if (elapsed_ >= secondsPerNote * phrase.size()) {
                phase_ = Phase::Follow;
                step_ = 0;
                elapsed_ = 0;
            } else {
                step_ = static_cast<size_t>(elapsed_ / secondsPerNote);
            }
            return {};
        }

        if (!input.midiOnline) {
            clearInput();
            return {};
        }

        samples_.push_back({input.time, input.tips});
        while (samples_.front().time < input.time - historySeconds)
            samples_.pop_front();
        if (!input.reset) {
            const auto currentStrike = [&](const auto& change) {
                return change.down && change.receivedAt >= input.time - historySeconds;
            };
            // Reject any extra strike in this MIDI batch before considering a match.
            for (const auto& change : input.changes) {
                if (currentStrike(change) && change.note != phrase[step_].midi) {
                    pending_.reset();
                    return report(Verdict::WrongKey, change.note, 0, "midi");
                }
            }
            for (const auto& change : input.changes) {
                if (currentStrike(change) && !pending_)
                    pending_ = change.receivedAt;
            }
        }

        if (!pending_ || input.time < *pending_ + settleSeconds) return {};
        const auto contact = identifyFinger(input.key, *pending_);
        pending_.reset();
        if (contact.finger == 0)
            return report(Verdict::FingerUnclear, phrase[step_].midi, 0, contact.evidence);
        if (contact.finger != phrase[step_].finger)
            return report(Verdict::WrongFinger, phrase[step_].midi, contact.finger, contact.evidence);

        const Result match = report(Verdict::Match, phrase[step_].midi, contact.finger, contact.evidence);
        ++step_;
        elapsed_ = 0;
        clearInput();
        if (step_ == phrase.size()) phase_ = Phase::Complete;
        return match;
    }

private:
    static constexpr double secondsPerNote = .85;
    static constexpr double settleSeconds = .060;
    static constexpr double historySeconds = .25;

    struct Sample {
        double time;
        Tips tips;
    };

    std::deque<Sample> samples_;
    std::optional<double> pending_;
    Phase phase_ = Phase::Off;
    Result last_;
    size_t step_ = 0;
    double elapsed_ = 0;

    void clearInput() {
        samples_.clear();
        pending_.reset();
    }

    Result report(Verdict verdict, int played, int finger, const char* evidence) {
        last_ = {verdict, played, phrase[step_], finger, evidence};
        return last_;
    }

    struct Contact {
        int finger;
        const char* evidence;
    };

    Contact identifyFinger(const Key& key, double strike) const {
        // Use a common, headset-local clock even for MIDI forwarded over Wi-Fi.
        constexpr float tolerance = .007f;
        constexpr float minDescent = .003f;
        constexpr float scoreMargin = .004f;
        int chosen = 0;
        float best = std::numeric_limits<float>::infinity();
        float second = best;
        bool handSeen = false, tipNearKey = false;
        for (size_t f = 0; f < Tips{}.size(); ++f) {
            float beforeY = -std::numeric_limits<float>::infinity();
            float cost = std::numeric_limits<float>::infinity();
            int contacts = 0;
            for (const auto& sample : samples_) {
                if (!sample.tips[f]) continue;
                const auto& position = *sample.tips[f];
                const double t = sample.time - strike;
                if (t >= -.150 && t <= -.035)
                    beforeY = std::max(beforeY, position.y);
                // A missing competitor near the strike makes a wrong-finger verdict unreliable.
                if (t < -.045 || t > settleSeconds ||
                    !std::all_of(sample.tips.begin(), sample.tips.end(),
                                 [](const auto& tip) { return tip.has_value(); }))
                    continue;
                handSeen = true;
                const float x = std::abs(position.x - key.x);
                const float z = std::max(0.f, std::abs(position.z - key.z) - key.halfDepth);
                if (x > key.halfWidth + tolerance || z > tolerance ||
                    position.y < -.025f || position.y > .035f)
                    continue;
                tipNearKey = true;
                const float descent = beforeY - position.y;
                if (descent < minDescent) continue;
                ++contacts;
                cost = std::min(cost, x + 1.5f * z + .55f * std::abs(position.y - .008f)
                                             - .50f * std::min(descent, .025f));
            }
            if (contacts < 2) continue;
            if (cost < best) {
                second = best;
                best = cost;
                chosen = static_cast<int>(f) + 1;
            } else {
                second = std::min(second, cost);
            }
        }
        if (!handSeen) return {0, "tracking"};
        if (!tipNearKey) return {0, "outside_key"};
        if (!chosen) return {0, "weak_motion"};
        if (second - best < scoreMargin) return {0, "multiple_fingers"};
        return {chosen, "contact"};
    }
};

} // namespace ghost
