//
// Created by JW on 24/06/2022.
//

#include <sstream>

#include "Piarno.h"
#include "MidiBridge.h"
#include "PracticeBridge.h"
#include <iomanip>
#include "Engine.h"
#include "XrPassthroughGl.h"

using namespace global;

namespace {
constexpr int middleC = 60;
constexpr int startGhostCommand = 7;

std::string noteName(int note) {
    static const char* names[] = {"C", "DB", "D", "EB", "E", "F", "GB", "G", "AB", "A", "BB", "B"};
    return std::string(names[note % 12]) + std::to_string(note / 12 - 1);
}
}

void Piarno::init() {
    buildPiano();
    log("P121 keys " + std::to_string(pianoKeys.size()) + " first " +
        std::to_string(offset) + " last " + std::to_string(offset + numKeys - 1));
    ghostPad.geometry = engine->getGeometry(Mesh::rect);
    ghostPad.rot = {float(M_PI / 2), 0, 0};
    ghostPad.scl = {widthWhite - 2 * gap, .014f, 1.f};
    ghostPad.col = color{172, 132, 255, 224};
    calibrationMark.geometry = engine->getGeometry(Mesh::rect);
    calibrationMark.rot = ghostPad.rot;

    loadMidi(0);
    createTiles();

    /// Build UI
    //alignment guidelines
    pianoOutline.geometry = engine->getGeometry(Mesh::wireframe);
    pianoOutline.pos = vec3{0, 0, 0};
    pianoOutline.scl = pianoKeys.back().pos - pianoKeys.front().pos + vec3{widthWhite, 0.5, heightWhite};
    pianoOutline.col = color{0, 0, 255, 255};
    pianoOutline.show = false;
    pianoScene.attach(pianoOutline);


    //center control panel: play/pause, timeline
    vec3 origin{-0.3, 0, 0};
    vec3 off{0, 0, 0.2};

    pauseButton.geometry = engine->getGeometry(Mesh::cube);
    pauseButton.pos = origin + off;
    pauseButton.scl = vec3{0.03, 0.02, 0.03};
    pauseButton.pressCol = color{0, 0, 0, 0}; //disable pressColor
    pauseButton.label = "PLAY";
    pianoScene.attach(pauseButton);
    waitButton.geometry = engine->getGeometry(Mesh::cube);
    waitButton.pos = pauseButton.pos + vec3{0, 0, 0.11f};
    waitButton.scl = pauseButton.scl;
    waitButton.label = "WAIT ON";
    pianoScene.attach(waitButton);

    off.x += 0.1;
    timeline.geometry = engine->getGeometry(Mesh::cube);
    timeline.pos = origin + off;
    timeline.scl = vec3{0.03, 0.02, 0.03};
    timeline.col = color{100, 100, 100, 255};
    timeline.label = "TIME"; //TODO: show current time in minutes:seconds instead
    timeline.min = 0.0;
    timeline.max = 0.5;
    timeline.minVal = 0;
    timeline.maxVal = midi.getFileDurationInSeconds() + waitTimeBegin;
    timeline.set(currentTime);
    pianoScene.attach(timeline);


    //left control panel: song selector, select button
    origin = vec3{-0.34, 0, 0};
    off = vec3{-0.4, 0, 0.3};

    songListScroll.geometry = engine->getGeometry(Mesh::cube);
    songListScroll.pos = origin + off;
    songListScroll.scl = vec3{0.03, 0.02, 0.03};
    songListScroll.col = color{100, 100, 100, 255};
    songListScroll.label = "SCROLL";
    songListScroll.labelRot = M_PI/2;
    songListScroll.min = 0.0;
    songListScroll.max = 0.4;
    songListScroll.minVal = 0;
    songListScroll.maxVal = songs.size() - 1;
    songListScroll.set(0);
    pianoScene.attach(songListScroll);


    //right control panel: playback speed, scroll speed, toggle alignment guide, piano offset
    origin = vec3{0.3, 0, 0};
    off = vec3{0.1, 0, 0.3};

    playbackSpeed.geometry = engine->getGeometry(Mesh::cube);
    playbackSpeed.pos = origin + off;
    playbackSpeed.scl = vec3{0.03, 0.02, 0.03};
    playbackSpeed.col = color{100, 100, 100, 255};
    playbackSpeed.label = "SPEED";
    playbackSpeed.labelRot = -M_PI/2;
    pianoScene.attach(playbackSpeed);

    off.z += 0.1;
    scrollSpeed.geometry = engine->getGeometry(Mesh::cube);
    scrollSpeed.pos = origin + off;
    scrollSpeed.scl = vec3{0.03, 0.02, 0.03};
    scrollSpeed.col = color{100, 100, 100, 255};
    scrollSpeed.label = "SCROLL";
    scrollSpeed.labelRot = -M_PI/2;
    pianoScene.attach(scrollSpeed);

    off.z += 0.1;
    off.x += 0.015;
    toggleOutline.geometry = engine->getGeometry(Mesh::cube);
    toggleOutline.pos = origin + off;
    toggleOutline.scl = vec3{0.03, 0.02, 0.03};
    toggleOutline.col = color{0, 0, 150, 255};
    toggleOutline.pressCol = color{0, 0, 100, 255};
    toggleOutline.label = "ALIGN";
    toggleOutline.labelRot = -M_PI/2;
    pianoScene.attach(toggleOutline);
}


