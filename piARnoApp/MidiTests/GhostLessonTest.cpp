#include "../XrSamples/XrPassthrough/Src/GhostLesson.h"
#include "../XrSamples/XrPassthrough/Src/LessonHistory.h"
#include <cassert>
#include <iostream>
#include <fstream>

namespace {
using ghost::Phase;
using ghost::Verdict;
using ghost::Evidence;
using ghost::Exercise;

class Practice {
public:
    ghost::Lesson lesson;

    std::optional<ghost::Result> frame(
        double delta, const ghost::Tips& tips = {}, const std::vector<practice::Change>& midi = {},
        bool ready = true, bool online = true, bool reset = false) {
        time += delta;
        return lesson.update({time, delta, ready, online, reset, key(), tips, midi});
    }

    void watch(Exercise exercise = Exercise::ThreeFingers) {
        lesson.start(exercise);
        for (int i = 0; i < 100; ++i)
            assert(!frame(.05, {}, {{62, true, time}}, false));
        assert(lesson.phase() == Phase::Watch && lesson.step() == 0);
        size_t watched = 0;
        for (int i = 0; i < 200 && lesson.phase() == Phase::Watch; ++i) {
            assert(lesson.scoreNote(lesson.step()).midi==lesson.target()->midi);
            assert(lesson.scoreElapsed()>=0 && lesson.scoreElapsed()<lesson.scoreDuration(lesson.step()));
            watched = std::max(watched, lesson.step() + 1);
            assert(!frame(.05, {}, {{62, true, time}}, true, false));
        }
        assert(watched == lesson.noteCount());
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

// Simulate a MIDI strike with a controlled change in tracked positions.
ghost::Result checkMotion(float drop, int finger, int hidden, bool common, bool spike) {
    Practice trial;
    trial.watch();
    ghost::Tips tips;
    for (int i=0; i<5; ++i)
        tips[i] = OVR::Vector3f{.024f * (i-finger), .010f, .040f};
    for (int i=0; i<8; ++i) {
        tips[finger]->y = spike && i==6 ? .030f : .010f;
        assert(!trial.frame(.016,tips));
    }
    if (hidden >= 0) tips[hidden].reset();
    for (int i=0; i<5; ++i)
        if (tips[i] && (common || i==finger)) tips[i]->y -= drop;
    assert(!trial.frame(.012,tips,{{60,true,trial.time+.012}}));
    for (int i=0; i<4; ++i) assert(!trial.frame(.016,tips));
    auto result = trial.frame(.016,tips);
    assert(result);
    const auto& trace = trial.lesson.trace();
    assert(!trace.empty() && trace.front().time < 0 && trace.back().time > 0);
    assert(trace.front().time >= -.21 && trace.back().time <= .070);
    if (hidden >= 0) assert(!trace.back().tips[hidden]);
    assert(trial.lesson.step() == (result->verdict == Verdict::Match ? 1 : 0));
    assert(trial.lesson.scoreElapsed()==0);
    assert(trial.lesson.scoreNote(trial.lesson.step()).midi==trial.lesson.target()->midi);
    return *result;
}

// Synthetic observations near the front of a white key, in piano coordinates.
ghost::Result highThumb(float x, float height, float drop, bool common = false,
                        bool nearby = false, bool hidden = false, bool indexStrike = false,
                        int contactFrames = 5, bool expectIndex = false) {
    Practice trial;
    trial.watch();
    if (expectIndex) assert(trial.strike(60, 1)->verdict == Verdict::Match);
    const float center = expectIndex ? .0236f : 0.f;
    ghost::Tips tips;
    for (int i = 0; i < 5; ++i)
        tips[i] = OVR::Vector3f{center + .024f*i, height + drop, .067f};
    tips[0]->x += x;
    if (nearby || indexStrike) tips[1]->x = center;
    for (int i = 0; i < 8; ++i) assert(!trial.frame(.016, tips));
    auto down = tips;
    for (int i = 0; i < 5; ++i)
        if (!i || common) down[i]->y -= drop;
    if (hidden) down[1].reset();
    if (indexStrike) down[1]->y = .008f;
    assert(!trial.frame(.012, down, {{expectIndex ? 62 : 60, true, trial.time + .012}}));
    for (int i = 1; i < 5; ++i)
        assert(!trial.frame(.016, i < contactFrames ? down : tips));
    auto result = trial.frame(.016, tips);
    assert(result);
    return *result;
}

ghost::Result leftTest(int finger, bool together, bool adjacent, bool hidden, float height) {
    Practice t;
    assert(t.lesson.loadScore("64 3 1 | 60 1 1"));
    t.watch(Exercise::LeftFirst);
    ghost::Tips tips;
    for (int i = 0; i < 5; ++i)
        tips[i] = OVR::Vector3f{-.0944f + .024f * (finger-1-i), height + .018f, .05f};
    if (adjacent) tips[0]->x = -.0944f;
    for (int i = 0; i < 8; ++i) assert(!t.frame(.016, tips));
    for (int i = 0; i < 5; ++i)
        if (together || i == finger-1) tips[i]->y = height;
    if (hidden) tips[2].reset();
    assert(!t.frame(.012, tips, {{52, true, t.time + .012}}));
    for (int i = 0; i < 4; ++i) assert(!t.frame(.016, tips));
    return t.frame(.016, tips).value();
}

void checkCourse(const std::string& text) {
    ghost::Score score;
    assert(!score.load("60 1 1 | 62 1 1"));
    assert(!score.load("60 1 1 | 62 2 0"));
    assert(!score.load("60 1 1 |"));
    assert(!score.load("60 1 1 | 62 2 1 | 64 3 1"));
    assert(score.load(text) && score.split == 14 && score.notes.size() == 28);
    for (auto mode : {Exercise::Full, Exercise::First, Exercise::Second}) {
        Practice trial;
        auto& lesson = trial.lesson;
        assert(lesson.loadScore(text));
        lesson.start(mode);
        assert(!lesson.loadScore(text));
        const size_t start = mode == Exercise::Second ? 14 : 0;
        assert(lesson.noteCount() == (mode == Exercise::Full ? 28 : 14));
        for (size_t i = 0; i < lesson.noteCount(); ++i) {
            const auto note = score.notes[start + i];
            assert(lesson.phase() == Phase::Watch && lesson.step() == i);
            assert(lesson.target()->midi == note.midi && lesson.target()->finger == note.finger);
            assert(!trial.frame(.85 * note.beats - .02));
            assert(lesson.step() == i && lesson.phase() == Phase::Watch);
            assert(!trial.frame(i == 0 ? .03 : .02));
        }
        assert(lesson.phase() == Phase::Follow && lesson.step() == 0);
        assert(trial.strike(66, 0)->verdict == Verdict::WrongKey);
        assert(trial.strike(score.notes[start].midi, 5)->verdict == Verdict::WrongFinger);
        for (size_t i = 0; i < lesson.noteCount(); ++i) {
            const auto note = score.notes[start + i];
            assert(lesson.step() == i && lesson.target()->midi == note.midi);
            assert(trial.strike(note.midi, note.finger)->verdict == Verdict::Match);
        }
        assert(lesson.phase() == Phase::Complete && !lesson.target());
        assert(lesson.summary().firstCorrect == int(lesson.noteCount()) - 1);
        lesson.start(mode);
        assert(!lesson.step() && !lesson.summary().wrongKeys && !lesson.summary().wrongFingers);
    }
    for (auto mode : {Exercise::LeftFull, Exercise::LeftFirst, Exercise::LeftSecond}) {
        Practice trial;
        auto& lesson = trial.lesson;
        assert(lesson.loadScore(text));
        lesson.start(mode);
        assert(lesson.leftHand() && lesson.thumbMidi() == 55 && lesson.demoSide() == 2);
        const size_t start = mode == Exercise::LeftSecond ? 14 : 0;
        assert(lesson.noteCount() == (mode == Exercise::LeftFull ? 28 : 14));
        constexpr int keysFromThumb[] = {55, 53, 52, 50, 48};
        for (size_t i = 0; i < lesson.noteCount(); ++i) {
            const auto right = score.notes[start + i];
            const auto* n = lesson.target();
            assert(lesson.phase() == Phase::Watch && lesson.step() == i);
            assert(n && n->midi == right.midi - 12 && n->finger == 6 - right.finger);
            assert(n->midi == keysFromThumb[n->finger - 1] && n->beats == right.beats);
            assert(!trial.frame(.85 * right.beats + .0001));
        }
        assert(lesson.phase() == Phase::Follow);
        const auto first = *lesson.target();
        assert(trial.strike(first.midi + 12, first.finger)->verdict == Verdict::WrongKey);
        assert(trial.strike(first.midi, 1)->verdict == Verdict::WrongFinger);
        assert(trial.strike(first.midi, 0)->verdict == Verdict::FingerUnclear);
        for (size_t i = 0; i < lesson.noteCount(); ++i) {
            const auto right = score.notes[start + i];
            assert(lesson.step() == i);
            assert(trial.strike(right.midi - 12, 6 - right.finger)->verdict == Verdict::Match);
        }
        assert(lesson.phase() == Phase::Complete && lesson.summary().wrongFingers == 1);
        lesson.start(Exercise::First);
        assert(!lesson.leftHand() && lesson.thumbMidi() == 60 && lesson.demoSide() == 1);
        assert(lesson.target()->midi == 60 && lesson.target()->finger == 1);
    }
    std::cout << "PASS left hand 28/14/14, mirrored fingering, octave, tracking and right-hand reset\n";
    std::cout << "PASS Footsteps 28/14/14 notes, timing, wrong key/finger and replay\n";
}

void checkHistory(const std::string& directory, bool reload) {
    const auto path = directory + "/ghost-history-test.v1";
    ghost::History history;
    history.open(path);
    if (reload) {
        assert(history.rows().size() == 100);
        assert(history.latest(ghost::Exercise::ThreeFingers)==0);
        assert(history.latest(ghost::Exercise::LeftFull)==-1);
        assert(history.rows().front().timestamp == 1101 && history.rows().back().timestamp == 1002);
        assert(history.rows().front().direct == 3);
        std::cout << "PASS history reopened in new process\n";
        return;
    }
    Practice trial;
    trial.watch();
    const auto before = history.encode();
    history.finish(trial.lesson, 999);
    assert(history.encode() == before);
    assert(trial.strike(62, 2)->verdict == Verdict::WrongKey);
    for (auto note : ghost::threeFingerPhrase) {
        if (trial.lesson.step() == 1)
            assert(trial.strike(note.midi, 0)->verdict == Verdict::FingerUnclear);
        assert(trial.strike(note.midi, note.finger)->verdict == Verdict::Match);
    }
    ghost::History noPath;
    noPath.finish(trial.lesson, 1000);
    assert(!noPath.saved() && noPath.rows().size() == 1);
    for (int i = 0; i < 102; ++i) {
        history.finish(trial.lesson, 1000+i);
        assert(history.saved());
    }
    const auto& r = history.rows().front();
    assert(r.count == 5 && r.first == 4 && r.direct == 3 && r.unclear == 1 && r.keys == 1);
    assert(history.rows().size() == 100);
    std::ofstream(path + ".tmp") << "interrupted";
    ghost::History restored;
    restored.open(path);
    assert(restored.encode() == history.encode());
    Practice left;
    assert(left.lesson.loadScore("60 1 1 | 64 3 1"));
    left.watch(Exercise::LeftSecond);
    assert(left.strike(52, 3)->verdict == Verdict::Match);
    restored.finish(left.lesson, 1102);
    restored.open(path);
    assert(restored.rows().front().exercise == Exercise::LeftSecond);
    assert(restored.rows()[1].exercise == Exercise::ThreeFingers);
    // Restore the original fixture used for the separate process check.
    std::ofstream(path) << history.encode();
    std::cout << "PASS history retention, retry counts, partial write and failed save\n";
}

int main(int argc, char** argv) {
    {
        Practice p;
        auto& l=p.lesson;
        l.practiceMode(true,true);
        l.start(Exercise::Thumb);
        assert(l.thumbCapture()==104.);
        l.skipWatch();
        assert(l.thumbCapture()==101.);
        for(int onset:{104,111,118,126,133,140,146}) {
            assert(l.approaching());
            const auto before=l.thumbCapture();
            p.frame(.1,{}, {},false);
            assert(l.thumbCapture()==before);
            p.frame(.25);
            assert(*l.thumbCapture()>*before && *l.thumbCapture()<onset);
            for(int i=0;i<25;i++)p.frame(.05);
            assert(l.thumbCapture()==onset);
            if(onset==126) {
                assert(p.strike(63,1)->verdict==Verdict::WrongKey);
                assert(l.thumbCapture()==126.);
            }
            auto hit=p.strike(l.target()->midi,l.target()->finger);
            assert(hit && hit->verdict==Verdict::Match);
        }
        assert(!l.thumbCapture() && l.phase()==Phase::Complete);
        l.start(Exercise::Thumb);
        assert(l.restorePhrase(4) && l.thumbCapture()==123.);
        l.seekPractice(3,Phase::Follow);
        assert(l.thumbCapture()==126.);
        l.beginFit();
        assert(!l.thumbCapture());
        l.start(Exercise::Scale);
        assert(!l.thumbCapture());
    }

    if (argc > 2) {
        checkHistory(argv[2], argc > 3);
        if (argc > 3) return 0;
    }
    if (argc > 1) {
        std::ifstream file(argv[1]);
        assert(file);
        checkCourse(std::string(std::istreambuf_iterator<char>(file), {}));
    }
    // Three independent pre-strike baselines and sustained visible contact.
    const auto thumb = highThumb(.009f, .016f, .0012f);
    assert(thumb.verdict == Verdict::Match && thumb.evidence == Evidence::StableMotion);
    assert(highThumb(.011f, .016f, .0012f).verdict == Verdict::FingerUnclear);
    assert(highThumb(.009f, .016f, .0012f, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(.009f, .016f, .0012f, false, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(.009f, .016f, .0012f, false, false, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(.009f, .016f, .0012f, false, false, false, true).verdict == Verdict::WrongFinger);
    assert(highThumb(.009f, .016f, .0012f, false, false, false, false, 2).verdict == Verdict::FingerUnclear);
    assert(highThumb(.009f, .016f, .0012f, false, false, false, false, 5, true).verdict == Verdict::WrongFinger);
    auto pinky = checkMotion(.0012f, 4, -1, false, false);
    assert(pinky.finger == 5 && pinky.verdict == Verdict::WrongFinger && pinky.evidence == Evidence::StableMotion);
    assert(checkMotion(.0012f, 4, -1, true, false).verdict == Verdict::FingerUnclear);
    assert(checkMotion(.0005f, 4, -1, false, false).verdict == Verdict::FingerUnclear);
    assert(checkMotion(.0012f, 4, 3, false, false).verdict == Verdict::FingerUnclear);
    // A high ring-tip estimate with a nearby pinky defeats ordinary contact.
    auto ring = [](bool hidden, bool coupled, bool stationary, bool contested) {
        Practice test;
        assert(test.lesson.loadScore("62 2 1 | 64 3 1"));
        test.watch(Exercise::LeftFirst);
        ghost::Tips tips{};
        const float x = -5 * .0236f;
        for (int i = 0; i < 5; ++i)
            tips[i] = OVR::Vector3f{x + (3-i)*.020f, .061f, .050f};
        tips[4]->x = x - .014f;
        if (contested) tips[2]->x = x + .006f;
        for (int i = 0; i < 8; ++i) test.frame(.014, tips);
        if (!stationary) tips[3]->y = .049f;
        if (coupled) tips[4]->y = .049f;
        if (hidden) tips[4].reset();
        test.frame(.014, tips, {{50, true, test.time + .014}});
        for (int i = 0; i < 6; ++i)
            if (auto r = test.frame(.014, tips)) return *r;
        std::abort();
    };
    assert(ring(false,false,false,false).evidence == Evidence::RingStroke);
    assert(ring(true,false,false,false).verdict == Verdict::FingerUnclear);
    assert(ring(false,true,false,false).verdict == Verdict::FingerUnclear);
    assert(ring(false,false,true,false).verdict == Verdict::FingerUnclear);
    assert(ring(false,false,false,true).verdict == Verdict::FingerUnclear);
    // Both tips descend. Only the ring finger is over the key, but its
    // estimated height is above the ordinary contact band.
    auto edgeTrial = [](float ringDrop, float pinkyX, bool hidden) {
        Practice test;
        assert(test.lesson.loadScore("62 2 1 | 64 3 1"));
        test.watch(Exercise::LeftFirst);
        ghost::Tips tips{};
        const float x = -5 * .0236f;
        for (int i = 0; i < 5; ++i)
            tips[i] = OVR::Vector3f{x + (3-i)*.024f, .060f, .050f};
        tips[4] = OVR::Vector3f{x + pinkyX, .036f, .074f};
        for (int i = 0; i < 8; ++i) test.frame(.014, tips);
        tips[3]->y -= ringDrop;
        tips[4]->y -= .009f;
        if (hidden) tips[3].reset();
        test.frame(.014, tips, {{50, true, test.time + .014}});
        for (int i = 0; i < 6; ++i)
            if (auto r = test.frame(.014, tips)) return *r;
        std::abort();
    };
    const auto recovered = edgeTrial(.014f, -.015f, false);
    assert(recovered.verdict == Verdict::Match && recovered.evidence == Evidence::RingStroke);
    assert(edgeTrial(.009f, -.015f, false).verdict == Verdict::FingerUnclear);
    assert(edgeTrial(.014f, -.015f, true).verdict != Verdict::Match);
    assert(edgeTrial(.014f, .000f, false).verdict == Verdict::WrongFinger);
    Practice wrongPinky;
    assert(wrongPinky.lesson.loadScore("62 2 1 | 64 3 1"));
    wrongPinky.watch(Exercise::LeftFirst);
    assert(wrongPinky.strike(50, 5)->verdict == Verdict::WrongFinger);

    auto opening = [](bool hidden, bool together, bool contested, bool stationary) {
        Practice test;
        assert(test.lesson.loadScore("60 1 1 | 64 3 1"));
        test.watch(Exercise::LeftFirst);
        ghost::Tips tips{};
        const float x = -6 * .0236f;
        for (int i = 0; i < 5; ++i)
            tips[i] = OVR::Vector3f{x + .016f + (4-i)*.020f, .037f, .060f};
        if (contested) tips[3]->x = x + .013f;
        for (int i = 0; i < 7; ++i) test.frame(.014, tips);
        tips[4]->x = x + .024f;
        if (!stationary) tips[4]->y = .010f;
        if (together) for (auto& tip : tips) tip->y = .010f;
        if (hidden) tips[3].reset();
        test.frame(.014, tips, {{48, true, test.time + .014}});
        for (int i = 0; i < 6; ++i)
            if (auto r = test.frame(.014, tips)) return *r;
        std::abort();
    };
    assert(opening(false,false,false,false).evidence == Evidence::PinkyOnset);
    assert(opening(true,false,false,false).verdict == Verdict::FingerUnclear);
    assert(opening(false,true,false,false).verdict == Verdict::FingerUnclear);
    assert(opening(false,false,true,false).verdict == Verdict::FingerUnclear);
    assert(opening(false,false,false,true).verdict == Verdict::FingerUnclear);

    const auto raised = leftTest(3, false, false, false, .052f);
    assert(raised.verdict == Verdict::Match && raised.evidence == Evidence::LeftStroke);
    assert(leftTest(4, false, false, false, .052f).verdict == Verdict::WrongFinger);
    assert(leftTest(3, true, false, false, .052f).verdict == Verdict::FingerUnclear);
    assert(leftTest(3, false, true, false, .052f).verdict == Verdict::FingerUnclear);
    assert(leftTest(3, false, false, true, .052f).verdict == Verdict::FingerUnclear);
    assert(leftTest(3, false, false, false, .065f).verdict == Verdict::FingerUnclear);
    auto lightThumb = highThumb(-.003f, .037f, .0015f);
    assert(lightThumb.verdict == Verdict::Match && lightThumb.evidence == Evidence::ThumbMotion);
    assert(highThumb(.008f, .045f, .012f).verdict == Verdict::Match);
    assert(highThumb(.008f, .047f, .012f).verdict == Verdict::FingerUnclear);
    assert(highThumb(.018f, .037f, .0015f).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0005f).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0015f, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0015f, false, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0015f, false, false, true).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0015f, false, false, false, true).verdict == Verdict::WrongFinger);
    assert(highThumb(0, .037f, .0015f, false, false, false, false, 2).verdict == Verdict::FingerUnclear);
    assert(highThumb(0, .037f, .0015f, false, false, false, false, 5, true).verdict == Verdict::WrongFinger);
    assert(checkMotion(.0015f,0,4,false,false).verdict == Verdict::Match);
    assert(checkMotion(.0015f,1,4,false,false).verdict == Verdict::WrongFinger);
    assert(checkMotion(.0015f,0,-1,true,false).verdict == Verdict::FingerUnclear);
    assert(checkMotion(0,0,-1,false,true).verdict == Verdict::FingerUnclear);
    assert(checkMotion(.008f,0,0,false,false).verdict == Verdict::FingerUnclear);
    assert(checkMotion(.008f,0,1,false,false).verdict == Verdict::FingerUnclear);

    assert(checkMotion(.008f,0,-1,true,false).verdict == Verdict::FingerUnclear);
    assert(checkMotion(.008f,0,-1,false,false).verdict == Verdict::Match);
    Practice fifth;
    assert(fifth.lesson.loadScore("67 5 1 | 60 1 1"));
    fifth.lesson.start(Exercise::First);
    assert(!fifth.frame(.86));
    ghost::Tips spread;
    for (int i = 0; i < 5; ++i)
        spread[i] = OVR::Vector3f{.0236f * (i - 1), .017f, .040f};
    for (int i = 0; i < 8; ++i) assert(!fifth.frame(.016, spread));
    spread[4]->y -= .0012f;
    assert(!fifth.frame(.012, spread, {{67, true, fifth.time + .012}}));
    for (int i = 0; i < 4; ++i) assert(!fifth.frame(.016, spread));
    auto last = fifth.frame(.016, spread);
    assert(last && last->verdict == Verdict::Match && last->evidence == Evidence::StableMotion);
    assert(fifth.lesson.phase() == Phase::Complete && fifth.lesson.summary().direct == 1);
    assert(!fifth.lesson.trace().empty());
    fifth.lesson.start(Exercise::First);
    assert(fifth.lesson.trace().empty() && !fifth.lesson.summary().direct);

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

    const auto& score = practice.lesson.summary();
    assert(score.wrongKeys == 2 && score.wrongFingers == 1 && score.unclear == 4);
    assert(score.reviewFinger() == 1 && score.firstCorrect == 0);
    for (size_t i = 0; i < ghost::threeFingerPhrase.size(); ++i) {
        const auto note = ghost::threeFingerPhrase[i];
        assert(practice.lesson.target()->midi == note.midi);
        result = practice.strike(note.midi, note.finger);
        assert(result && result->verdict == Verdict::Match && result->finger == note.finger);
        assert(practice.lesson.step() == i + 1);
    }
    assert(practice.lesson.phase() == Phase::Complete && !practice.lesson.target());
    assert(score.firstCorrect == 4);
    practice.watch();
    assert(!score.reviewFinger() && !score.wrongKeys && !score.wrongFingers && !score.unclear && !score.firstCorrect);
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

    assert(score.firstCorrect == 1 && score.unclear == 1 && score.direct == 0);
    practice.lesson.stop();
    assert(practice.lesson.phase() == Phase::Off && !practice.lesson.active());

    practice.watch(Exercise::FiveFingers);
    constexpr std::array<int, 9> fiveFingerNotes{60, 62, 64, 65, 67, 65, 64, 62, 60};
    constexpr std::array<int, 9> fingers{1, 2, 3, 4, 5, 4, 3, 2, 1};
    assert(practice.lesson.noteCount() == fiveFingerNotes.size());
    for (size_t i = 0; i < fiveFingerNotes.size(); ++i) {
        const auto* target = practice.lesson.target();
        assert(target && target->midi == fiveFingerNotes[i] && target->finger == fingers[i]);
        if (i == 3) {
            result = practice.strike(65, 3);
            assert(result && result->verdict == Verdict::WrongFinger && practice.lesson.step() == i);
        }
        if (i == 4) {
            result = practice.strike(67, 0);
            assert(result && result->verdict == Verdict::FingerUnclear && practice.lesson.step() == i);
        }
        result = practice.strike(fiveFingerNotes[i], fingers[i]);
        assert(result && result->verdict == Verdict::Match && result->finger == fingers[i]);
        assert(practice.lesson.step() == i + 1);
    }
    assert(practice.lesson.phase() == Phase::Complete && !practice.lesson.target());
    assert(score.direct == 7 && score.firstCorrect == 8 && score.wrongFingers == 1 && score.reviewFinger() == 4);
    assert(score.unclear == 1 && score.wrongKeys == 0);
    practice.watch();
    assert(practice.lesson.noteCount() == 5 && practice.lesson.result().verdict == Verdict::None);
    // Headset acceptance sequence: both mistakes belong to the first step.
    assert(practice.strike(62, 2)->verdict == Verdict::WrongKey);
    assert(practice.strike(60, 2)->verdict == Verdict::WrongFinger);
    assert(!practice.frame(.02, {}, {}, true, false));
    for (auto note : ghost::threeFingerPhrase)
        assert(practice.strike(note.midi, note.finger)->verdict == Verdict::Match);
    assert(practice.lesson.phase() == Phase::Complete && score.firstCorrect == 4);
    assert(score.direct == 4 && score.wrongKeys == 1 && score.wrongFingers == 1 && score.unclear == 0);
    assert(score.reviewFinger() == 1);
    assert(!practice.frame(.02, {}, {{62, true, practice.time}}));
    assert(score.wrongKeys == 1);
    std::cout << "PASS ghost verdicts, light contact, five/nine notes, retry and summary\n";
}
