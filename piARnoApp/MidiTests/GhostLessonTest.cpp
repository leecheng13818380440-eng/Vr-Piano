#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include <cassert>
#include <iostream>

namespace {
using ghost::Phase;
using ghost::Verdict;
using ghost::Evidence;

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
    assert(!practice.frame(.020, {}, {{62, true, practice.time - 1}}));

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
    assert(result->evidence == Evidence::Tracking);
    result = practice.strike(60, 1, true);
    assert(result && result->verdict == Verdict::FingerUnclear);
    assert(result->evidence == Evidence::Ambiguous);
    result = practice.strike(60, 1, false, true);
    assert(result && result->verdict == Verdict::FingerUnclear);
    assert(!practice.strike(60, 1, false, false, true));

    ghost::Tips still;
    for (size_t i = 0; i < still.size(); ++i)
        still[i] = OVR::Vector3f{.024f * i, .008f, .04f};
    for (int i = 0; i < 7; ++i) assert(!practice.frame(.020, still));
    assert(!practice.frame(.010, still, {{60, true, practice.time + .010}}));
    assert(practice.lesson.checkingFinger());
    result = practice.frame(.080, still);
    assert(result && result->verdict == Verdict::FingerUnclear);
    assert(result->evidence == Evidence::WeakMotion);
    assert(result->nearest && result->nearest->descent == 0);
    assert(!practice.lesson.checkingFinger());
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
    ghost::Tips offset = still;
    for (auto& tip : offset) tip->x += .025f;
    for (int i = 0; i < 7; ++i) assert(!practice.frame(.020, offset));
    assert(!practice.frame(.010, offset, {{60, true, practice.time + .010}}));
    result = practice.frame(.080, offset);
    assert(result && result->verdict == Verdict::FingerUnclear && result->evidence == Evidence::OutsideKey);
    assert(result->nearest && result->nearest->offset.x > .024f);

    auto light = still;
    light[0]->y += .0022f;
    for (int i = 0; i < 8; ++i) assert(!practice.frame(.020, light));
    assert(!practice.frame(.010, light, {{60, true, practice.time + .010}}));
    assert(practice.lesson.checkingFinger());
    for (int i = 0; i < 3; ++i) assert(!practice.frame(.016, still));
    result = practice.frame(.032, still);
    assert(result && result->verdict == Verdict::Match && result->finger == 1);

    practice.lesson.stop();
    assert(practice.lesson.phase() == Phase::Off && !practice.lesson.active());
    std::cout << "PASS ghost verdicts, visible pending strike, adjacent key rejection, light contact and five matches\n";
}