void Piarno::update() {
    //buttons and UI
    const auto &controllers = engine->getControllers();
    auto frame = practice::poll();
    online = frame.online;
    wifi = frame.wifi;
    if (frame.reset) gate.resetInput();
    auto now = std::chrono::steady_clock::now();
    double dt = std::min(0.05, std::chrono::duration<double>(now - lastFrame).count());
    const double nowSeconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    lastFrame = now;
    const bool a=engine->isButtonPressed(IO::aButton);
    const bool b=engine->isButtonPressed(IO::bButton);
    const bool x=engine->isButtonPressed(IO::xButton);
    const bool rightTrigger = engine->isButtonPressed(IO::rightTrigger);
    const bool rightTriggerEdge = rightTrigger && !prevRightTrigger;
    prevRightTrigger = rightTrigger;
    const bool playEdge=a && !prevA, flipEdge=b && !prevB;
    prevA=a; prevB=b;
    // A resumed or reconnected controller may already report a held button.
    bool centerEdge=false;
    if (!scene->placementInputActive || !scene->headValid) {
        centerArmed=false;
        centerHeld=0;
    } else if (!x) {
        centerArmed=true;
        centerHeld=0;
    } else if (centerArmed) {
        centerHeld+=dt;
        if (centerHeld>=0.65) {
            centerEdge=true;
            centerArmed=false;
        }
    }
    bool placementChanged = false;
    while (!scene->originChanges.empty() && scene->originChanges.front().time<=scene->displayTime) {
        auto change=scene->originChanges.front();
        scene->originChanges.pop_front();
        placementChanged = true;
        if (calibration != Calibration::Off) {
            calibration = Calibration::Left;
            calibrationRetry = false;
            log("Keyboard measurement restarted: LOCAL origin changed");
        }
        if (placed && change.valid) {
            const float yaw=pianoScene.rot.y;
            const auto direction=change.newFromOld.Rotation.Rotate(vec3{-std::sin(yaw),0,-std::cos(yaw)});
            pianoScene.pos=change.newFromOld.Transform(pianoScene.pos);
            placed=alignkeys::view(direction.x,direction.z,pianoScene.rot.y);
            keyboardAligned = keyboardAligned && placed;
            log("LOCAL origin changed: transformed keyboard placement");
        } else {
            placed=false;
            keyboardAligned = false;
            log("LOCAL origin lost: waiting for headset placement");
        }
    }
    const auto& head=scene->headPosition;
    const auto& forward=scene->headForward;
    const bool bothTriggers = rightTrigger && engine->isButtonPressed(IO::leftTrigger);
    const bool startCalibration = centerEdge && ghostLesson.active();
    if (startCalibration) {
        calibration = Calibration::Left;
        calibrationRetry = false;
        log("Keyboard measurement started");
    }
    const bool aligning = bothTriggers || calibration != Calibration::Off;
    if(scene->headValid && (!placed || (centerEdge && !startCalibration)) &&
        alignkeys::view(forward.x,forward.z,pianoScene.rot.y)){
        const float yaw=pianoScene.rot.y;
        pianoScene.pos=head-vec3{0.48f*std::sin(yaw),0.42f,0.48f*std::cos(yaw)};
        placed=true;
        placementChanged = true;
        keyboardAligned = false;
        log(centerEdge ? "Keyboard centered: held X" : "Keyboard centered: initial or recovered origin");
    }
    if (calibration != Calibration::Off) {
        if (flipEdge) {
            calibration = Calibration::Off;
            calibrationCursor.reset();
            log("Keyboard measurement cancelled");
        } else if (updateCalibration(controllers[1], rightTriggerEdge && !startCalibration && !placementChanged)) {
            placementChanged = true;
            beginGhost();
        }
    } else if (bothTriggers && scene->headValid && scene->practiceVisible &&
               scene->trackedController[0].positionTracked && scene->trackedController[2].positionTracked) {
        auto l=controllers[0].pos, r=controllers[1].pos;
        auto center=(l+r)/2;
        if(alignkeys::fit(r.x-l.x,r.z-l.z,head.x-center.x,head.z-center.z,pianoScene.rot.y)){
            pianoScene.pos=center;
            pianoScene.pos.y-=alignkeys::cursorDrop;
            placed=true;
            placementChanged = true;
            const auto pitch = alignkeys::quickPitch(std::hypot(r.x - l.x, r.z - l.z));
            const bool validPitch = pitch && std::abs(r.y - l.y) <= .026f;
            if (validPitch) {
                pianoScene.scl.x = *pitch / widthWhite;
                if (!keyboardAligned) log("Keyboard quick alignment pitchMm=" + std::to_string(*pitch * 1000.f));
            }
            keyboardAligned = validPitch;
        }
    } else if (flipEdge && !bothTriggers && (!ghostLesson.active() || !keyboardAligned)) {
        pianoScene.rot.y=std::remainder(pianoScene.rot.y+float(M_PI),float(2*M_PI));
        placementChanged = true;
        keyboardAligned = false;
        log("Keyboard manually flipped");
    }
    if(frame.reset){lastKey=-1;feedback=0;}
    feedback=std::max(0.0,feedback-dt);
    for(const auto& change:frame.changes)if(change.down){
        lastKey=change.note;feedback=1.25;
        lastWrong=waitEnabled && !isPaused && gate.waiting(currentTime) && !gate.expected()[lastKey];
    }

    const bool ghostToggle = playEdge && !aligning && scene->practiceVisible &&
                             engine->isButtonPressed(IO::rightSqueeze);
    if (ghostToggle && ghostLesson.active()) endGhost();
    else if (ghostToggle || (playEdge && !aligning && scene->practiceVisible && ghostLesson.active()))
        beginGhost();
    if (!ghostLesson.active())
        updateSongControls(controllers, aligning, playEdge && !ghostToggle);

    auto request = transfer::take();
    if (request) {
        if (request->op >= 1 && request->op <= 4) endGhost();
        switch (request->op) {
            case 1:
                importTiles(request->data);
                waitEnabled = true;
                timeline.maxVal = importEnd;
                [[fallthrough]];
            case 4:
                isPaused = true;
                currentTime = 0;
                gate.seek(0);
                timeline.set(0);
                break;
            case 2: isPaused = false; break;
            case 3: isPaused = true; break;
            case startGhostCommand: beginGhost(); break;
        }
    }

    if (ghostLesson.active()) {
        const bool ready = keyboardAligned && scene->headValid && scene->practiceVisible && !aligning;
        updateGhost(nowSeconds, dt, ready, frame.reset || placementChanged, frame.changes);
    } else {
        auto& hands = engine->hands;
        auto& demo = hands.demo;
        const int previousSide = demo.side, previousFinger = demo.finger;
        const bool previousBones = demo.skeleton;
        demo.update(scene->demoInputActive && !aligning && placed,
                    engine->isButtonPressed(IO::yButton), dt, !isPaused);
        demoKey = -1;
        if (demo.side) {
            // Thumb on middle C for either hand. Follow keyboard calibration and recentering.
            const int thumb = middleC - offset;
            placeDemoHand(translate(pianoScene.pos) * rotate(pianoScene.rot));
            if (demo.finger) {
                demoKey = thumb;
                for (int i = 1; i < demo.finger; ++i) {
                    do { demoKey += demo.side == 1 ? 1 : -1; } while (isBlack(demoKey));
                }
            }
        }
        if (previousSide != demo.side || previousFinger != demo.finger || previousBones != demo.skeleton)
            log("FingerDemo side=" + std::to_string(demo.side) + " finger=" + std::to_string(demo.finger)
                + " key=" + std::to_string(demoKey) + " bones=" + std::to_string(demo.skeleton));
    }

    const double limit = imported ? importEnd : midi.getFileDurationInSeconds() + waitTimeBegin;
    const double advance = isPaused ? 0.0 : dt * playbackSpeed.get();
    currentTime = std::min(limit, gate.step(currentTime, advance,
        !isPaused && waitEnabled, frame.changes));
    if (currentTime >= limit && !isPaused) {
        isPaused = true;
        currentTime = 0;
        gate.seek(0);
    }

    if (wifi && !frame.changes.empty()) {
        static unsigned hits=0, releases=0;
        for (const auto& e : frame.changes) { if (e.down) ++hits; else ++releases; }
        if (hits <= 10 || hits % 50 == 0)
            log("WiFi input processed down " + std::to_string(hits) + " up " + std::to_string(releases));
    }
    if (ghostLesson.active() && keyboardAligned && !aligning)
        visibleCount = 0;
    else
        updateTiles();
    if (request) {
        std::ostringstream out;
        out << "OK " << allTiles.size() << " " << gate.count() << " " << gate.completed() << " "
            << int(currentTime * 1000) << " " << (isPaused ? "PAUSED" : (waitEnabled && gate.waiting(currentTime) ? "WAIT" : "RUN"))
            << " " << visibleCount << " " << (imported ? 1 : 0) << " " << (waitEnabled ? 1 : 0);
        if (request->op == 6 || request->op == startGhostCommand) {
            out << " placed=" << placed << " pos=" << pianoScene.pos.x << "," << pianoScene.pos.y << "," << pianoScene.pos.z
                << " yaw=" << pianoScene.rot.y << " head=" << scene->headValid << " last=" << lastKey
                << " held=" << gate.pressed().count() << " goal=";
            for (int n = 0; n < 128; ++n) if (gate.expected()[n]) out << n << ",";
            out << " aligned=" << keyboardAligned << " ghost=" << ghost::name(ghostLesson.phase())
                << " step=" << ghostLesson.step() << " online=" << online
                << " calibrating=" << static_cast<int>(calibration)
                << " pitchMm=" << widthWhite * pianoScene.scl.x * 1000.f
                << " depthMm=" << heightWhite * pianoScene.scl.z * 1000.f;
            if (const auto* target = ghostLesson.target())
                out << " note=" << target->midi << " finger=" << target->finger;
            if (ghostLesson.result().verdict != ghost::Verdict::None)
                out << " verdict=" << ghost::name(ghostLesson.result().verdict);
        }
        transfer::finish(request, out.str());
    }
}

