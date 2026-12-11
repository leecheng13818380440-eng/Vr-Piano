#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include <cassert>
#include <iostream>

namespace {
using ghost::Phase;
using ghost::Verdict;

class Practice {
public:
    ghost::Lesson lesson;

    std::optional<ghost::Result> frame(
        double delta, const ghost::Tips& tips = {}, const std::vector<practice::Change>& midi = {},
        bool ready = true, bool online = true, bool reset = false) {
        time += delta;
        return lesson.update({time, delta, ready, online, reset, key(), tips, midi});
    }

    void watch() {
        lesson.start();
        for (int i = 0; i < 100; ++i)
            assert(!frame(.05, {}, {{62, true, time}}, false));
        assert(lesson.phase() == Phase::Watch && lesson.step() == 0);
        for (int i = 0; i < 86; ++i)
            assert(!frame(.05, {}, {{62, true, time}}, true, false));
        assert(lesson.phase() == Phase::Follow && lesson.step() == 0);
    }

    std::optional<ghost::Result> strike(int midi, int finger, bool ambiguous = false,
                                         bool occluded = false, bool reset = false) {
        ghost::Tips tips{};
        const auto target = key();
        if (finger != 0) {
            for (size_t i = 0; i < tips.size(); ++i)
                tips[i] = OVR::Vector3f{target.x + .040f + .02f * i, .035f, .040f};
            tips[finger - 1]->x = target.x - (ambiguous ? .004f : 0.f);
            if (ambiguous) tips[1]->x = target.x + .004f;
            if (occluded) tips.back().reset();
        }
        for (int i = 0; i < 7; ++i) assert(!frame(.020, tips));
        if (finger != 0) tips[finger - 1]->y = .008f;
        if (ambiguous) tips[1]->y = .008f;
        const double strikeTime = time + .010;
        auto result = frame(.010, tips, {{midi, true, strikeTime}});
        for (int i = 0; i < 4; ++i) {
            if (auto later = frame(.020, tips, {}, true, true, reset && i == 0)) {
                assert(!result);
                result = later;
            }
        }
        assert(!frame(.02, {}, {{midi, false, time}}));
        return result;
    }

    double time = 10;

private:
    ghost::Key key() const {
        const auto* target = lesson.target();
        float x = target ? (target->midi - 60) / 2 * .0236f : 0.f;
        return {x, 0, .01155f, .068f};
    }
};
}

int main() {
    Practice practice;
    practice.watch();

    // Pitch is independent of the camera. A simultaneous extra note also fails this attempt.
    auto result = practice.strike(62, 0);
    assert(result && result->verdict == Verdict::WrongKey && result->played == 62);
    auto chord = practice.frame(.020, {}, {{60, true, practice.time}, {61, true, practice.time}});
    assert(chord && chord->verdict == Verdict::WrongKey && chord->played == 61);

    result = practice.strike(60, 2);
    assert(result && result->verdict == Verdict::WrongFinger && result->finger == 2);
    assert(result->expected.midi == 60 && result->expected.finger == 1);

    result = practice.strike(60, 0);
    assert(result && result->verdict == Verdict::FingerUnclear);
    result = practice.strike(60, 1, true);
    assert(result && result->verdict == Verdict::FingerUnclear);
    result = practice.strike(60, 1, false, true);
    assert(result && result->verdict == Verdict::FingerUnclear);
    assert(!practice.strike(60, 1, false, false, true));
    assert(practice.lesson.step() == 0);

    for (size_t i = 0; i < ghost::phrase.size(); ++i) {
        const auto note = ghost::phrase[i];
        assert(practice.lesson.target()->midi == note.midi);
        result = practice.strike(note.midi, note.finger);
        assert(result && result->verdict == Verdict::Match && result->finger == note.finger);
        assert(practice.lesson.step() == i + 1);
    }
    assert(practice.lesson.phase() == Phase::Complete && !practice.lesson.target());
    practice.watch();
    practice.lesson.stop();
    assert(practice.lesson.phase() == Phase::Off && !practice.lesson.active());
    std::cout << "PASS ghost watch, wrong pitch, wrong finger, unclear tracking, calibration reset and five matches\n";
}