void Piarno::updateSongControls(const std::vector<Rigid>& controllers, bool aligning, bool playEdge) {
    waitButton.update(controllers);
    if (!aligning && waitButton.isPressed()) {
        waitEnabled = !waitEnabled;
        if (waitEnabled) gate.seek(currentTime);
    }
    waitButton.label = waitEnabled ? "WAIT ON" : "WAIT OFF";
    waitButton.col = waitEnabled ? color{0,165,125,255} : color{110,110,110,255};
    pauseButton.update(controllers);
    timeline.update(controllers);
    scrollSpeed.update(controllers);
    playbackSpeed.update(controllers);
    toggleOutline.update(controllers);
    songListScroll.update(controllers);

    if (!aligning && (pauseButton.isPressed() || playEdge))
        isPaused = !isPaused;

    // make the pauseButton either red or green displaying the current `isPaused` state
    if (isPaused) {
        pauseButton.col = color{255, 0, 0, pauseButton.col.a()};
        pauseButton.label = "PLAY";
    } else {
        pauseButton.col = color{0, 255, 0, pauseButton.col.a()};
        pauseButton.label = "PAUSE";
    }

    if (!aligning && timeline.isBeingPressed() && !playEdge) {
        isPaused = true;
        currentTime = timeline.get();
        gate.seek(currentTime);
    }
    else {
        timeline.set(currentTime);
    }

    int sec = floor(currentTime);
    std::stringstream t;
    t << std::setfill('0') << std::setw(2) << (sec / 60) << ":"
      << std::setfill('0') << std::setw(2) << (sec % 60);
    timeline.label = t.str();

    if(playbackSpeed.isReleased()) { //round to 0.25, 0.5, ..., 2.0
        playbackSpeed.set(round(playbackSpeed.get() * 4) / 4);
    }

    std::stringstream s;
    s << "X" << std::fixed << std::setprecision(2) << playbackSpeed.get();
    playbackSpeed.label = s.str();

    if(toggleOutline.isPressed())
        pianoOutline.show = !pianoOutline.show;

    if(!aligning && songListScroll.isReleased()) {
        songListScroll.set(round(songListScroll.get()));
        loadMidi((size_t) round(songListScroll.get()));
        createTiles();
        currentTime = 0;
        isPaused = true;
        timeline.minVal = 0;
        timeline.maxVal = midi.getFileDurationInSeconds() + waitTimeBegin;
        timeline.set(currentTime);
    }

}

void Piarno::beginGhost() {
    isPaused = true;
    demoKey = -1;
    engine->hands.demo.update(false, false, 0, true);
    ghostLesson.start();
    log("Ghost lesson started, aligned=" + std::to_string(keyboardAligned));
}

void Piarno::endGhost() {
    if (!ghostLesson.active()) return;
    ghostLesson.stop();
    calibration = Calibration::Off;
    calibrationCursor.reset();
    engine->hands.demo.update(false, false, 0, true);
    log("Ghost lesson exited");
}

bool Piarno::updateCalibration(const Rigid& right, bool triggerEdge) {
    calibrationCursor.reset();
    if (!scene->practiceVisible || !scene->headValid || !right.show ||
        !scene->trackedController[2].positionTracked)
        return false;
    calibrationCursor = right.pos - vec3{0, alignkeys::cursorDrop, 0};
    if (!triggerEdge) return false;
    const auto point = *calibrationCursor;
    calibrationRetry = false;
    if (calibration == Calibration::Left) {
        frontLeft = point;
        calibration = Calibration::Right;
        log("Keyboard measurement marked left");
    } else if (calibration == Calibration::Right) {
        if (alignkeys::validFront(frontLeft, point)) {
            frontRight = point;
            calibration = Calibration::Back;
            log("Keyboard measurement marked right");
        } else {
            calibrationRetry = true;
            log("Keyboard measurement rejected front pair");
        }
    } else if (const auto keyboard = alignkeys::measure(frontLeft, frontRight, point)) {
        pianoScene.pos = keyboard->center;
        pianoScene.rot.y = keyboard->yaw;
        pianoScene.scl = {keyboard->pitch / widthWhite, 1, keyboard->depth / heightWhite};
        calibration = Calibration::Off;
        calibrationCursor.reset();
        placed = keyboardAligned = true;
        log("Keyboard measured pitchMm=" + std::to_string(keyboard->pitch * 1000.f)
            + " depthMm=" + std::to_string(keyboard->depth * 1000.f));
        return true;
    } else {
        calibrationRetry = true;
        log("Keyboard measurement rejected rear point");
    }
    return false;
}

void Piarno::placeDemoHand(const mat4& worldFromPiano) {
    auto& hands = engine->hands;
    const float thumb = pianoKeys[middleC - offset].pos.x * pianoScene.scl.x;
    hands.spacing = widthWhite * pianoScene.scl.x;
    hands.demoTransform = worldFromPiano * translate({thumb, 0, 0}) * scale({1, 1, pianoScene.scl.z});
}

void Piarno::updateGhost(double now, double dt, bool ready, bool reset,
                         const std::vector<practice::Change>& changes) {
    auto& hands = engine->hands;
    auto& demo = hands.demo;
    const auto& thumbKey = pianoKeys[middleC - offset];
    const auto phase = ghostLesson.phase();
    const auto* target = ghostLesson.target();
    const auto& key = target ? pianoKeys[target->midi - offset] : thumbKey;
    const mat4 worldFromPiano = translate(pianoScene.pos) * rotate(pianoScene.rot);
    const ghost::Key footprint{key.pos.x * pianoScene.scl.x, key.pos.z * pianoScene.scl.z,
        key.scl.x * pianoScene.scl.x / 2, key.scl.y * pianoScene.scl.z / 2};
    const auto tips = ready && phase == ghost::Phase::Follow
        ? hands.rightFingertips(worldFromPiano.InvertedHomogeneousTransform()) : ghost::Tips{};
    if (const auto result = ghostLesson.update({now, dt, ready, online, reset, footprint, tips, changes})) {
        const auto trackedTips = std::count_if(tips.begin(), tips.end(),
            [](const auto& tip) { return tip.has_value(); });
        log(std::string("Ghost verdict=") + ghost::name(result->verdict)
            + " played=" + std::to_string(result->played)
            + " expected=" + std::to_string(result->expected.midi)
            + " expectedFinger=" + std::to_string(result->expected.finger)
            + " finger=" + std::to_string(result->finger)
            + " rightTips=" + std::to_string(trackedTips)
            + " evidence=" + result->evidence);
    }
    if (ghostLesson.phase() != phase)
        log(std::string("Ghost phase=") + ghost::name(ghostLesson.phase()));
    target = ghostLesson.target();
    demo.side = ready && target ? 1 : 0;
    demo.finger = demo.side ? target->finger : 0;
    demo.press = demo.side ? ghostLesson.press() : 0.f;
    placeDemoHand(worldFromPiano);
}

void Piarno::renderCalibration() {
    if (!scene->headValid) return;
    const auto mark = [this](const vec3& pos, const color& ink) {
        calibrationMark.pos = pos + vec3{0, .002f, 0};
        calibrationMark.col = ink;
        calibrationMark.scl = {.024f, .004f, 1};
        calibrationMark.render();
        calibrationMark.scl = {.004f, .024f, 1};
        calibrationMark.render();
    };
    const color saved{65, 230, 255, 255};
    if (calibration != Calibration::Left) mark(frontLeft, saved);
    if (calibration == Calibration::Back) mark(frontRight, saved);
    if (calibrationCursor) mark(*calibrationCursor, color{255, 208, 50, 255});

    const char* heading = calibration == Calibration::Left ? "1 LOWEST WHITE KEY"
        : (calibration == Calibration::Right ? "2 HIGHEST WHITE KEY" : "3 CENTER E KEY");
    const char* edge = calibration == Calibration::Back ? "BACK EDGE CENTER" : "FRONT EDGE CENTER";
    const auto& look = scene->headViewForward;
    float yaw = pianoScene.rot.y;
    alignkeys::view(scene->headForward.x, scene->headForward.z, yaw);
    const vec3 rot{std::asin(std::clamp(look.y, -1.f, 1.f)), yaw, 0};
    const auto up = rotate(rot).Transform(vec3{0, 1, 0});
    const auto pos = scene->headPosition + .68f * look + .17f * up;
    const color white{240, 248, 255, 255};
    engine->renderText(heading, pos, {.023f, .027f, .023f}, rot, white);
    engine->renderText(edge, pos - .040f * up, {.020f, .023f, .020f}, rot, white);
    const char* instruction = !calibrationCursor ? "SHOW RIGHT CONTROLLER"
        : (calibrationRetry ? "CHECK POINT AND TRY AGAIN" : "RIGHT TRIGGER MARK   B CANCEL");
    engine->renderText(instruction,
        pos - .075f * up, {.014f, .018f, .014f}, rot,
        calibrationRetry ? color{255, 192, 70, 255} : white);
}

void Piarno::renderGhost() {
    if (calibration != Calibration::Off) {
        renderCalibration();
        return;
    }
    if (!placed) return;
    const auto& thumbKey = pianoKeys[middleC - offset];
    const auto* target = ghostLesson.target();
    const bool aligning = engine->isButtonPressed(IO::rightTrigger) && engine->isButtonPressed(IO::leftTrigger);
    const bool setup = !keyboardAligned || aligning;
    const auto phase = ghostLesson.phase();
    std::string status, cue;
    color feedbackColor{220, 205, 255, 255};
    mat4 worldFromPiano = translate(pianoScene.pos) * rotate(pianoScene.rot) * scale(pianoScene.scl);
    if (setup) {
        status = "ALIGN REAL KEYS";
        cue = "HOLD X TO MEASURE";
        for (int k = 0; k < numKeys; ++k) if (!isBlack(k)) pianoKeys[k].render(&worldFromPiano);
        for (int k = 0; k < numKeys; ++k) if (isBlack(k)) pianoKeys[k].render(&worldFromPiano);
    } else if (target) {
        const auto& key = pianoKeys[target->midi - offset];
        ghostPad.pos = {key.pos.x, .001f, key.pos.z + heightWhite / 2 - .010f};
        ghostPad.render(&worldFromPiano);
        cue = (phase == ghost::Phase::Watch ? "" : "PLAY ") +
              noteName(target->midi) + "   FINGER " + std::to_string(target->finger);
        const auto& result = ghostLesson.result();
        if (phase == ghost::Phase::Watch) {
            status = "WATCH RIGHT HAND";
        } else if (!online) {
            status = "CONNECT MIDI";
        } else if (result.verdict == ghost::Verdict::None) {
            status = "FOLLOW RIGHT HAND";
        } else {
            status = ghost::name(result.verdict);
            if (result.verdict == ghost::Verdict::Match) {
                feedbackColor = color{90, 255, 175, 255};
            } else if (result.verdict == ghost::Verdict::FingerUnclear) {
                feedbackColor = color{255, 211, 95, 255};
            } else {
                feedbackColor = color{255, 130, 112, 255};
                if (result.verdict == ghost::Verdict::WrongFinger)
                    status += "   USED " + std::to_string(result.finger);
            }
        }
    } else {
        status = "GHOST COMPLETE";
        cue = "5 OF 5 MATCH";
        feedbackColor = color{90, 255, 175, 255};
    }
    const vec3 tilt = pianoScene.rot + vec3{-.63f, 0, 0};
    engine->renderText(status, thumbKey.globalPos(vec3{thumbKey.pos.x, .12f, -.15f}),
        {.025f, .029f, .025f}, tilt, feedbackColor);
    engine->renderText(cue, thumbKey.globalPos(vec3{thumbKey.pos.x, .076f, -.132f}),
        {.022f, .026f, .022f}, tilt, color{230, 243, 255, 255});
    engine->renderText(setup ? "E3 E5 BOTH TRIGGERS FOR QUICK ALIGN" : "HOLD X ALIGN   A REPLAY   GRIP A EXIT",
        thumbKey.globalPos(vec3{thumbKey.pos.x, .04f, -.103f}),
        {.015f, .018f, .015f}, tilt, color{205, 217, 240, 255});
}

void Piarno::render() {
    if (ghostLesson.active()) {
        renderGhost();
        return;
    }
    auto &mid = pianoKeys[pianoKeys.size()/2];
    const bool waiting=!isPaused && waitEnabled && gate.waiting(currentTime);
    std::string cue="PLAY";
    if(waiting){
        int count=0;
        for(int i=0;i<128 && count<4;i++)if(gate.expected()[i]){
            cue+=" "+noteName(i);++count;
        }
    }
    engine->renderText(!online ? "NO MIDI" :
        (isPaused ? (wifi ? "WIFI READY" : "USB READY") : (waiting ? cue : "MIDI ON")),
                       mid.globalPos(mid.pos + vec3{0, 1.35f + sin(engine->getFrame() / 72.0f) * 0.05f, -2}),
                       vec3{0.14, 0.16, 0.16},
                       pianoScene.rot,
                       online ? color{80,255,190,255} : color{255,170,70,255});

    std::string readout = imported ? "MIDI  " + std::to_string(gate.completed()) + " OF " + std::to_string(gate.count()) : "P121  73 KEYS";
    const auto down = gate.pressed();
    if (online && down.any()) {
        readout = "MIDI";
        int shown = 0;
        for (int note = 0; note < 128 && shown < 5; ++note) {
            if (!down[note]) continue;
            readout += " " + std::to_string(note);
            ++shown;
        }
    }
    if(online && feedback>0 && lastKey>=0)
        readout="YOU "+noteName(lastKey)+"  MIDI "+std::to_string(lastKey);
    engine->renderText(readout,
                       mid.globalPos(mid.pos + vec3{0, 1 + sin(engine->getFrame() / 72.0f) * 0.05f, -2}),
                       vec3{0.095, 0.11, 0.11},
                       pianoScene.rot,
                       feedback>0 ? (lastWrong ? color{255,115,100,255}:color{90,255,175,255}) : color{215, 230, 255, 255});
    engine->renderText("A PLAY PAUSE   B FLIP   X CENTER   GRIP A GHOST",
        mid.globalPos(mid.pos+vec3{0,0.60f,-2}),vec3{0.045f,0.055f,0.05f},
        pianoScene.rot,color{230,240,255,240});

    auto& demo = engine->hands.demo;
    const std::string hint = demo.side ?
        std::string(demo.side==1 ? "RIGHT" : "LEFT") +
            (demo.finger ? "   FINGER " + std::to_string(demo.finger) : "   REST") +
            (demo.side==1 ? "   Y LEFT" : "   Y END") :
        (isPaused ? "Y DEMO" : "PAUSE FOR DEMO");
    engine->renderText(hint + (demo.skeleton ? "   HOLD Y SKIN" : "   HOLD Y BONES"),
        mid.globalPos(mid.pos+vec3{0,.43f,-2}),vec3{.045f,.055f,.05f},
        pianoScene.rot,color{200,187,255,255});
    pianoScene.render();
    if (demoKey>=0) {
        auto& key = pianoKeys[demoKey];
        engine->renderText(std::to_string(demo.finger),
            key.globalPos({vec3{key.pos.x,.025f,-.083f}}),
            vec3{.018f,.022f,.018f},pianoScene.rot+vec3{-.55f,0,0},color{105,255,182,255});
    }

    if(imported) {
        engine->renderText(isPaused ? "PAUSED   A START" : "IMPORTED MIDI",mid.globalPos(mid.pos+vec3{0,0.78f,-2}),
            vec3{0.07,0.08,0.08},pianoScene.rot,color{100,220,255,255});
    }
    //render song list
    {
        float height = 0.05;
        vec3 size{0.03, 0.03, 0.05};
        vec3 rot = songListScroll.globalRot(songListScroll.rot + vec3{-M_PI/2, M_PI/2, 0});
        for (size_t i = 0; i < songs.size(); i++) {
            auto &s = songs[i];
            vec3 listPos = songListScroll.globalPos(songListScroll.pos + vec3{songListScroll.max/2 - (songListScroll.get() - i) * height, 0, 0.3});

            color_t a = (1 - std::min(std::abs(songListScroll.get() - i) / (songListScroll.max / height / 1.5f), 1.0f)) * 255;
            if (0 < a) {
                color c = !imported && i == round(songListScroll.get()) ?
                        color{50, 176, 255, a} : color{255, 255,255, a};
                engine->renderText(s, listPos, size, rot, c);
            }
        }
    }
}



bool Piarno::isBlack(int index) {
    static const bool blackIndex[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};

    return blackIndex[(index + offset) % 12];
}

void Piarno::buildPiano() {
    //compensate for non-centered black keys
    static const float keyOffset[12] = {0, -0.00141, 0, 0.00141, 0, 0, -0.00193, 0, 0.0, 0, 0.00193, 0};


    pianoKeys.resize(numKeys);

    float x = 0;

    for (int i = 0; i < numKeys; i++) {
        auto &k = pianoKeys[i];
        k.geometry = engine->getGeometry(Mesh::rect);

        k.rot = vec3{M_PI / 2, 0, 0};

        if (!isBlack(i)) //white key
        {
            k.pos = vec3{x, 0, 0};
            k.scl = vec3{widthWhite - gap, heightWhite, 1};
            k.col = color{235, 245, 255, 82};

            x += widthWhite;

            pianoScene.attach(k); //attach white keys first (for translucent render ordering!)
        } else //black key
        {
            k.pos = vec3{x - widthWhite / 2 + keyOffset[(i + offset) % 12], blackHover, - heightWhite/2 + heightBlack/2};
            k.scl = vec3{widthBlack - gap, heightBlack, 1};
            k.col = color{0, 0, 0, 48};
        }
    }

    //attach black keys after white keys
    for (int i = 0; i < numKeys; i++) {
        auto &k = pianoKeys[i];
        if (isBlack(i)) //black key
            pianoScene.attach(k);
    }

    //center
    float width = x - widthWhite; // span between first and last white-key centres
    for(auto &k : pianoKeys) {
        k.pos.x -= width/2;
    }
}

void Piarno::importTiles(const std::vector<int>& data) {
    for(auto& t:allTiles) pianoScene.detach(&t.tile);
    allTiles.clear();
    allTiles.resize(data.size()/4);
    gate.clear(); imported=true; importEnd=0;
    for(size_t i=0;i<allTiles.size();i++){
        auto& t=allTiles[i];
        const int key=data[i*4+2]-offset;
        t.key=key;
        t.startTime=waitTimeBegin+data[i*4]/1000.0;
        t.endTime=waitTimeBegin+data[i*4+1]/1000.0;
        importEnd=std::max(importEnd,t.endTime+0.25);
        gate.add(t.startTime,key+offset);
        auto& o=t.tile;
        o.geometry=engine->getGeometry(Mesh::rect);
        o.pos=pianoKeys[key].pos;
        o.pos.y=(isBlack(key)?blackHover:0)-keyPressDepth;
        o.rot=vec3{M_PI/2,0,0};
        o.scl=vec3{(isBlack(key)?widthBlack:widthWhite)-gap,1,1};
        o.col=tileColor[(data[i*4+3]%(tileColor.size()/2))*2+(isBlack(key)?1:0)];
        pianoScene.attach(o);
    }
    log("Imported tiles " + std::to_string(allTiles.size()));
}

void Piarno::createTiles() {
    imported=false;
    // count the total number of key presses events (=notes being played)
    gate.clear();
    int keyPressNum = 0;
    for (int i = 0; i < midi.getNumEvents(0); i++) {
        if (midi[0][i].size() < 3) continue;
        int command = midi[0][i][0] & 0xf0;
        int velocity = midi[0][i][2];
        if (command == 0x90 && velocity > 0) {
            keyPressNum++;
        }
    }
    // TODO: cleanup after debugging
    log("[DEBUG/Piarno] Number of notes in this song: " + std::to_string(keyPressNum));

    //clean up previously loaded tiles from scene
    for(auto &t : allTiles)
        pianoScene.detach(&t.tile);

    allTiles = std::vector<Tile>(keyPressNum);
    trackToIndex = std::unordered_map<int, size_t>();

    std::vector<Tile *> currentTile(numKeys,nullptr); //"currently" (within the below loop) active tile

    int k = 0; //current key press
    for (int i = 0; i < midi.getNumEvents(0); i++) {
        if (midi[0][i].size() < 3) continue;
        int command = midi[0][i][0] & 0xf0;
        int key = midi[0][i][1] - offset;
        int velocity = midi[0][i][2];

        // this key is out of range for the active piano
        if (key < 0 || key >= numKeys) {
            continue;
        }

        if (command == 0x90 && velocity > 0) {
            // key press
//            log("[DEBUG/Piarno] Detected keypress for tile k=" + std::to_string(k) +
//                " at piano key: " + std::to_string(key) + " with vel = " + std::to_string(velocity));
            allTiles[k].startTime = midi[0][i].seconds + waitTimeBegin;
            allTiles[k].key = key;
            gate.add(allTiles[k].startTime, key + offset);
            currentTile[key] = &allTiles[k]; //register the currently active tile for this lane
            k++;
        } else if (command == 0x80 || command == 0x90 && velocity == 0) {
            // key release
//            log("MIDI LOAD: TRACK = "+std::to_string(midi[0][i].track));

            //assign index to track
            auto [it, isNew] = trackToIndex.try_emplace(midi[0][i].track, trackToIndex.size());
            size_t track = it->second % (tileColor.size()/2);

            if (currentTile[key] == nullptr) {
                log("[DEBUG/Piarno] Detected key release for a key that was already released with number: " +
                    std::to_string(key) + " and time " + std::to_string(midi[0][i].seconds + waitTimeBegin));
                continue;
            } else
//                log("[DEBUG/Piarno] Detected key release for at piano key: " + std::to_string(key) +
//                    " with time " + std::to_string(midi[0][i].seconds));

            currentTile[key]->endTime = midi[0][i].seconds + waitTimeBegin;

            // draw the tile
            auto &tile = currentTile[key]->tile;
            tile.geometry = engine->getGeometry(Mesh::rect);
            tile.pos = pianoKeys[key].pos; //z will be set every frame based on current time
            tile.rot = vec3{M_PI / 2, 0, 0};
            tile.scl = vec3{(isBlack(key) ? widthBlack : widthWhite) - gap, 1, 1}; //height will be updated

            if(isBlack(key)) {
                tile.pos.y = blackHover - keyPressDepth; //float above keys
                tile.col = tileColor[2*track + 1];
            }
            else {
                tile.pos.y = -keyPressDepth;
                tile.col = tileColor[2*track];
            }
            tile.col.a() = 191 + velocity / 2; //velocity goes from 0 to 128

            pianoScene.attach(tile);

            // release the placeholder indicating that there is no more key played at [key] index
            currentTile[key] = nullptr;

        } else {
            // ignore any other event
            continue;
        }
    }
}

void Piarno::updateTiles() {
    visibleCount=0;
    keyHighlight.assign(numKeys, 0.0f);
    std::vector<Object*> closestTile(numKeys, nullptr); //ptr to closest tile per key (including currently pressed)

    for(auto &[tile, key, start, end] : allTiles) {
        if (!tile.geometry) continue;
        float startDist = distFromTime(start - currentTime); //distance in meters to start pos
        float endDist = distFromTime(end - currentTime); //distance in meters to end pos

        tile.show = endDist > 0 && startDist * pianoScene.scl.z < 5.0f;
        if(!tile.show)
            continue;

        ++visibleCount;
        tile.scl.y = std::max(0.0f, endDist) - std::max(0.0f, startDist); //tile length
        tile.pos.z = -heightWhite / 2 - (std::max(0.0f, startDist) + tile.scl.y / 2); //center of tile

        //highlight keys depending on its key press time
        float highlightStart = distFromTime(1); //start shadow 1 second before press
        if(0 < startDist && startDist < highlightStart) //fade-in highlight before start
            keyHighlight[key] = std::max(keyHighlight[key], 1 - (startDist / highlightStart));
        else if(startDist <= 0 && endDist > 0) //fade-out highlight after press (until key end or max highlightStart)
            keyHighlight[key] = std::max(keyHighlight[key], std::min(1 + (startDist / highlightStart * 2), endDist / (endDist - startDist)));


        //this assumes the tiles are sorted by time
        if(!closestTile[key]) {
            closestTile[key] = &tile;
        }
    }

    const bool waiting = waitEnabled && !isPaused && gate.waiting(currentTime);
    const auto expected = gate.expected();
    const auto pressed = gate.pressed();
    // Keep unlit keys translucent enough to see the real edges below the overlay.
    for(int k=0; k<numKeys; k++) {
        float h = std::max(0.0f, keyHighlight[k]);
        auto &c = pianoKeys[k].col;

        color t = closestTile[k] ? closestTile[k]->col : color{255, 0, 0, 255}; //target color
        vec3 rgb = (isBlack(k) ? vec3{0,0,0} : vec3{235, 245, 255}) * (1-h) + vec3{(float)t.r(), (float)t.g(), (float)t.b()} * h;
        const int note = k + offset;
        const bool target = waiting && expected[note];
        const bool playedNow = note == lastKey && feedback > 1.0 && !target;
        if (target) rgb = vec3{255,190,35};
        if (k==demoKey) {
            rgb = vec3{85,255,166};
            h = engine->hands.demo.press;
        }
        if (playedNow) {
            rgb=lastWrong ? vec3{255,35,50} : vec3{30,255,130};
        }
        if (pressed[note]) {
            rgb = waiting && !target ? vec3{255,35,50} : vec3{30,255,130};
            h = 1;
        }
        c.setAll(R, color_t(rgb.x));
        c.setAll(G, color_t(rgb.y));
        c.setAll(B, color_t(rgb.z));
        const int restingAlpha = isBlack(k) ? 48 : 82;
        const bool highlighted = target || k == demoKey || playedNow || pressed[note];
        c.setAll(A, highlighted ? 224 : color_t(restingAlpha + 112 * std::clamp(h, 0.f, 1.f)));

        pianoKeys[k].pos.y = (isBlack(k) ? blackHover : 0) - h * keyPressDepth;
    }
}

float Piarno::distFromTime(double time) {
    return scrollSpeed.get() * time / pianoScene.scl.z;
}


void Piarno::loadMidi(int i) {
#ifdef PIARNO_INPUT_TEST
    // Stationary input checks only. No song assets in the diagnostic APK.
    midi.clear();
    midi.setTicksPerQuarterNote(120);
    for (int trial = 0; trial < 4; ++trial) {
        const int tick = trial * 360;
        midi.addNoteOn(0, tick, 0, 60, 80);
        if (i == 1) midi.addNoteOn(0, tick, 0, 72, 80);
        midi.addNoteOff(0, tick + 120, 0, 60);
        if (i == 1) midi.addNoteOff(0, tick + 120, 0, 72);
    }
#else
    std::stringstream file;

    switch(i) {
        case 0:
        {
#include "songs/canon.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 1:
        {
#include "songs/ac_2am.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 2:
        {
#include "songs/sweden1.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 3:
        {
#include "songs/twinkle.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 4:
        {
#include "songs/supermario.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 5:
        {
#include "songs/hittheroad.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 6:
        {
#include "songs/gymnopedie.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 7:
        {
#include "songs/elise.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 8:
        {
#include "songs/jacque.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 9:
        {
#include "songs/ode.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 10:
        {
#include "songs/heartnsoul1.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 11:
        {
#include "songs/heartnsoul2.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 12:
        {
#include "songs/coffin_dance.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 13:
        {
#include "songs/wet_hands.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 14:
        {
#include "songs/sweden2.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 15:
        {
#include "songs/spring.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 16:
        {
#include "songs/winter.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 17:
        {
#include "songs/game_of_thrones.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 18:
        {
#include "songs/minuet.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 19:
        {
#include "songs/beethoven.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 20:
        {
#include "songs/fairy_tail.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 21:
        {
#include "songs/river_flows.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 22:
        {
#include "songs/amelie.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 23:
        {
#include "songs/name_of_love.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 24:
        {
#include "songs/imagine.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 25:
        {
#include "songs/winner_takes_it_all.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 26:
        {
#include "songs/over_the_rainbow.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 27:
        {
#include "songs/paradise.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 28:
        {
#include "songs/let_her_go.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 29:
        {
#include "songs/take_on_me.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
        case 30:
        {
#include "songs/hp.h"
            file.str(std::string(bytes, bytes + sizeof(bytes)));
        } break;
    }

    midi = smf::MidiFile(file);
#endif
    //midi.absoluteTicks();
    midi.joinTracks();
    midi.doTimeAnalysis();

    log("[DEBUG/Piarno] LOADED MIDI FILE " + (songs[i]));
}
