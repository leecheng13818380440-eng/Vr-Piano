//
// Created by JW on 24/06/2022.
//

#include <sstream>
#include "StudyPath.h"
#include "Duet.h"
#include <cstdio>
#include <sys/stat.h>
#include <fstream>

#include "Piarno.h"
#include "Moonlight.h"
#include "GlassMenu.h"
#include "MidiBridge.h"
#include "PracticeBridge.h"
#include <iomanip>
#include "Engine.h"
#include "XrPassthroughGl.h"

using namespace global;

namespace {
constexpr int middleC = 60;
constexpr int startGhostCommand = 7;
constexpr int keyFillAlpha[] = {0, 146, 212};
constexpr color_t keyLineAlpha[] = {135, 166, 202};
constexpr const char* keyVisibilityName[] = {"仅轮廓", "半透明", "醒目"};

float stickAxis(float value) {
    const float travel = std::clamp((std::abs(value) - .22f) / .78f, 0.f, 1.f);
    return std::copysign(travel * travel, value);
}

const char* lessonName(ghost::Exercise exercise) {
    switch (exercise) {
        case ghost::Exercise::Pulse:return "听拍与长音";
        case ghost::Exercise::ReadSteps:return "读谱 相邻音";
        case ghost::Exercise::ReadSkips:return "读谱 跳进";
        case ghost::Exercise::Thumb:return "右手 穿指";
        case ghost::Exercise::Scale:return "C 大调 上行下行";
        case ghost::Exercise::Broken:return "右手 分解和弦";
        case ghost::Exercise::Star: return "右手 小星星";
        case ghost::Exercise::Tigers: return "右手 两只老虎";
        case ghost::Exercise::LeftFull: return "左手 小脚印 整曲";
        case ghost::Exercise::LeftFirst: return "左手 小脚印 上半段";
        case ghost::Exercise::LeftSecond: return "左手 小脚印 下半段";
        case ghost::Exercise::Full: return "右手 小脚印 整曲";
        case ghost::Exercise::First: return "右手 小脚印 上半段";
        case ghost::Exercise::Second: return "右手 小脚印 下半段";
        case ghost::Exercise::FiveFingers: return "右手 五指跟练";
        default: return "右手 三指热身";
    }
}

const char* fingerName(int finger) {
    constexpr const char* fingers[] = {"", "拇指", "食指", "中指", "无名指", "小指"};
    return finger >= 1 && finger <= 5 ? fingers[finger] : "";
}

color fingerColor(int finger, color_t alpha = 255) {
    const auto rgb = FingerDemo::fingerTint(finger);
    return {color_t(rgb.x), color_t(rgb.y), color_t(rgb.z), alpha};
}

std::string noteName(int note) {
    static const char* names[] = {"C", "DB", "D", "EB", "E", "F", "GB", "G", "AB", "A", "BB", "B"};
    return std::string(names[note % 12]) + std::to_string(note / 12 - 1);
}
}

int Piarno::shelfSuggestion() const {
    if(!realMenu()) return suggestedCourse();
    return recorded::suggest(duetBest,coordination::count);
}
int Piarno::suggestedCourse() const {
    if(notebook.pending(lessons,ghostLesson)>=0) return courseCount();
    if(!history.rows().empty() && !study::today(history.rows(),std::time(nullptr))) return 0;
    int candidate=study::next(lessons,history.rows());
    if(candidate>=0) return candidate;
    for(int i=0;i<3;++i) if(duetBest[i]<80) return int(lessons.size())+i;
    for(int id=int(ghost::Exercise::Pulse);id<ghost::totalCourses;++id) {
        auto e=ghost::Exercise(id);
        int recent=history.latest(e);
        if(recent<0 || !study::ready(history.rows()[recent])) return study::rowOf(lessons,e);
    }
    for(int i=3;i<coordination::count;++i)
        if(duetBest[i]<80) return coordination::row(int(lessons.size()),i);
    return -1;
}
int Piarno::nextLessonRow() const {
    if(captured()) return recordedRow()+1<recorded::count?recordedRow()+1:-1;
    int row=duet>=0?coordination::row(int(lessons.size()),duet):study::rowOf(lessons,ghostLesson.exercise());
    return row>=0 && row+1<courseCount()?row+1:-1;
}
std::string Piarno::courseTitle(int row) const {
    if(captured() && row>=0 && row<recorded::count) return recorded::list[row].title;
    if(row<0 || row>=courseCount()) return "返回课程表";
    int id=coordination::duetAt(int(lessons.size()),row);
    if(id>=0) return coordination::pieces[id].title;
    return lessonName(study::courseAt(lessons,row));
}
void Piarno::openCourse(int row) {
    menu.song=row;
    duet=realMenu()?coordination::count+row:coordination::duetAt(int(lessons.size()),row);
    refit=alignOnly=moonActive=moonPractice.enabled=duetWatch=false;
    wantLeap=duet>=0;
    if(wantLeap) {
        if(captured()){
            const auto& l=recording();
            const auto& src=recorded::asset(l.source)?works[recorded::asset(l.source)]:l.source==recorded::Study105?studySource:l.source==recorded::Moon81?liveClip:chopinClip;
            if(!session.build(duetClip,src,row)){log("Recorded lesson unavailable");showIntroHome();return;}
            log("Recorded lesson "+std::to_string(row+1)+" source="+std::to_string(recorded::recordingId(l.source))+" start="+std::to_string(l.first)+" end="+std::to_string(l.last));
        } else coordination::build(duetClip,duet);
        leap=&duetClip;
    } else introExercise=study::courseAt(lessons,row);
    log("Course start row="+std::to_string(row));
    if(keyboardAligned) beginIntroLesson();
    else { introPage=IntroPage::Align; startCalibration(); }
}
void Piarno::saveDuet() {
    const auto& review=moonPractice.review;
    int score=(100*review.clean+review.groups/2)/review.groups;
    const int id=captured()?coordination::count+recorded::slot(recordedRow(),recall):duet;
    duetBest[id]=std::max(duetBest[id],score);
    if(captured()) log(std::string(recall?"Recall":"Guided")+" row="+std::to_string(recordedRow()+1)+" score="+std::to_string(score));
    if(duetPath.empty()) return;
    auto tmp=duetPath+".tmp";
    std::ofstream file(tmp);
    for(int best:duetBest) file<<best<<" ";
    file.close();
    if(!file || std::rename(tmp.c_str(),duetPath.c_str())) log("Duet results write failed");
}

void Piarno::init(const char* dataPath) {
    menuCache.valid=false;
    lessons=study::courses(ghostLesson.hasScore(),ghostLesson.hasStar(),ghostLesson.hasTigers());
    introExercise=lessons.front();
    log("Menu home: ghost demo, guided songs, more");
    log(std::string("Home lesson ") + lessonName(introExercise)
        + " notes=" + std::to_string(ghostLesson.noteCount(introExercise)));
    if (dataPath && *dataPath) {
        ghostLesson.openProfiles(dataPath);
        log("Hand profiles left="+std::to_string(ghostLesson.hasProfile(true))+
            " right="+std::to_string(ghostLesson.hasProfile(false)));
        duetPath=std::string(dataPath)+"/duet-best.v1";
        std::ifstream results(duetPath);
        int best;
        for(int& score:duetBest) if(results>>best && best>=0 && best<=100) score=best;
        notebook.open(std::string(dataPath)+"/mistakes.v1");
        history.open(std::string(dataPath) + "/history.v1");
        log("History loaded rows=" + std::to_string(history.rows().size()));
        settingsPath = std::string(dataPath) + "/piano-display.v1";
        std::ifstream saved(settingsPath);
        int level = 0;
        float pitch = 0, depth = 0;
        if (saved >> level >> pitch >> depth) {
            keyVisibility = std::clamp(level, 0, 2);
            int percent;
            if(saved>>percent) engine->hands.blend.load(percent,percent,percent);
            int staff;
            if(saved>>staff) showStaff=staff==1;
            int guide,bones;
            if(saved>>guide>>bones) engine->hands.blend.load(percent,guide,bones);
            int notesLevel;
            if(saved>>notesLevel) engine->hands.blend.loadNotes(notesLevel);
            if (alignkeys::plausiblePitch(pitch) && depth >= alignkeys::minDepth && depth <= alignkeys::maxDepth) {
                pianoScene.scl = {pitch / widthWhite, 1, depth / heightWhite};
                savedSize = true;
            }
        }
    }
    log("Practice blend loaded="+std::to_string(engine->hands.blend.percent));
    buildPiano();
    buildKeyboardOverlay();
    log("P121 keys " + std::to_string(pianoKeys.size()) + " first " +
        std::to_string(offset) + " last " + std::to_string(offset + numKeys - 1));
    ghostPad.geometry = engine->getGeometry(Mesh::rect);
    ghostPad.rot = {float(M_PI / 2), 0, 0};
    ghostPad.scl = {widthWhite - 2 * gap, .014f, 1.f};
    calibrationMark.geometry = engine->getGeometry(Mesh::rect);
    calibrationMark.rot = ghostPad.rot;

    loadMidi(0);
    createTiles();

    //center control panel: play/pause, timeline
    vec3 origin{-0.3, 0, 0};
    vec3 off{0, 0, 0.2};

    pauseButton.geometry = engine->getGeometry(Mesh::cube);
    pauseButton.pos = origin + off;
    pauseButton.scl = vec3{0.03, 0.02, 0.03};
    pauseButton.pressCol = color{0, 0, 0, 0}; //disable pressColor
    pauseButton.label = "播放";
    pianoScene.attach(pauseButton);
    waitButton.geometry = engine->getGeometry(Mesh::cube);
    waitButton.pos = pauseButton.pos + vec3{0, 0, 0.11f};
    waitButton.scl = pauseButton.scl;
    waitButton.label = "等弹对";
    pianoScene.attach(waitButton);

    off.x += 0.1;
    timeline.geometry = engine->getGeometry(Mesh::cube);
    timeline.pos = origin + off;
    timeline.scl = vec3{0.03, 0.02, 0.03};
    timeline.col = color{100, 100, 100, 255};
    timeline.label = "进度";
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
    songListScroll.label = "选曲";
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
    playbackSpeed.label = "倍速";
    playbackSpeed.labelRot = -M_PI/2;
    pianoScene.attach(playbackSpeed);

    off.z += 0.1;
    scrollSpeed.geometry = engine->getGeometry(Mesh::cube);
    scrollSpeed.pos = origin + off;
    scrollSpeed.scl = vec3{0.03, 0.02, 0.03};
    scrollSpeed.col = color{100, 100, 100, 255};
    scrollSpeed.label = "瀑布速度";
    scrollSpeed.labelRot = -M_PI/2;
    pianoScene.attach(scrollSpeed);

    off.z += 0.1;
    off.x += 0.015;
    toggleOutline.geometry = engine->getGeometry(Mesh::cube);
    toggleOutline.pos = origin + off;
    toggleOutline.scl = vec3{0.03, 0.02, 0.03};
    toggleOutline.col = color{0, 0, 150, 255};
    toggleOutline.pressCol = color{0, 0, 100, 255};
    toggleOutline.label = "校准";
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
    const double frameSeconds=std::chrono::duration<double>(now-lastFrame).count();
    double dt=std::min(.05,frameSeconds);
    const double nowSeconds = std::chrono::duration<double>(now.time_since_epoch()).count();
    lastFrame = now;
    engine->sound.uiFrame();
    const bool a=engine->isButtonPressed(IO::aButton);
    const bool b=engine->isButtonPressed(IO::bButton);
    const bool x=engine->isButtonPressed(IO::xButton);
    const bool y=engine->isButtonPressed(IO::yButton);
    const bool rightTrigger = engine->isButtonPressed(IO::rightTrigger);
    const bool rightTriggerEdge = rightTrigger && !prevRightTrigger;
    prevRightTrigger = rightTrigger;
    bool playEdge=a && !prevA, flipEdge=b && !prevB;
    prevA=a; prevB=b;
    bool yEdge = y && !prevY;
    prevY = y;
    const bool menuEdge = scene->rightStickClick && !prevMenu;
    prevMenu = scene->rightStickClick;
    const bool focused = scene->practiceVisible && scene->headValid;
    const bool homeGesture=introPage==IntroPage::Home;
    const bool replayGesture=introPage==IntroPage::Lesson && ghostLesson.phase()==ghost::Phase::Complete;
    const bool basicGesture=introPage==IntroPage::Lesson && keyboardAligned && !ghostLesson.fitting() && !replayGesture;
    const bool playingGesture=introPage==IntroPage::Leap && placed;
    const bool alignGesture=calibration!=Calibration::Off && (introPage==IntroPage::Align || introPage==IntroPage::Free);
    const bool fitGesture=introPage==IntroPage::Lesson && ghostLesson.fitting();
    const bool freeGesture=introPage==IntroPage::Free && !helpOpen && calibration==Calibration::Off;
    const bool pausedGesture=(basicGesture && lessonPaused) || (playingGesture && leap->paused);
    float distances[2][2];
    engine->hands.pinchDistances(std::max(scene->headPosition.y-.29f,
        keyboardAligned && !alignGesture && !homeGesture?pianoScene.pos.y+.19f:scene->headPosition.y-.29f),distances);
    const bool handsFree=!playEdge && !flipEdge && !a && !b && !x && !y && !rightTrigger &&
        !menuEdge && std::abs(scene->rightStick.y)<.28f && std::abs(scene->rightStick.x)<.28f;
    using Bar=handinput::FloatingBar;
    const auto barAction=updateBar(float(dt),focused && handsFree && !frame.reset && (frame.changes.empty() || tools.held==Bar::Move || transport().held==Bar::Move));
    const bool barBusy=tools.grid || tools.near || tools.layerNear || tools.quiet>0 || transport().near || transport().quiet>0;
    using Quick=practice::PalmMenu;
    const bool palmWasOpen=palm.open;
    const bool canOpen=!audition && !barBusy && focused && handsFree && !helpOpen && calibration==Calibration::Off &&
        scene->originChanges.empty() && picker.preview<0 && (basicGesture || replayGesture || playingGesture);
    auto quick=updatePalm(canOpen,!frame.changes.empty() || frame.reset,dt);
    if(barAction==Bar::Align && !freeGesture && !alignGesture)quick=Quick::Align;
    if(barAction==Bar::Restart)quick=Quick::Restart;
    const bool palmBusy=palmWasOpen || palm.open || palm.raised>0 || palm.blocked;
    if(palmWasOpen && !palm.open) {
        gestures.quiet=.38;
        dock.release();
    }
    handinput::Point midpoint;
    const int previousGrip=grip.mode;
    grip.nearby=false;
    if(homeGesture && !scroll.moving && focused && window.valid && handsFree && gestures.quiet<=0 &&
       menu.page!=PianoMenu::Page::History && !frame.reset && (frame.changes.empty() || homeTools.held==Bar::Move)) {
        float pinch[2][2];
        engine->hands.pinchDistances(scene->headPosition.y-.80f,pinch);
        const auto inverse=(translate(window.center)*rotate(window.rotation)).InvertedHomogeneousTransform();
        auto l=engine->hands.indexTip(true,false),r=engine->hands.indexTip(false,false);
        auto frameSize=handinput::Grip::frame(menu.page==PianoMenu::Page::More,
            menu.page==PianoMenu::Page::Songs || menu.page==PianoMenu::Page::Shows);
        const float scale=menuScale();
        auto localTip=[&](vec3 p){
            auto v=inverse.Transform(p);
            return vec3{v.x/scale,v.y/scale,v.z};
        };
        bool paired=l && r && handinput::Grip::pair(frameSize,scale,localTip(*l),localTip(*r));
        bool lost=(!l || pinch[0][0]<0 || !r || pinch[1][0]<0) &&
            pinch[0][0]<.052f && pinch[1][0]<.052f;
        if(!handinput::Grip::pinched(pinch[0][0],grip.mode&1,paired))l.reset();
        if(!handinput::Grip::pinched(pinch[1][0],grip.mode&2,paired))r.reset();
        paired=paired && l && r;
        auto over=[&](handinput::Point p) {
            return p && handinput::Grip::over(inverse.Transform(*p),menuScale(),menu.page==PianoMenu::Page::More,
                menu.page==PianoMenu::Page::Songs || menu.page==PianoMenu::Page::Shows);
        };
        grip.nearby=over(engine->hands.indexTip(true,false)) || over(engine->hands.indexTip(false,false));
        homeTools.setup(1+int(menu.page),0);
        homeTools.add(Bar::Older,"缩小");homeTools.add(Bar::Newer,"放大");
        const float base=handinput::Grip::bar(menu.page==PianoMenu::Page::More)*.001f*menuScale()-.020f;
        handinput::Point tips[2];
        for(int i=0;i<2;i++)if(auto p=engine->hands.indexTip(i==0,false))
            tips[i]=inverse.Transform(*p)-vec3{0,base,0};
        const float open[2]={-1,-1};
        if(!grip.mode && !paired) {
            auto hit=homeTools.tick(tips,open,float(dt));
            if(hit!=Bar::None)engine->sound.button();
            if(hit==Bar::Older || hit==Bar::Newer)
                grip.zoom=std::clamp(grip.zoom+(hit==Bar::Older?-.1f:.1f),.75f,1.45f);
            if(hit==Bar::Move) log("Drag home start");
            midpoint=homeTools.dragPoint(tips,window,rotate(window.rotation));
        } else homeTools.release();
        if(homeTools.held!=Bar::Move && !homeTools.near && (!pointer.pressed || paired))
            midpoint=grip.tick(l,r,over(l),over(r),float(dt),paired,lost);
        else grip.release();
        if(midpoint || paired) {scroll.clear();pointer.clear();}
    } else {grip.release();homeTools.release();}
    if(previousGrip!=grip.mode) {
        log("Menu grip mode="+std::to_string(grip.mode));
        window.drag=false;
        if(!grip.mode) gestures.quiet=.25;
        else if(!previousGrip || grip.mode==3) engine->sound.button();
    }
    if(!homeGesture) scroll.clear();
    const auto gesture=gestures.tick(!homeGesture && !audition && !scroll.moving && !barBusy && !homeTools.near && focused && handsFree && !palmBusy && !midpoint && ((alignGesture && calibrationMethod!=CalibrationMethod::Corners) || (calibration==Calibration::Off &&
        (homeGesture || replayGesture || basicGesture || playingGesture || freeGesture || fitGesture))),!frame.changes.empty() || frame.reset,
        homeGesture || replayGesture || alignGesture || fitGesture || freeGesture || pausedGesture ||
        (playingGesture && moonPractice.enabled && moonPractice.done()),
        dt,distances);
    using G=practice::Gesture;
    if(gesture!=G::None) log("Pinch action="+std::to_string(int(gesture)));
    if(!freeGesture && !homeGesture) playEdge|=gesture==G::Accept;
    if(pausedGesture && gesture==G::Next) yEdge=true;
    if(!homeGesture) pointer.clear();
    flipEdge|=gesture==G::Back;
    // A resumed or reconnected controller may already report a held button.
    bool calibrationEdge = false;
    bool shortX = false;
    if (!scene->placementInputActive || !focused) {
        xArmed = false;
        xHeld = 0;
    } else if (!x) {
        shortX = xArmed && xHeld > 0;
        xArmed = true;
        xHeld = 0;
    } else if (xArmed) {
        xHeld += dt;
        if (xHeld >= .65) {
            calibrationEdge = true;
            xArmed = false;
        }
    }
    if(focused && (playEdge || flipEdge || yEdge || menuEdge || shortX || calibrationEdge ||
        gesture!=G::None || (rightTriggerEdge && (alignGesture || helpOpen))))
        engine->sound.button();
    if(alignGesture && barAction==Bar::Align)startCalibration(CalibrationMethod::Corners);
    if(barAction==Bar::Black)startCalibration(CalibrationMethod::BlackKeys);
    if(barAction==Bar::Visibility){keyVisibility=(keyVisibility+1)%3;saveDisplaySettings();}
    if(freeGesture)freeControl(barAction);
    if(barAction==Bar::Drill && !dock.errors.empty()){
        int start=dock.drill(dockCount());
        if(start>=0){
            recall=false;
            if(introPage==IntroPage::Lesson){
                ghostLesson.seekPractice(start,ghost::Phase::Follow,true);
                lessonPaused=true;lessonReview={};
            }else{
                seekDock(start);
                leap->paused=true;
            }
            gestures.quiet=.35;
        }
    }
    if(barAction==Bar::Play)playEdge=true;
    if(barAction==Bar::Back)flipEdge=true;
    const bool independent=barAction==Bar::Alternate && captured() && introPage==IntroPage::Leap &&
        moonPractice.enabled && moonPractice.done() && !dock.segment;
    if(independent) playEdge=true;
    else if(barAction==Bar::Alternate)yEdge=true;
    if(barAction==Bar::Staff)shortX=true;
    if(quick==Quick::Play) playEdge=true;
    if(quick==Quick::Home) flipEdge=true;
    if(quick==Quick::Restart) {
        resumeMoon=false;
        if(playingGesture) wantLeap=true;
        beginIntroLesson();
    }
    if(quick==Quick::Align) {
        if(playingGesture && moonPractice.enabled && duet<0) {
            if(moonPractice.completed() && !moonPractice.done()) saveMoonProgress();
            resumeMoon=progressForWork().saved[part]>0;
        }
        wantLeap=playingGesture;
        alignOnly=false;
        introPage=IntroPage::Align;
        startCalibration(CalibrationMethod::Corners);
        calibrationEdge=true;
    }
    bool placementChanged = false;
    while (!scene->originChanges.empty() && scene->originChanges.front().time<=scene->displayTime) {
        auto change=scene->originChanges.front();
        scene->originChanges.pop_front();
        placementChanged = true;
        if (calibration != Calibration::Off) {
            startCalibration(calibrationMethod);
            log("Keyboard calibration restarted: LOCAL origin changed");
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
    if(scene->headValid && !placed &&
        alignkeys::view(forward.x,forward.z,pianoScene.rot.y)){
        const float yaw=pianoScene.rot.y;
        pianoScene.pos=head-vec3{0.48f*std::sin(yaw),0.42f,0.48f*std::cos(yaw)};
        placed=true;
        placementChanged = true;
        keyboardAligned = false;
        log("Keyboard centered: initial or recovered origin");
    }
    bool windowMoving=false;
    if(focused && homeGesture && menu.page!=PianoMenu::Page::History) {
        if(homeGesture && menuEdge) {window=handinput::Window::menu();grip={};scroll.clear();}
        windowMoving=(!placementChanged && grip.tablet(window,engine->hands.wristCenter(),float(dt))) || window.update(head,scene->headViewForward,placementChanged,homeGesture,
            midpoint,scene->leftStick.x,scene->leftStick.y,float(dt),grip.mode!=3);
        if(windowMoving || menuEdge || homeTools.near) pointer.clear();
    } else {
        window.valid=false;
        window.drag=false;
    }
    if(alignGesture && (calibrationMethod==CalibrationMethod::Corners || calibration==Calibration::Preview) && focused && !placementChanged && !calibrationEdge) {
        using namespace trimui;
        bool ready=calibration==Calibration::Preview;
        if(!ready && !online && !dwellMode && !fingerAnchor && calibration==Calibration::FirstFront &&
           (engine->hands.visible(true) || engine->hands.visible(false))) {
            dwellMode=true;handGuide=true;tap={};
        }
        if(ready && !trimReady) {
            trimReady=true;
            trimTouch={};
            if(savedSize && calibrationMethod==CalibrationMethod::Corners) alignkeys::adjust(preview,0,0,widthWhite*pianoScene.scl.x-preview.pitch,
                                              heightWhite*pianoScene.scl.z-preview.depth);
            trimStart=preview;
        }
        trimWindow=tools.pose;
        const bool moving=barBusy || tools.page!=2;
        Id hit=None;
        if(trimWindow.valid && !moving && !playEdge && !flipEdge && !shortX && !yEdge) {
            const auto inv=(translate(trimWindow.center)*rotate(trimWindow.rotation)).InvertedHomogeneousTransform();
            const Layout layout(ready,trimExpanded);
            int clicked=-1;
            for(int side=0;side<2;side++) {
                auto tip=engine->hands.indexTip(side==0,false);
                if(!tip){trimTouch.miss(side,float(dt));continue;}
                auto q=tools.local(inv.Transform(*tip));
                auto& finger=trimTouch.fingers[side];
                if(std::abs(q.x)>.235f || std::abs(q.y)>(trimExpanded?.15f:.105f) || q.z<-.18f || q.z>.16f) {
                    finger={};continue;
                }
                const auto prior=finger.hover;
                const bool wasArmed=finger.armed;
                auto action=finger.tick(side,q.x*1000,q.y*1000,q.z-.002f,layout);
                if(action!=None && (clicked<0 || side==trimTouch.owner)) {
                    hit=action;clicked=side;
                }
                if(action!=None || prior!=finger.hover || wasArmed!=finger.armed)
                    log("Alignment pointer hand="+std::to_string(side)+" target="+std::to_string(finger.hover)+
                        " gapMm="+std::to_string(int(std::round(finger.depth*1000)))+" armed="+std::to_string(finger.armed));
            }
            trimTouch.show(clicked>=0?clicked:trimTouch.select());
        } else trimTouch={};
        if(hit!=None) {
            engine->sound.button();
            log("Alignment tap id="+std::to_string(int(hit)));
            if(hit==Back)flipEdge=true;
            else if(hit==Retry)shortX=true;
            else if(hit==Confirm)playEdge=true;
            else if(hit==Expand)trimExpanded=true;
            else {
                if(hit==Reset){preview=trimStart;cornerTrim={};}
                else apply(hit,preview,cornerTrim);
                checkedZones=0;feedback=0;
                log("Alignment trim pitchMm="+std::to_string(preview.pitch*1000)+" depthMm="+std::to_string(preview.depth*1000));
            }
        }
    } else trimTouch={};
    const bool leavingDemo=audition && (flipEdge || calibrationEdge || !keyboardAligned);
    if(leavingDemo) {
        finishAudition();
        flipEdge=playEdge=yEdge=false;
    } else if(barAction==Bar::Listen && keyboardAligned && !calibrationEdge) {
        startAudition();
    }
    if(audition) {
        auto& paused=basicGesture?lessonPaused:leap->paused;
        if(barAction==Bar::Again || (playEdge && audition->ended)) {
            seekDock(0);
            paused=false;
            playEdge=false;
        }
        if(basicGesture && yEdge) {
            cycleLessonSpeed();
            yEdge=false;
        }
    }
    const bool panelInput=duet<0 && introPage==IntroPage::Leap && moonPractice.enabled && leap->paused &&
        !moonPractice.done() && placed && focused && calibration==Calibration::Off && !calibrationEdge;
    const int previousPreview=picker.preview;
    picker.move(scene->rightStick.x,scene->rightStick.y,int(part),panelInput);
    if(panelInput && picker.preview!=previousPreview)engine->sound.button();
    if(!barBusy && !palmBusy && (basicGesture || playingGesture) && focused && !placementChanged && !calibrationEdge && handsFree &&
       calibration==Calibration::Off && !playEdge && !frame.reset && frame.changes.empty() &&
       gesture==G::None && !flipEdge && picker.preview<0 && gestures.quiet<=0 &&
       (basicGesture || !moonPractice.enabled || !moonPractice.done())) {
        if(!recall && (basicGesture?ghostLesson.phase()!=ghost::Phase::Complete:recitalReady() && !leap->gap()) && touchDock()) playEdge=true;
    } else dock.release();
    const bool cancelPick=panelInput && flipEdge && picker.preview>=0;
    if(cancelPick) picker.reset();
    if(pausedGesture && gesture==G::Previous) shortX=true;
    const bool stepBack=focused && captured() && barAction==Bar::Bridge && recorded::bridge(recordedRow())>=0;
    const bool nextCoursePressed=stepBack || (focused && barAction==Bar::NextLesson);
    const bool returnHome = nextCoursePressed || (focused && !cancelPick &&
        ((flipEdge && (introPage == IntroPage::Align || introPage == IntroPage::Lesson || introPage == IntroPage::Leap)) ||
         ((shortX || flipEdge) && introPage == IntroPage::Free && calibration == Calibration::Off && !helpOpen)));
    const bool homeInput = returnHome || introPage == IntroPage::Home;
    if (calibrationEdge && !homeInput && quick!=Quick::Align) {
        if (introPage == IntroPage::Lesson || introPage == IntroPage::Leap) introPage = IntroPage::Align;
        startCalibration(calibration == Calibration::Off ? CalibrationMethod::BlackKeys : calibrationMethod);
    }
    const bool wasBusy = homeInput || calibration != Calibration::Off || helpOpen;
    if (returnHome) {
        if(introPage==IntroPage::Leap && moonPractice.enabled && moonPractice.completed() && !moonPractice.done())
            saveMoonProgress();
        int next=stepBack?recorded::bridge(recordedRow()):nextCoursePressed?nextLessonRow():-1;
        showIntroHome();
        if(nextCoursePressed) {
            if(next>=0) openCourse(next);
            else {menu.page=PianoMenu::Page::Songs;menu.row=(realMenu()?recorded::count:courseCount())-1;}
        }
    } else if (introPage == IntroPage::Home) {
        const auto prevPage=menu.page;
        const int prevRow=menu.row;
        const bool detailPage=prevPage==PianoMenu::Page::Shows && menu.work>=0;
        const bool parts=detailPage && prevRow>0;
        int choice=-1;
        if(parts && focused && !playEdge && !flipEdge)
            choice=yEdge?workui::Review:shortX?workui::Restart:-1;
        const int move=barAction==Bar::Older?-1:barAction==Bar::Newer?1:gesture==G::Next?1:gesture==G::Previous?-1:menu.navigate(scene->rightStick.x,scene->rightStick.y,focused);
        if(focused && !homeTools.near && homeTools.quiet<=0 && !windowMoving && window.valid && handsFree && !move && !flipEdge && !playEdge &&
           gesture==G::None && gestures.quiet<=0 && prevPage!=PianoMenu::Page::History) {
            const auto inverse=(translate(window.center)*rotate(window.rotation)).InvertedHomogeneousTransform();
            auto tip=[&](bool left) -> handinput::Point {
                auto p=engine->hands.indexTip(left,false);
                if(!p) return {};
                auto q=inverse.Transform(*p);
                return q;
            };
            const int count=menu.size(librarySize(),0,extraSongs(),studies());
            const int visible=std::min(count,5);
            auto right=tip(false),left=tip(true);
            const bool library=prevPage==PianoMenu::Page::Shows || prevPage==PianoMenu::Page::Songs;
            const int end=count-visible;
            const float factor=menuScale();
            if(!library)scroll.clear();
            if(library)scroll.catchTouch(right,left,factor);
            const bool consumed=library && scroll.tick(scroll.owner==1?left:right,factor,end,menu.row,float(dt));
            int hit=-1;
            const int pressedRow=pointer.pressed?pointer.target:-1;
            if(consumed) {
                if(pressedRow>=0) log("Menu drag from="+std::to_string(pressedRow));
                pointer.clear();
            }
            else {
                int first=std::clamp(menu.row-2,0,end);
                const auto& activeTip=pointer.owner==1?left:right;
                const float downX=pointer.contactX*factor,downY=pointer.contactY*factor;
                hit=pointer.tick(right,left,prevPage==PianoMenu::Page::Home,library,
                    first,visible,dt,inverse.Transform(head),factor,prevPage==PianoMenu::Page::Songs,parts);
                if(pressedRow<0 && pointer.pressed) log("Menu down target="+std::to_string(pointer.target)+" hand="+std::to_string(pointer.owner));
                if(pressedRow>=0 && hit<0 && !pointer.pressed) {
                    log("Menu cancel target="+std::to_string(pressedRow)+
                        " next="+std::to_string(pointer.target)+
                        (activeTip ? " dxMm="+std::to_string(activeTip->x*1000-downX)+
                         " dyMm="+std::to_string(activeTip->y*1000-downY)+
                         " zMm="+std::to_string(activeTip->z*1000) : " tracking lost"));
                }
                if(library && end>0 && pointer.pressed && pointer.target>=0 && pointer.target<count) {
                    if(scroll.owner<0) scroll.begin(pointer.owner,pointer.contactY,first);
                } else scroll.clear();
            }
            if(hit>=0) {
                if(hit>=handinput::Pointer::Tier && hit<handinput::Pointer::Tier+3 && prevPage==PianoMenu::Page::Songs) {
                    scroll.clear();
                    int tier=hit-handinput::Pointer::Tier;
                    menu.row=realMenu()?recorded::firstRow(tier):coordination::startRow(int(lessons.size()),tier);
                } else if(hit==handinput::Pointer::Shelf && catalogReady() && prevPage==PianoMenu::Page::Songs) {
                    realShelf=!realShelf;
                    scroll.clear();
                    menu.row=std::max(0,shelfSuggestion());
                    log(realShelf?"Recorded catalog":"Adapted catalog");
                } else if(hit==handinput::Pointer::Record && prevPage==PianoMenu::Page::Songs)yEdge=true;
                else if(hit==handinput::Pointer::Back) flipEdge=true;
                else if(hit==handinput::Pointer::Play) playEdge=true;
                else if(parts && hit>=handinput::Pointer::Work && hit<handinput::Pointer::Work+3)
                    choice=hit-handinput::Pointer::Work;
                else if(hit<count) {menu.row=hit;playEdge=!detailPage || hit==0;}
                gestures.quiet=.35;
                engine->sound.button();
                log("Menu touch "+std::to_string(hit));
            }
        } else {pointer.clear();scroll.clear();}
        if(parts && choice>=0 && !move && !flipEdge){
            shortX=yEdge=false;
            auto mode=progressForWork().partAt(prevRow-1);
            playEdge=workui::enabled(choice,progressForWork().saved[mode]>0,int(workErrors[mode].marks().size()));
        }
        int previousWork=menu.work;
        auto action=menu.update(move,focused && playEdge,focused && flipEdge,
                                      librarySize(),int(history.rows().size()),progressForWork().recent(),extraSongs(),
                                      shelfSuggestion(),studies());
        if(move && focused && menu.row!=prevRow)engine->sound.button();
        if(menu.work!=previousWork) {
            scroll.clear();pointer.clear();
            workErrors={};
            if(menu.work>=0 && !moonPath.empty()){
                for(auto mode:{MoonParts::Both,MoonParts::Left,MoonParts::Right})
                    workErrors[mode].bind(moonPath+repertoire::suffix(menu.piece(),mode)+".errors-v1",
                                          totals[menu.piece()][mode]);
            }
        }
        if(focused && !move && !flipEdge && !playEdge && yEdge && !realMenu() && prevPage==PianoMenu::Page::Songs) {
            const int idx=menu.row;
            if(idx>=0 && (idx<int(lessons.size()) || (idx>=int(lessons.size())+3 && idx<int(lessons.size())+3+study::extra))) {
                int recent=history.latest(study::courseAt(lessons,idx));
                if(recent>=0) menu.records(recent);
            }
        }
        if(focused && !move && playEdge && !flipEdge && prevPage==PianoMenu::Page::History && !history.rows().empty()) {
            const auto exercise=history.rows()[menu.row].exercise;
            int index=study::rowOf(lessons,exercise);
            if(index>=0) {
                realShelf=false;
                menu.song=index;
                action=PianoMenu::Action::Practice;
            }
        }
        if(menu.page!=prevPage || menu.row!=prevRow)
            log("Menu page="+std::to_string(int(menu.page))+" row="+std::to_string(menu.row));
        using Action=PianoMenu::Action;
        switch(action) {
            case Action::Study: {
                moonPractice.enabled=moonActive=false;
                const int start=PianoLeap::cuts[menu.studyRow],end=PianoLeap::cuts[menu.studyRow+1];
                studyClip.frames.assign(studySource.frames.begin()+start,studySource.frames.begin()+end);
                leap=&studyClip;
                wantLeap=true;
                beginIntroLesson();
                break;
            }
            case Action::LiveMoon:
            case Action::Moon:
            case Action::Demo:
                moonPractice.enabled=false;
                moonActive=action==Action::Moon;
                leap=moonActive ? &simulatedClip : action==Action::LiveMoon ? &performanceClip() : &chopinClip;
                if(moonActive && leap->frames.empty()) moon::build(*leap);
                if (!leap->frames.empty()) {
                    wantLeap=true;
                    beginIntroLesson();
                }
                break;
            case Action::Practice:
            case Action::MoonLesson:
            case Action::Fit:
                pendingSpot=-1;
                if(action==Action::Practice && !realMenu() && menu.song==courseCount()) {
                    menu.song=notebook.pending(lessons,ghostLesson);
                    if(menu.song<0) break;
                    pendingSpot=notebook.get(study::courseAt(lessons,menu.song));
                }
                if(action==Action::Practice) {openCourse(menu.song);break;}
                moonPractice.enabled=action==Action::MoonLesson;
                if(moonPractice.enabled) {
                    wantLeap=true;
                    part=progressForWork().partAt(menu.moonRow);
                    pendingReview=parts && choice==workui::Review;
                    resumeMoon=!pendingReview && choice!=workui::Restart && progressForWork().saved[part];
                    if(part!=MoonParts::Both) MoonParts::select(soloClip,performanceClip(),part);
                    moonActive=false;
                    leap=part==MoonParts::Both?&performanceClip():&soloClip;
                }
                refit=action==Action::Fit;
                if(keyboardAligned) beginIntroLesson();
                else { introPage=IntroPage::Align; startCalibration(); }
                break;
            case Action::Align:
                alignOnly=true;
                introPage=IntroPage::Align;
                startCalibration();
                break;
            case Action::Toggle:
                strictPractice=!strictPractice;
                log(strictPractice ? "Practice strict" : "Practice normal");
                break;
            case Action::Free:
                introPage=IntroPage::Free;
                break;
            default: break;
        }
    } else if (calibration != Calibration::Off) {
        if (focused && !rightTrigger && !calibrationEdge) calibrationTriggerArmed = true;
        if (!focused) calibrationTriggerArmed = false;
        if (focused && flipEdge) {
            calibration = Calibration::Off;
            calibrationCursor.reset();
            log("Keyboard calibration cancelled");
        } else if (alignGesture && gesture==G::Next) {
            startCalibration(CalibrationMethod::Corners);
        } else if (focused && introPage==IntroPage::Align && !calibrationEdge && yEdge) {
            startCalibration(calibrationMethod==CalibrationMethod::Corners ?
                CalibrationMethod::BlackKeys : CalibrationMethod::Corners);
        } else if (focused && alignGesture && !calibrationEdge && shortX) {
            startCalibration(calibrationMethod);
        } else if (calibration == Calibration::Preview) {
            if (focused) {
                if(calibrationMethod==CalibrationMethod::Corners) {
                    if(cornerTrim.update(preview,scene->leftStick.x,scene->leftStick.y,
                                        scene->rightStick.x,scene->rightStick.y)) {
                        checkedZones=0;
                        feedback=0;
                        log("Corner shift xMm="+std::to_string(cornerTrim.x)+" zMm="+std::to_string(cornerTrim.z)
                            +" heightMm="+std::to_string(cornerTrim.h)+" yawTenths="+std::to_string(cornerTrim.angle));
                    }
                    if(frame.reset || !online) checkedZones=0;
                    else for(const auto& e:frame.changes) if(e.down) checkCornerKey(e.note);
                } else {
                    const bool tiltKeyboard = introPage == IntroPage::Free && engine->isButtonPressed(IO::rightSqueeze);
                    const float lateral = stickAxis(scene->leftStick.x) * float(dt);
                    const float reach = stickAxis(scene->leftStick.y) * float(dt);
                    alignkeys::adjust(preview,
                        tiltKeyboard ? 0.f : .065f * lateral,
                        tiltKeyboard ? 0.f : -.065f * reach,
                        stickAxis(scene->rightStick.x) * .0016f * float(dt),
                        stickAxis(scene->rightStick.y) * .048f * float(dt),
                        tiltKeyboard ? -.42f * lateral : 0.f);
                    if (tiltKeyboard) preview.center.y += .045f * reach;
                    if (menuEdge && introPage == IntroPage::Free) {
                        alignkeys::adjust(preview, 0, 0, widthWhite - preview.pitch, heightWhite - preview.depth);
                        log("Keyboard preview reset to P-121 reference dimensions");
                    }
                }
                if (playEdge) {
                    pianoScene.pos = preview.center;
                    pianoScene.rot.y = preview.yaw;
                    pianoScene.scl = {preview.pitch / widthWhite, 1, preview.depth / heightWhite};
                    placementMethod = calibrationMethod;
                    placed = keyboardAligned = savedSize = true;
                    placementChanged = true;
                    calibration = Calibration::Off;
                    saveDisplaySettings();
                    log("Keyboard calibration confirmed pitchMm=" + std::to_string(preview.pitch * 1000.f)
                        + " depthMm=" + std::to_string(preview.depth * 1000.f)
                        + " anchor=" + (placementMethod==CalibrationMethod::Corners?"corners":placementMethod == CalibrationMethod::BlackKeys ? "C#4" : "C4"));
                    if (alignOnly) showIntroHome();
                    else if (introPage == IntroPage::Align) beginIntroLesson();
                    else if (ghostLesson.active()) beginGhost(ghostLesson.exercise());
                }
            }
        } else {
            const bool quickShortcutHeld = introPage == IntroPage::Free && bothTriggers;
            const bool capture = calibrationTriggerArmed && rightTriggerEdge &&
                                 !calibrationEdge && !quickShortcutHeld && !placementChanged;
            if(alignGesture && calibrationMethod==CalibrationMethod::Corners &&
               !capture && (fingerAnchor || dwellMode || calibration==Calibration::FirstFront)) {
                if(!dwellMode && !fingerAnchor) updateCalibration(controllers[1],false);
                updateHandAlignment(dt,frame.reset || placementChanged || !focused,frame.changes);
            } else if(!fingerAnchor) {
                if(capture) {
                    tap={};dwellMode=false;handGuide=false;
                }
                updateCalibration(controllers[1], capture,barAction==Bar::Mark);
            }
            if (rightTrigger) calibrationTriggerArmed = false;
        }
    } else if (helpOpen) {
        if (focused && (menuEdge || flipEdge)) {
            helpOpen = false;
            log("Display help closed");
        } else if (focused && rightTriggerEdge) {
            pianoScene.rot.y=std::remainder(pianoScene.rot.y+float(M_PI),float(2*M_PI));
            placementChanged=true;
            keyboardAligned=false;
            helpOpen=false;
            log("Keyboard manually flipped");
        } else if (focused && shortX) {
            startCalibration(CalibrationMethod::WhiteKeys);
        } else if (focused && yEdge) {
            startCalibration(CalibrationMethod::MeasureSize);
        } else if (focused && playEdge) {
            helpOpen = false;
            if (placed) {
                preview = {pianoScene.pos, pianoScene.rot.y, widthWhite * pianoScene.scl.x,
                    heightWhite * pianoScene.scl.z, anchorFor(placementMethod)};
                calibration = Calibration::Preview;
                calibrationMethod = placementMethod;trimReady=trimExpanded=false;trimTouch={};cornerTrim={};
                log("Keyboard adjustment preview opened");
            } else {
                startCalibration();
            }
        } else if (focused) {
            const float direction = scene->rightStick.x;
            if (std::abs(direction) < .28f) visibilityStickCentered = true;
            if (visibilityStickCentered && std::abs(direction) > .66f) {
                visibilityStickCentered = false;
                const int level = std::clamp(keyVisibility + (direction > 0 ? 1 : -1), 0, 2);
                if (level != keyVisibility) {
                    keyVisibility = level;
                    saveDisplaySettings();
                    log("Keyboard visibility level=" + std::to_string(level));
                }
            }
        }
    } else if (introPage == IntroPage::Free && !bothTriggers && focused &&
               menuEdge) {
        helpOpen = true;
        visibilityStickCentered = false;
        log("Display help opened");
    } else if (introPage == IntroPage::Free && bothTriggers && focused &&
               scene->trackedController[0].positionTracked && scene->trackedController[2].positionTracked) {
        const auto& left = controllers[0].pos;
        const auto& right = controllers[1].pos;
        const auto center = (left + right) / 2.f;
        const auto delta = right - left;
        const auto pitch = alignkeys::quickPitch(std::hypot(delta.x, delta.z));
        if (pitch && std::abs(delta.y) <= alignkeys::maxHeightDifference &&
            alignkeys::fit(delta.x, delta.z, head.x-center.x, head.z-center.z, pianoScene.rot.y)) {
            pianoScene.pos = center - vec3{0, alignkeys::cursorDrop, 0};
            placementMethod = CalibrationMethod::WhiteKeys;
            placed = true;
            placementChanged = true;
            if (!savedSize) pianoScene.scl.x = *pitch / widthWhite;
            if (!keyboardAligned) log("Keyboard quick alignment pitchMm=" + std::to_string(widthWhite * pianoScene.scl.x * 1000.f));
            keyboardAligned = true;
        }
    } else if (introPage == IntroPage::Leap) {
        if (panelInput && playEdge && picker.preview>=0 && !flipEdge) {
            const int rate=leap->rate;
            if(moonPractice.completed()) saveMoonProgress();
            part=MoonParts::Part(picker.preview);
            picker.reset();
            menu.moonRow=int(part);
            resumeMoon=progressForWork().saved[part]>0;
            if(part!=MoonParts::Both) MoonParts::select(soloClip,performanceClip(),part);
            leap=part==MoonParts::Both?&performanceClip():&soloClip;
            wantLeap=true;
            beginIntroLesson();
            leap->rate=rate;
        } else if (focused && playEdge && !flipEdge) {
            if (!recitalReady()) { alignOnly=false; introPage=IntroPage::Align; startCalibration(); }
            else {
                if (moonPractice.enabled && moonPractice.done()) {
                    recall=independent;
                    dock={};
                    moonPractice.restart(*leap);
                    if(duet>=0) leap->rate=captured()?recorded::rate(recordedRow()):2;
                }
                else if (leap->gap()) leap->cursor=0;
                else leap->paused=!leap->paused;
                log(std::string(duet>=0?"Duet":leap==&studyClip?"Study105":moonPractice.enabled?"Moon practice":liveMoon()?"Live performance":moonActive?"Moonlight":"Chopin")+(leap->paused?" paused":" playing"));
            }
        }
        const bool sideways=panelInput && std::abs(scene->rightStick.x)>std::abs(scene->rightStick.y);
        const int speedStep=menu.vertical(scene->rightStick.y,focused && !sideways);
        if (focused && (yEdge || speedStep)) {
            if(speedStep)engine->sound.button();
            leap->fineSpeed=0;
            leap->rate=yEdge ? (leap->rate+1)%3 : std::clamp(int(leap->rate)-speedStep,0,2);
            log((duet>=0?"Duet speed=":leap==&studyClip?"Study105 speed=":liveMoon()?"Moon81 speed=":moonActive?"Moonlight speed=":"Chopin speed=")+std::to_string(leap->speed()));
        }
    }
    const bool aligning = (bothTriggers && introPage == IntroPage::Free) ||
                          wasBusy || calibration != Calibration::Off || helpOpen;
    if(shortX && focused && placed && !aligning &&
       (introPage==IntroPage::Lesson || (introPage==IntroPage::Leap && moonPractice.enabled))) {
        showStaff=!showStaff;
        saveDisplaySettings();
    }
    if(frame.reset){lastKey=-1;feedback=0;}
    feedback=std::max(0.0,feedback-dt);
    for(const auto& change:frame.changes)if(change.down){
        lastKey=change.note;feedback=1.25;
        lastWrong=waitEnabled && !isPaused && gate.waiting(currentTime) && !gate.expected()[lastKey];
    }

    const bool lessonInput = !aligning && scene->practiceVisible;
    const bool ghostToggle = introPage == IntroPage::Free && lessonInput &&
        (barAction==Bar::Ghost || (playEdge && engine->isButtonPressed(IO::rightSqueeze)));
    if (replayGesture && introPage==IntroPage::Lesson && lessonInput && focused &&
        !playEdge && !flipEdge && (yEdge || gesture==G::Next) && (!dock.segment || ghostLesson.drilling()) &&
        ghostLesson.reviewPhrase()) {
        dock={};
        dock.segment=true;
        lessonPaused=false;
        lessonReview={};
        lastKey=-1;
        feedback=0;
        log("Phrase review start="+std::to_string(ghostLesson.firstShown()+1)+" end="+std::to_string(ghostLesson.endShown()));
    }
    if (basicGesture && lessonInput && focused && yEdge && !playEdge && !flipEdge) {
        if (lessonPaused) { if(!ghostLesson.pulse()) cycleLessonSpeed(); }
        else if (ghostLesson.phase()==ghost::Phase::Watch) {dock={};ghostLesson.skipWatch();}
    }
    if (introPage == IntroPage::Lesson && playEdge && lessonInput && focused) {
        if (!keyboardAligned) {
            introPage = IntroPage::Align;
            startCalibration();
        } else if (ghostLesson.fitting()) {
            beginGhost(introExercise);
            log("Hand fit skipped");
        } else if (basicGesture) {
            lessonPaused=!lessonPaused;
            feedback=0;
            log(lessonPaused?"Lesson pause":"Lesson resume");
        } else if (ghostLesson.phase() == ghost::Phase::Complete) {
            beginIntroLesson();
        }
    } else if (introPage == IntroPage::Free) {
        if (ghostToggle && ghostLesson.active()) endGhost();
        else if (((yEdge && scene->demoInputActive) || barAction==Bar::Side) && lessonInput && ghostLesson.active()) {
            freeExercise = freeExercise == ghost::Exercise::FiveFingers
                ? ghost::Exercise::ThreeFingers : ghost::Exercise::FiveFingers;
            beginGhost(freeExercise);
        } else if (ghostToggle || (playEdge && lessonInput && ghostLesson.active())) {
            beginGhost(freeExercise);
        }
    }
    if (introPage == IntroPage::Free && !ghostLesson.active() && !aligning && !homeInput)
        updateSongControls(controllers, playEdge && !ghostToggle);

    auto request = transfer::take();
    if (request && request->op == 8) {
        transfer::finish(request, std::string(history.saved() ? "HISTORY1" : "UNSAVED1") + "\n" + history.encode());
        request.reset();
    }
    if (request && (request->op <= 4 || request->op == startGhostCommand)) menu.home();
    if (request) {
        if (request->op >= 1 && request->op <= 4) {
            introPage = IntroPage::Free;
            wantLeap=false;
            endGhost();
        }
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
            case startGhostCommand:
                introPage = IntroPage::Free;
                helpOpen = false;
                beginGhost(freeExercise);
                break;
        }
    }

    auto& tracking=engine->hands;
    tracking.recital=false;
    const bool adjusting=((moonPractice.enabled && introPage==IntroPage::Leap) || basicGesture) &&
                         placed && focused && !aligning;
    if(tracking.blend.adjust(scene->leftStick.x,scene->leftStick.y,menuEdge,adjusting,dt)) {
        saveDisplaySettings();
        log("Practice layers keys="+std::to_string(tracking.blend.percent)+
            " guide="+std::to_string(tracking.blend.guide.percent)+" bones="+std::to_string(tracking.blend.skeleton.percent));
    }
    tracking.piece=captured()?recorded::asset(recording().source):liveMoon()?menu.piece():0;
    tracking.teacherMask=recall?0:captured()?recording().hands:duet<0 && (moonPractice.enabled || audition)?MoonParts::mask(part):3;
    tracking.lesson=ghostLesson.active() && (introPage==IntroPage::Lesson || introPage==IntroPage::Free);
    tracking.practiceBones=tracking.lesson || ((moonPractice.enabled || duetWatch) && introPage==IntroPage::Leap);
    tracking.eye=scene->headPosition;
    if (introPage==IntroPage::Leap) {
        if(moonPractice.enabled && (!focused || aligning || !recitalReady()))
            moonPractice.resetInput();
        if (recitalReady() && focused && !aligning && !palm.open && !tools.grid) {
            if(duetWatch && leap->gap() && !leap->paused) {
                dock={};
                duetWatch=false;
                const int rate=leap->rate;
                moonPractice.start(*leap,0,duet==2);
                leap->rate=rate;
                log("Duet follow groups="+std::to_string(moonPractice.count()));
            }
            const double before=leap->cursor;
            if(moonPractice.enabled) {
                size_t prior=moonPractice.completed();
                if(dock.path.empty() && !moonPath.empty() && !recall) {
                    auto key=duet>=0?"/lesson-"+std::to_string(duet):repertoire::suffix(menu.piece(),part);
                    dock.bind(moonPath+key+".errors-v1",dockCount());
                }
                int stride=duet==2?2:1;
                if(dock.flow) {
                    moonPractice.playThrough(*leap,dt,online,frame.reset,frame.changes,
                        [&](int g){dock.record(g/stride);},
                        dock.looping()?(dock.b+1)*stride-1:int(moonPractice.count())-1);
                } else {
                    int clean=moonPractice.review.clean;
                    moonPractice.update(*leap,dt,online,frame.reset,frame.changes);
                    if(moonPractice.review.missed || (prior<moonPractice.completed() &&
                        moonPractice.review.clean==clean)) dock.record(int(prior)/stride);
                }
                if(dock.looping() && dockIndex()>dock.b) {
                    ++dock.rounds;
                    seekDock(dock.a);
                }
                if(!dock.segment && !dock.freestyle && prior!=moonPractice.completed()) {
                    if(duet<0) saveMoonProgress();
                    else if(moonPractice.done()) saveDuet();
                }
                if(prior!=moonPractice.completed() || !frame.changes.empty())
                    log(std::string(duet>=0?"Duet completed=":"Moon practice completed=")+std::to_string(moonPractice.completed())+
                        " remainingKeys="+std::to_string(moonPractice.missing().count())+
                        " wrong="+std::to_string(moonPractice.wrong));
            } else {
                if(dock.held!=practice::Dock::Track) leap->advance(dt);
                if(audition && leap->gap()) {
                    leap->cursor=leap->frames.size()-1;
                    audition->ended=leap->paused=true;
                }
                if(dock.looping() && !leap->paused && leap->cursor>=dock.b+1.) {
                    ++dock.rounds;
                    seekDock(dock.a);
                    engine->sound.mute();
                }
            }
            // Scan every source frame crossed, including brief high-speed strikes.
            if (!moonPractice.enabled && !leap->paused && !leap->gap() && dock.held!=practice::Dock::Track) {
                const int first=leap->cursor<before ? (dock.looping()?dock.a:0) : int(before);
                for(int i=first;i<=leap->index();++i) engine->sound.chord(leap->frames[i].keys);
            }
            if (leap->cursor<before) log(leap==&studyClip?"Study105 replay":liveMoon()?"Live performance replay":moonActive?"Moonlight replay":"Chopin wrist study replay");
            tracking.recital=true;
            tracking.trailLength=0;
            if (!leap->gap()) {
                const auto model=translate(pianoScene.pos)*rotate(pianoScene.rot)*scale(pianoScene.scl);
                const auto origin=pianoKeys[middleC-offset].pos.x;
                const auto toWorld=[&](vec3 v) {
                    v.x+=origin;
                    return model.Transform(v);
                };
                tracking.eye=scene->headPosition;
                tracking.simulated=moonActive || (liveMoon() && repertoire::simulated(menu.piece())) || (duet>=0 && !captured());
                tracking.study105=captured()?recording().source==recorded::Study105:leap==&studyClip;
                tracking.liveMoon=captured()?recording().source==recorded::Moon81:liveMoon();
                tracking.skinTime=captured()?session.sourceTime(leap->cursor):leap->cursor+(tracking.study105?PianoLeap::cuts[menu.studyRow]:0);
                const bool waitForKeys=moonPractice.enabled && moonPractice.waiting(leap->cursor);
                const auto& sample=leap->frames[leap->index()];
                for(int h=0;h<2;++h) {
                    tracking.fingerLight[h]=leap->fingerLight(h,waitForKeys);
                    tracking.pressedDigits[h]=waitForKeys?0:sample.mask[h];
                }
                if(waitForKeys) {
                    // Held notes from earlier groups are not new fingering targets.
                    const auto target=moonPractice.target();
                    for(int k=28;k<=100;++k) if(target[k] && sample.finger[k]) {
                        const int f=sample.finger[k]-1;
                        tracking.pressedDigits[f/5]|=1u<<(f%5);
                    }
                }
                tracking.skinModel=model*translate({origin,0,0});
                const int sinceCut=leap->index()-(captured()?session.frames[session.phrase(leap->index(),true)]:0);
                tracking.trailLength=std::min(10,1+sinceCut/2);
                for(int h=0;h<2;++h) {
                    for(int j=0;j<26;++j) tracking.performance[h][j]=toWorld(leap->joint(h,j));
                    for(int i=0;i<tracking.trailLength;++i)
                        tracking.trail[h][i]=toWorld(leap->joint(h,1,i*2)+vec3{0,.020f,0});
                }
            }
        }
    } else if (ghostLesson.active()) {
        const bool ready = keyboardAligned && scene->headValid && scene->practiceVisible && !aligning && !palm.open && !tools.grid;
        const double speed=(audition || !ghostLesson.pulse()) && (ghostLesson.phase()==ghost::Phase::Watch || ghostLesson.approaching() || dock.flow) ? lessonSpeed() : 1.;
        if(lessonPaused) feedback=0;
        const bool timed=ghostLesson.timed();
        if(audition && ready && !lessonPaused && dock.held!=practice::Dock::Track &&
           ghostLesson.advanceDemo(dt*speed)) audition->ended=lessonPaused=true;
        updateGhost(nowSeconds,audition?0.:timed?frameSeconds:dt*speed,ready && !lessonPaused,
                    frame.reset || placementChanged || lessonPaused || (timed && frameSeconds>.2),frame.changes);
    } else {
        auto& hands = engine->hands;
        auto& demo = hands.demo;
        const int previousSide = demo.side, previousFinger = demo.finger;
        const bool previousBones = demo.skeleton;
        demo.update(scene->demoInputActive && !aligning && placed, y, dt, !isPaused || aligning);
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

    auto& sound=engine->sound;
    if (!focused || aligning || palm.open || tools.grid || (audition && dock.held==practice::Dock::Track)) sound.mute();
    else if (introPage==IntroPage::Leap) {
        if (moonPractice.enabled || !recitalReady() || aligning || leap->paused || leap->gap()) sound.mute();
    } else if (ghostLesson.active()) {
        const auto* target=ghostLesson.target();
        if (!lessonPaused && keyboardAligned && target && ghostLesson.phase()==ghost::Phase::Watch)
            sound.finger(target->midi,ghostLesson.press());
        else sound.mute();
    } else if (introPage==IntroPage::Free && demoKey>=0)
        sound.finger(demoKey,tracking.demo.press);
    else sound.mute();

    const double limit = imported ? importEnd : midi.getFileDurationInSeconds() + waitTimeBegin;
    const bool playing = !isPaused && !aligning && !tools.grid;
    const double advance = playing ? dt * playbackSpeed.get() : 0.0;
    currentTime = std::min(limit, gate.step(currentTime, advance,
        playing && waitEnabled, frame.changes));
    if (currentTime >= limit && playing) {
        isPaused = true;
        currentTime = 0;
        if(imported && waitEnabled) lastMidiReview=gate.review;
        gate.seek(0);
    }

    if (wifi && !frame.changes.empty()) {
        static unsigned hits=0, releases=0;
        for (const auto& e : frame.changes) { if (e.down) ++hits; else ++releases; }
        if (hits <= 10 || hits % 50 == 0)
            log("WiFi input processed down " + std::to_string(hits) + " up " + std::to_string(releases));
    }
    if (introPage==IntroPage::Leap || (ghostLesson.active() && keyboardAligned && !aligning))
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
                << " hand=" << (ghostLesson.leftHand() ? "L" : "R")
                << " step=" << ghostLesson.step() << " scoreOffset=" << ghostLesson.scoreElapsed() << " online=" << online
                << " calibrating=" << static_cast<int>(calibration)
                << " pitchMm=" << widthWhite * pianoScene.scl.x * 1000.f
                << " depthMm=" << heightWhite * pianoScene.scl.z * 1000.f
                << " visibility=" << keyVisibility << " help=" << helpOpen;
            if (const auto* target = ghostLesson.target())
                out << " note=" << target->midi << " finger=" << target->finger;
            if (ghostLesson.result().verdict != ghost::Verdict::None)
                out << " verdict=" << ghost::name(ghostLesson.result().verdict);
            static constexpr const char* introPages[] = {"HOME", "ALIGN", "LESSON", "FREE", "LEAP"};
            out << " intro=" << introPages[static_cast<size_t>(introPage)];
        }
        transfer::finish(request, out.str());
    }
}

void Piarno::updateSongControls(const std::vector<Rigid>& controllers, bool playEdge) {
    waitButton.update(controllers);
    if (waitButton.isPressed()) {
        waitEnabled = !waitEnabled;
        if (waitEnabled) gate.seek(currentTime);
    }
    waitButton.label = waitEnabled ? "等弹对" : "自由弹";
    waitButton.col = waitEnabled ? color{0,165,125,255} : color{110,110,110,255};
    pauseButton.update(controllers);
    timeline.update(controllers);
    scrollSpeed.update(controllers);
    playbackSpeed.update(controllers);
    toggleOutline.update(controllers);
    songListScroll.update(controllers);

    if (pauseButton.isPressed() || playEdge)
        isPaused = !isPaused;

    // make the pauseButton either red or green displaying the current `isPaused` state
    if (isPaused) {
        pauseButton.col = color{255, 0, 0, pauseButton.col.a()};
        pauseButton.label = "播放";
    } else {
        pauseButton.col = color{0, 255, 0, pauseButton.col.a()};
        pauseButton.label = "暂停";
    }

    if (timeline.isBeingPressed() && !playEdge) {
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
    s << std::fixed << std::setprecision(2) << playbackSpeed.get() << " 倍";
    playbackSpeed.label = s.str();

    if(toggleOutline.isPressed())
        startCalibration();

    if(songListScroll.isReleased()) {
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

void Piarno::showIntroHome() {
    if(audition) finishAudition();
    pendingReview=false;
    pendingSpot=-1;
    palm.hide(false);
    dock={};
    endGhost();
    introPage = IntroPage::Home;
    calibration = Calibration::Off;
    calibrationCursor.reset();
    helpOpen = false;
    isPaused = true;
    menu.home();
    duet=-1; duetWatch=recall=false;
    refit=wantLeap=alignOnly=moonPractice.enabled=false;
    log("Beginner home opened");
}

void Piarno::beginIntroLesson() {
    dock={};
    if (wantLeap && !leap->frames.empty()) {
        // A keyboard placed relative to the headset is only a preview.
        // Keep the selected recording and mode pending until calibration confirms.
        if (!recitalReady()) {
            alignOnly=false;
            introPage=IntroPage::Align;
            log("Recital pending alignment piece="+std::to_string(liveMoon()?currentWork().id:0));
            startCalibration();
            return;
        }
        log("Recital aligned piece="+std::to_string(captured()?recorded::recordingId(recording().source):liveMoon()?currentWork().id:0)
            +" pitchMm="+std::to_string(pianoScene.scl.x*widthWhite*1000.f));
        introPage=IntroPage::Leap;
        isPaused=true;
        demoKey=-1;
        engine->hands.demo.update(false,false,0,true);
        leap->restart();
        leap->fineSpeed=0;
        recitalScore.capture(*leap);
        recitalScore.meter(leap->sixteenths);
        recitalScore.twoFlats=liveMoon() && menu.piece()==repertoire::weddingIndex;
        if(duet>=0) {
            recall=false; duetWatch=true;
            moonPractice.enabled=false;
            leap->rate=captured()?recorded::rate(recordedRow()):2;
            log("Duet demo "+std::to_string(duet));
            return;
        }
        if(leap==&studyClip) {
            leap->rate=0;
            log("Study105 section="+std::to_string(menu.studyRow));
            return;
        }
        if(moonPractice.enabled) {
            moonPractice.start(*leap,resumeMoon?progressForWork().saved[part]:0);
            if(resumeMoon) moonPractice.review=progressForWork().reviews[part];
            if(pendingReview){
                pendingReview=false;
                dock=workErrors[part];
                int start=dock.drill(int(moonPractice.count()));
                if(start>=0){
                    seekDock(start);
                    leap->paused=true;
                    log("Work review A="+std::to_string(start+1)+" B="+std::to_string(dock.b+1));
                }
            }
            log("Moon practice part="+std::to_string(part)+" resumed="+std::to_string(moonPractice.completed()));
            log("Moon practice groups="+std::to_string(moonPractice.count()));
        } else if(moonActive || liveMoon()) leap->rate=2;
        log(moonPractice.enabled?"Moon practice started":liveMoon()?"Live performance started":moonActive?"Moonlight started":"Chopin wrist study started");
        return;
    }
    introPage = IntroPage::Lesson;
    beginGhost(introExercise);
    const int restore=pendingSpot;
    pendingSpot=-1;
    if(ghostLesson.restorePhrase(restore)) {
        dock.segment=true;
        log("Notebook review "+std::to_string(restore+1));
    } else if (refit || (!ghostLesson.fitted() && !ghostLesson.pulse())) {
        ghostLesson.beginFit();
        log("Hand fit started");
    }
    refit=false;
    log(std::string("Beginner lesson started ") + lessonName(introExercise));
}

void Piarno::beginGhost(ghost::Exercise exercise) {
    dock={};
    wantLeap=false;
    isPaused = true;
    demoKey = -1;
    engine->hands.demo.update(false, false, 0, true);
    justFitted=false;
    ghostLesson.practiceMode(strictPractice,introPage==IntroPage::Lesson);
    lessonPaused=false;
    lessonReview={};
    ghostLesson.start(exercise);
    log("Ghost lesson started, aligned=" + std::to_string(keyboardAligned)
        + " notes=" + std::to_string(ghostLesson.noteCount()));
}

void Piarno::endGhost() {
    lessonPaused=false;
    if (!ghostLesson.active()) return;
    ghostLesson.stop();
    calibration = Calibration::Off;
    calibrationCursor.reset();
    engine->hands.demo.update(false, false, 0, true);
    log("Ghost lesson exited");
}

void Piarno::startCalibration(CalibrationMethod method) {
    helpOpen = false;
    calibrationMethod = method;
    cornerFilter.clear();
    fingerAnchor=dwellMode=handGuide=false;
    tap={};
    cornerStable=false;
    cornerTrim={};
    trimWindow={};trimTouch={};trimExpanded=trimReady=false;
    checkedZones=0;
    calibration = method == CalibrationMethod::MeasureSize ? Calibration::Left : Calibration::FirstFront;
    calibrationCursor.reset();
    calibrationTriggerArmed = false;
    calibrationError.clear();
    if (method == CalibrationMethod::Corners)
        log("P121 corner alignment started");
    else if (method == CalibrationMethod::MeasureSize)
        log("Keyboard measurement started");
    else
        log(method == CalibrationMethod::BlackKeys ? "Keyboard black-key alignment started"
            : "Keyboard two-point alignment started");
}

alignkeys::Anchor Piarno::anchorFor(CalibrationMethod method) const {
    if (method == CalibrationMethod::Corners) return alignkeys::frontMidpoint;
    if (method != CalibrationMethod::BlackKeys) return alignkeys::middleCFront;
    const auto& key = pianoKeys[middleC + 1 - offset];
    return {key.pos.x / widthWhite, blackHover, (key.pos.z + key.scl.y / 2.f) / heightWhite};
}

std::optional<alignkeys::Keyboard> Piarno::previewAtFront(const vec3& edge) const {
    if(calibrationMethod==CalibrationMethod::Corners)
        return alignkeys::placeCorners(frontAnchor,edge,scene->headPosition);
    return alignkeys::placeFromFront(frontAnchor, edge, scene->headPosition,
        widthWhite * pianoScene.scl.x, heightWhite * pianoScene.scl.z, anchorFor(calibrationMethod));
}

void Piarno::checkCornerKey(int midi) {
    if(midi<offset || midi>=offset+numKeys || isBlack(midi-offset)) return;
    float x=pianoKeys[midi-offset].pos.x;
    unsigned zone=x<-.17f?1u:x>.17f?4u:2u;
    checkedZones|=zone;
    const auto local=(translate(preview.center)*rotate({0,preview.yaw,0})).InvertedHomogeneousTransform();
    const auto& hands=engine->hands;
    const auto delta=alignkeys::indexDelta(hands.lessonFingertips(true,local)[1],
                                            hands.lessonFingertips(false,local)[1],x);
    log("Corner probe midi="+std::to_string(midi)+" zones="+std::to_string(checkedZones)+
        " indexDeltaMm="+(delta?std::to_string(*delta*1000.f):"untracked"));
}

void Piarno::updateHandAlignment(double dt,bool reset,const std::vector<practice::Change>& changes) {
    const bool first=calibration==Calibration::FirstFront;
    if(!scene->practiceVisible || !scene->headValid || reset) {
        tap.interrupt();
        calibrationCursor.reset();
        return;
    }
    auto& hands=engine->hands;
    const auto point=hands.indexTip(first,dwellMode);
    handGuide=fingerAnchor || dwellMode || hands.visible(true) || hands.visible(false) || !calibrationCursor;
    if(!handGuide) {tap.interrupt();return;}
    calibrationCursor=point;
    // A lifted menu gesture is not a piano contact.
    auto tip=point;
    if(tip && (tip->y>scene->headPosition.y-.18f || tip->y<scene->headPosition.y-.98f)) tip.reset();
    if(!online && !dwellMode) { tap.interrupt();return; }
    auto hit=tap.tick(tip,first?offset:offset+numKeys-1,dwellMode,dt,changes);
    if(!hit) return;
    calibrationError.clear();
    if(first) {
        frontAnchor=*hit;
        fingerAnchor=true;
        calibration=Calibration::AlongFront;
        calibrationCursor.reset();
        tap={};
        log(dwellMode?"Hand alignment left dwell":"Hand alignment left MIDI 28");
        return;
    }
    auto keyboard=handinput::keyboard(frontAnchor,*hit,scene->headPosition,dwellMode);
    const auto delta=*hit-frontAnchor;
    log("Hand alignment spanMm="+std::to_string(std::hypot(delta.x,delta.z)*1000.f)+
        " heightDeltaMm="+std::to_string(delta.y*1000.f));
    if(!keyboard) {
        calibrationError=std::abs(delta.y)>alignkeys::maxHeightDifference?
            "高低不齐，重试右边":"请看最右白键再试一次";
        return;
    }
    preview=*keyboard;
    log("Hand alignment height leftMm="+std::to_string(frontAnchor.y*1000)+
        " rightMm="+std::to_string(hit->y*1000)+" planeMm="+std::to_string(preview.center.y*1000));
    calibration=Calibration::Preview;
    feedback=0;
    calibrationCursor.reset();
    log(dwellMode?"Hand alignment preview dwell":"Hand alignment preview MIDI 100");
}

void Piarno::updateCalibration(const Rigid& right, bool triggerEdge,bool mark) {
    calibrationCursor.reset();
    if(!scene->practiceVisible || !scene->headValid)return;
    const bool manual=calibrationMethod!=CalibrationMethod::Corners;
    auto tip=engine->hands.indexTip(false,false);
    if(manual && (mark || (!right.show && tip))) {
        if(!tip || (mark && tools.owner!=0) || tip->y>scene->headPosition.y-.18f) {
            if(mark)calibrationError="右食指贴琴键，左食指点取点";
            return;
        }
        calibrationCursor=*tip-vec3{0,.008f,0};
        triggerEdge=mark;
    } else if (!right.show || !scene->trackedController[2].positionTracked) {
        cornerFilter.clear();
        cornerStable=false;
        return;
    }
    if(!calibrationCursor)calibrationCursor = right.pos - vec3{0, alignkeys::cursorDrop, 0};
    if(calibrationMethod==CalibrationMethod::Corners) {
        auto stable=cornerFilter.sample(*calibrationCursor);
        cornerStable=stable.has_value();
        if(!stable) return;
        calibrationCursor=*stable;
    }
    if (!triggerEdge) return;
    const auto point = *calibrationCursor;
    calibrationError.clear();
    const bool blackKeys = calibrationMethod == CalibrationMethod::BlackKeys;
    if (calibration == Calibration::FirstFront) {
        frontAnchor = point;
        cornerFilter.clear();
        cornerStable=false;
        calibration = Calibration::AlongFront;
        log(calibrationMethod==CalibrationMethod::Corners ? "P121 first corner marked" :
            blackKeys ? "Keyboard black-key alignment marked C#4 front" : "Keyboard two-point alignment marked C4 front");
    } else if (calibration == Calibration::AlongFront) {
        const auto delta = point - frontAnchor;
        const auto span = std::hypot(delta.x, delta.z);
        if (const auto keyboard = previewAtFront(point)) {
            preview = *keyboard;
            feedback=0;
            if(calibrationMethod==CalibrationMethod::Corners)
                log("Corner fit spanDeltaMm="+std::to_string((span-widthWhite*alignkeys::whiteCount)*1000.f)
                    +" heightDeltaMm="+std::to_string(delta.y*1000.f)+" yawRad="+std::to_string(preview.yaw));
            calibration = Calibration::Preview;
            calibrationCursor.reset();
            log("Keyboard two-point alignment preview spanMm=" + std::to_string(span * 1000.f)
                + " pitchMm=" + std::to_string(preview.pitch * 1000.f)
                + " depthMm=" + std::to_string(preview.depth * 1000.f)
                + " anchor=" + (calibrationMethod==CalibrationMethod::Corners?"corners":blackKeys ? "C#4" : "C4"));
        } else {
            if(calibrationMethod==CalibrationMethod::Corners) {
                using Issue=alignkeys::CornerIssue;
                float yaw;
                switch(alignkeys::checkCorners(frontAnchor,point,scene->headPosition,yaw)) {
                    case Issue::Short: calibrationError="距离太短，再往右移"; break;
                    case Issue::Long: calibrationError="距离太远，请避开琴壳"; break;
                    case Issue::Height: calibrationError="高低不齐，请贴住白键表面"; break;
                    default: calibrationError="坐回琴前再试一次"; break;
                }
            } else calibrationError = blackKeys ? "找相隔约 25 厘米的黑键前端" : "沿白键前沿移开约 20 至 35 厘米";
            log("Keyboard two-point alignment rejected front spanMm=" + std::to_string(span * 1000.f));
        }
    } else if (calibration == Calibration::Left) {
        frontAnchor = point;
        calibration = Calibration::Right;
        log("Keyboard measurement marked left");
    } else if (calibration == Calibration::Right) {
        if (alignkeys::validFront(frontAnchor, point)) {
            frontRight = point;
            calibration = Calibration::Back;
            log("Keyboard measurement marked right");
        } else {
            const auto delta = point - frontAnchor;
            calibrationError = std::abs(delta.y) > alignkeys::maxHeightDifference
                ? "让两次的黄十字都贴在键面上" : "右边的 C 离中央 C 约 16 厘米";
            log("Keyboard measurement rejected front pair spanMm=" + std::to_string(std::hypot(delta.x, delta.z) * 1000.f)
                + " heightDifferenceMm=" + std::to_string(std::abs(delta.y) * 1000.f));
        }
    } else if (const auto keyboard = alignkeys::measure(frontAnchor, frontRight, point)) {
        preview = *keyboard;
        calibration = Calibration::Preview;
        calibrationCursor.reset();
        log("Keyboard measurement preview pitchMm=" + std::to_string(keyboard->pitch * 1000.f)
            + " depthMm=" + std::to_string(keyboard->depth * 1000.f));
    } else {
        calibrationError = "请把黄十字放在中央白键靠琴身的后沿";
        log("Keyboard measurement rejected rear point");
    }
}

void Piarno::openMoonProgress(const char* folder) {
    moonPath=folder?folder:"";
    menu.home();
    menu.works.clear();
    silence::build(works[repertoire::silenceIndex]);
    log("Call of Silence simulated frames="+std::to_string(silence::frames));
    for(int i:repertoire::shelf) {
        auto& source=i?works[i]:liveClip;
        if(source.frames.empty()) continue;
        menu.works.push_back(i);
        auto& state=checkpoints[i];
        state={};
        for(auto mode:{MoonParts::Both,MoonParts::Left,MoonParts::Right}) {
            MoonPractice check;
            if(mode!=MoonParts::Both) MoonParts::select(soloClip,source,mode);
            check.start(mode==MoonParts::Both?source:soloClip);
            totals[i][mode]=int(check.count());
            if(moonPath.empty()) continue;
            auto path=moonPath+repertoire::suffix(i,mode);
            std::ifstream file(path);
            size_t groups=0,completed=0;
            if(!(file>>groups>>completed) || !completed || completed>=groups || groups!=check.count()) continue;
            state.saved[mode]=completed;
            state.reviews[mode].load(file,int(completed));
            struct stat info{};
            if(stat(path.c_str(),&info)==0)
                state.stamp[mode]=info.st_mtim.tv_sec*1000000000LL+info.st_mtim.tv_nsec;
            log("Checkpoint piece="+std::to_string(repertoire::list[i].id)+" part="+std::to_string(mode)+" loaded="+std::to_string(completed));
        }
    }
}

void Piarno::saveMoonProgress() {
    if(duet>=0 || dock.segment || dock.freestyle) return;
    progressForWork().reviews[part]=moonPractice.review;
    progressForWork().saved[part]=moonPractice.done()?0:moonPractice.completed();
    progressForWork().stamp[part]=*std::max_element(progressForWork().stamp.begin(),progressForWork().stamp.end())+1;
    menu.moonRow=int(part);
    if(moonPath.empty()) return;
    const auto path=moonPath+repertoire::suffix(menu.piece(),part);
    const auto temp=path+".tmp";
    std::ofstream file(temp);
    file<<moonPractice.count()<<" "<<progressForWork().saved[part]<<"\n";
    moonPractice.review.write(file);
    file.close();
    if(!file || std::rename(temp.c_str(),path.c_str())!=0)
        log("Moon checkpoint write failed");
}

void Piarno::saveDisplaySettings() const {
    if (settingsPath.empty()) return;
    const std::string temporary = settingsPath + ".tmp";
    std::ofstream file(temporary);
    file << keyVisibility << ' ' << (savedSize ? widthWhite * pianoScene.scl.x : 0.f)
         << ' ' << (savedSize ? heightWhite * pianoScene.scl.z : 0.f) << ' ' << engine->hands.blend.percent << ' ' << int(showStaff)
         << ' ' << engine->hands.blend.guide.percent << ' ' << engine->hands.blend.skeleton.percent << ' ' << engine->hands.blend.notes.percent << '\n';
    file.close();
    if (!file || std::rename(temporary.c_str(), settingsPath.c_str()) != 0)
        log("Failed to save keyboard display settings");
}

void Piarno::placeDemoHand(const mat4& worldFromPiano) {
    auto& hands = engine->hands;
    const int thumbMidi = ghostLesson.active() ? ghostLesson.thumbMidi() : middleC;
    const float thumb = pianoKeys[thumbMidi - offset].pos.x * pianoScene.scl.x;
    hands.spacing = widthWhite * pianoScene.scl.x;
    const auto pose=ghostLesson.placement();
    hands.demo.thumbReach=pose.reach;
    hands.demoTransform = worldFromPiano * translate({thumb+pose.shift*hands.spacing, pose.lift, 0}) * scale({1, 1, pianoScene.scl.z});
}

void Piarno::updateGhost(double now, double dt, bool ready, bool reset,
                         const std::vector<practice::Change>& changes) {
    auto& hands = engine->hands;
    auto& demo = hands.demo;
    const auto& thumbKey = pianoKeys[ghostLesson.thumbMidi() - offset];
    const auto phase = ghostLesson.phase();
    const auto* target = ghostLesson.target();
    const auto& key = target ? pianoKeys[target->midi - offset] : thumbKey;
    const mat4 worldFromPiano = translate(pianoScene.pos) * rotate(pianoScene.rot);
    const ghost::Key footprint{key.pos.x * pianoScene.scl.x, key.pos.z * pianoScene.scl.z,
        key.scl.x * pianoScene.scl.x / 2, key.scl.y * pianoScene.scl.z / 2};
    const auto tips = ready && phase == ghost::Phase::Follow
        ? hands.lessonFingertips(ghostLesson.leftHand(), worldFromPiano.InvertedHomogeneousTransform()) : ghost::Tips{};
    const bool wasFit=ghostLesson.fitting();
    const auto fitStep=ghostLesson.step();
    const auto pose=ready && phase==ghost::Phase::Follow && (wasFit || ghostLesson.fitted())
        ? hands.lessonPose(ghostLesson.leftHand(),worldFromPiano.InvertedHomogeneousTransform())
        : handfit::Pose{};
    if(introPage==IntroPage::Lesson && phase==ghost::Phase::Follow && !wasFit && !ghostLesson.pulse() &&
       !moonPath.empty() && dock.path.empty())
        dock.bind(moonPath+"/exercise-"+std::to_string(int(ghostLesson.exercise()))+".errors-v1",dockCount());
    const ghost::Lesson::Input input{now, dt, ready, online, reset, footprint, tips, changes, pose};
    if(dock.flow && !wasFit && phase==ghost::Phase::Follow) {
        int before=ghostLesson.summary().wrongKeys;
        ghostLesson.playThrough(input,[&](int g){dock.record(g);});
        if(ghostLesson.summary().wrongKeys!=before){
            lastKey=ghostLesson.result().played;
            feedback=.32;
            lessonReview.mistake(lastKey);
        }
    } else if (const auto result = ghostLesson.update(input)) {
        if(!wasFit && phase==ghost::Phase::Follow &&
           (result->verdict==ghost::Verdict::WrongKey || result->verdict==ghost::Verdict::WrongFinger))
            dock.record(int(fitStep));
        if(!wasFit && result->verdict==ghost::Verdict::WrongKey) lessonReview.mistake(result->played);
        const auto trackedTips = std::count_if(tips.begin(), tips.end(),
            [](const auto& tip) { return tip.has_value(); });
        std::ostringstream detail;
        detail << "Ghost verdict=" << ghost::name(result->verdict)
            << " played=" << result->played << " expected=" << result->expected.midi
            << " expectedFinger=" << result->expected.finger << " finger=" << result->finger
            << (ghostLesson.leftHand() ? " leftTips=" : " rightTips=") << trackedTips << " evidence=" << ghost::name(result->evidence);
        if (const auto& nearest = result->nearest) {
            detail << " nearestFinger=" << nearest->finger << " offsetMm="
                << std::lround(nearest->offset.x * 1000) << ","
                << std::lround(nearest->offset.y * 1000) << ","
                << std::lround(nearest->offset.z * 1000)
                << " descentMm=" << std::fixed << std::setprecision(1) << nearest->descent * 1000;
        }
        const auto& score = ghostLesson.summary();
        detail << " done=" << ghostLesson.step() << " first=" << score.firstCorrect
               << " wrongKeys=" << score.wrongKeys << " wrongFingers=" << score.wrongFingers
               << " unclear=" << score.unclear << " reviewFinger=" << score.reviewFinger();
        detail << " direct=" << score.direct << " adapted=" << score.adapted
               << " extended=" << (result->verdict!=ghost::Verdict::WrongKey && ghostLesson.observedLonger());
        log(detail.str());
        // Emit only per-strike, keyboard-relative data. Split at eight frames
        // so even dense 120 Hz samples fit in Android log entries.
        const auto& trace = ghostLesson.trace();
        for (size_t i = 0; i < trace.size(); i += 8) {
            std::ostringstream line;
            line << "GhostTrace midi=" << result->expected.midi << " start=" << i
                 << " total=" << trace.size() << " tMs:xyzTenthMm";
            for (size_t j = i; j < std::min(trace.size(), i + 8); ++j) {
                line << " " << std::lround(trace[j].time * 1000);
                for (const auto& tip : trace[j].tips) {
                    if (!tip) line << ":-";
                    else line << ":" << std::lround(tip->x * 10000) << ","
                              << std::lround(tip->y * 10000) << "," << std::lround(tip->z * 10000);
                }
            }
            log(line.str());
        }
    }
    if (wasFit && !ghostLesson.fitting()) {
        justFitted=true;
        log(ghostLesson.fitSaved() ? "Hand fit saved" : "Hand fit memory only");
    } else if (wasFit && fitStep!=ghostLesson.step()) {
        log("Hand fit accepted "+std::to_string(ghostLesson.step()));
    }
    if(!wasFit && dock.looping() && (phase!=ghostLesson.phase() || dockIndex()>dock.b)) {
        ++dock.rounds;
        ghostLesson.seekPractice(dock.a,phase,true);
        lessonReview={};
        feedback=0;
    } else if(phase==ghost::Phase::Watch && ghostLesson.phase()==ghost::Phase::Follow) {
        dock={};
    }
    if (!dock.segment && !dock.freestyle && phase == ghost::Phase::Follow && ghostLesson.phase() == ghost::Phase::Complete) {
        log(std::string("Practice end mode=")+(ghostLesson.strict()?"strict":"normal")+
            " adapted="+std::to_string(ghostLesson.summary().adapted)+
            " profileSaved="+std::to_string(ghostLesson.fitSaved()));
        if(introPage==IntroPage::Lesson) {
            const auto spot=ghostLesson.troubleSpot();
            if(spot || !ghostLesson.summary().unclear)
                notebook.record(ghostLesson.exercise(),spot?int(*spot):-1);
        }
        history.finish(ghostLesson, std::time(nullptr));
        log(std::string(history.saved() ? "History saved rows=" : "History write failed rows=")
            + std::to_string(history.rows().size()));
    }
    if(phase==ghost::Phase::Follow && ghostLesson.phase()==ghost::Phase::Complete &&
       ghostLesson.drilling() && !ghostLesson.troubleSpot() && !ghostLesson.summary().unclear) {
        int spot=notebook.get(ghostLesson.exercise());
        if(spot>=int(ghostLesson.firstShown()) && spot<int(ghostLesson.endShown()))
            notebook.record(ghostLesson.exercise(),-1);
    }
    if (ghostLesson.phase() != phase)
        log(std::string("Ghost phase=") + ghost::name(ghostLesson.phase()));
    target = ghostLesson.target();
    if(ghostLesson.rhythm.click) engine->sound.click();
    if(auto frame=ghostLesson.thumbCapture(); frame && !studySource.frames.empty() && (ready || lessonPaused)) {
        studySource.cursor=*frame;
        const bool following=ghostLesson.phase()==ghost::Phase::Follow;
        if(phase!=ghostLesson.phase() && following) log("S105 thumb follow start");
        hands.recital=hands.study105=true;
        hands.simulated=hands.liveMoon=false;
        hands.teacherMask=2;
        hands.skinTime=studySource.cursor;
        hands.skinModel=worldFromPiano*scale(pianoScene.scl)*translate({pianoKeys[middleC-offset].pos.x,0,0});
        hands.trailLength=1;
        for(int j=0;j<26;++j) hands.performance[1][j]=hands.skinModel.Transform(studySource.joint(1,j));
        hands.trail[1][0]=hands.performance[1][1];
        hands.pressedDigits[1]=following && ghostLesson.approaching()?0u:1u<<(target->finger-1);
        // Suppress neighbouring recorded notes while waiting for a single key.
        hands.fingerLight[1]=studySource.fingerLight(1,following);
    }
    demo.side = (ready || lessonPaused) && target && !ghostLesson.reading() && !ghostLesson.timed() ? ghostLesson.demoSide() : 0;
    demo.finger = demo.side ? target->finger : 0;
    demo.press = demo.side ? ghostLesson.press() : 0.f;
    placeDemoHand(worldFromPiano);
}

void Piarno::renderIntroHome() {
    if (menu.page==PianoMenu::Page::History) {
        const size_t historyIndex=size_t(menu.row);
        const auto& rows = history.rows();
        if (rows.empty()) {
            renderPanel("练习记录", {"完成一次跟练后，成绩会自动保存"}, "B 返回");
            return;
        }
        const auto& r = rows[historyIndex];
        const std::time_t when = static_cast<std::time_t>(r.timestamp);
        char date[32] = {};
        if (const auto* local = std::localtime(&when))
            std::strftime(date, sizeof(date), "%Y-%m-%d %H:%M", local);
        const auto total = "/" + std::to_string(r.count);
        const std::string title = std::string(lessonName(r.exercise)) + "    "
            + std::to_string(historyIndex + 1) + "/" + std::to_string(rows.size());
        renderPanel(title, {
            std::string(date) + (history.saved() ? "" : "   保存失败"),
            practice::Review::grade(r.first,r.count)+(r.exercise==ghost::Exercise::Pulse?"    节奏分 ":"    首次正确 ") + std::to_string(r.first) + total + "    一次通过 " + std::to_string(r.direct) + total,
            "错键 " + std::to_string(r.keys) + "    错指 " + std::to_string(r.fingers)
                + "    未看清 " + std::to_string(r.unclear),
            r.exercise==ghost::Exercise::Pulse?"节奏分已扣除多弹与短按":r.normal ? "普通跟练   未看清不算指法正确" : "严格跟练   指法正确才继续"},
            study::rowOf(lessons,r.exercise)>=0
                ?"右摇杆上下翻页    A 再练一次    B 返回":"右摇杆上下翻页    B 返回");
        return;
    }
    if (!scene->headValid) return;
    const bool home=menu.page==PianoMenu::Page::Home;
    const bool songsPage=menu.page==PianoMenu::Page::Songs;
    const bool shows=menu.page==PianoMenu::Page::Shows;
    const int suggested=shelfSuggestion();
    const int count=menu.size(librarySize(),0,extraSongs(),studies());
    const int visible=std::min(count,5);
    const int first=scroll.first(menu.row,count-visible);
    const auto rot=window.rotation;
    const auto center=window.center;
    scoreview::MenuView view;
    view.title=home?"钢琴教室":songsPage?(realMenu()?"真人课程":"分级课程"):shows?(menu.work<0?"名曲研习":currentWork().title):"设置与记录";
    view.home=home;
    view.library=songsPage || shows;
    if(shows && menu.work>=0 && menu.row>0)
        view.errorCount=int(workErrors[progressForWork().partAt(menu.row-1)].marks().size());
    if(songsPage) {
        view.tier=realMenu()?recorded::tier(menu.row):coordination::level(int(lessons.size()),menu.row);
        if(catalogReady()) view.switchTo=realMenu()?"切换到适配课":"切换到真人课";
    }
    if(songsPage && realMenu() && menu.row>=20) view.title=recorded::unit(menu.row);
    view.shift=scroll.shift();
    view.scrolling=view.library && scroll.moving;
    view.connected=online;
    view.status=online?"钢琴已连接":"钢琴未连接";
    view.first=first;view.selected=menu.row;view.count=count;
    for(int i=first;i<first+visible;++i) {
        float progress=-1;
        bool record=false;
        const int showIndex=shows?i-studies():i;
        int cover=shows && showIndex==1?1:0;
        int icon=home || shows?i:songsPage?1:4;
        std::string name, detail, verb="进入";
        const int n=home?suggested:i;
        const int pairIndex=coordination::duetAt(int(lessons.size()),n);
        if((songsPage || (home && i==0)) && realMenu()) {
            const auto& l=recorded::list[n];
            int best=duetBest[coordination::count+recorded::slot(n)];
            int solo=duetBest[coordination::count+recorded::slot(n,true)];
            cover=l.source==recorded::Study105?4:l.source==recorded::Moon81?0:1;
            if(l.source==recorded::Schumann)cover=2;
            if(l.source==recorded::Bach)cover=3;
            name=(home?std::string():study::number(n)+"  ")+l.title;
            detail=std::string(solo>=0?"独立 "+std::to_string(solo)+" 分":best>=0?"待独立弹":recorded::sourceName(l.source))+"   "+l.goal;
            if(home) {
                constexpr const char* tiers[]={"初级","中级","高级"};
                view.lessonTag=std::string("真人课    ")+tiers[recorded::tier(n)]+"    第 "+std::to_string(n+1)+" / "+std::to_string(recorded::count)+" 课";
            } else if(solo>=0) progress=solo/100.f;
            verb=keyboardAligned?(best>=0?"复习":"开始"):"对齐";
        } else if((songsPage || (home && i==0)) && n==courseCount()) {
            int review=notebook.pending(lessons,ghostLesson);
            if(review<0) continue;
            const auto ex=study::courseAt(lessons,review);
            if(home) view.lessonTag="错句本    先复习";
            name=std::string("复习    ")+lessonName(ex);
            detail="第 "+std::to_string(notebook.get(ex)+1)+" 音附近    练四音再回全课";
            verb=keyboardAligned?"复习":"对齐";
            cover=4;
        } else if((songsPage || (home && i==0)) && pairIndex>=0) {
            if(home) view.lessonTag=std::string(pairIndex>=coordination::advanced?"高级":"中级")+"    第 "+std::to_string(n+1)+" / "+std::to_string(courseCount())+" 课";
            cover=4;
            name=(home?std::string():study::number(i)+"  ")+coordination::pieces[pairIndex].title;
            detail=coordination::pieces[pairIndex].goal;
            if(!home) detail="双手配合   "+detail;
            if(duetBest[pairIndex]>=0) {
                if(home) detail+="    最佳 "+std::to_string(duetBest[pairIndex])+" 分";
                else progress=duetBest[pairIndex]/100.f;
            }
            if(!home && i==suggested) name+="  推荐";
            verb=keyboardAligned?"开始":"对齐";
        } else if(home && i==0 && suggested>=0) {
            const auto ex=study::courseAt(lessons,suggested);
            const int last=history.latest(ex);
            view.lessonTag=std::string(study::stage(ex))+"    第 "+std::to_string(suggested+1)+" / "+std::to_string(courseCount())+" 课";
            name=lessonName(ex);
            detail=last>=0 ? study::coaching(history.rows()[last]) : study::goal(ex);
            verb=keyboardAligned?(last>=0?"复习":"开始"):"对齐";
        } else if(home && i==0 && extraSongs() && progressForWork().recent()>=0) {
            const auto mode=MoonParts::Part(progressForWork().recent());
            const int total=MoonParts::total(mode);
            progress=float(progressForWork().saved[mode])/total;
            name="月光";
            detail=std::string(MoonParts::name(mode))+"跟弹    第 "+std::to_string(progressForWork().saved[mode]+1)
                +" / "+std::to_string(total)+" 组";
            verb=keyboardAligned?"继续":"对齐";
        } else if(shows && !menu.works.empty() && menu.work<0) {
            int item=i-int(menu.works.size());
            if(item<0){
                int id=menu.works[i];
                auto& piece=repertoire::list[id];
                name=piece.title;
                detail=std::string(piece.detail)+"    "+std::to_string(int(piece.frames/PianoLeap::fps+.5))+" 秒";
                verb="选择";
                cover=repertoire::cover(id);
                int recent=checkpoints[id].recent();
                if(recent>=0) progress=float(checkpoints[id].saved[recent])/totals[id][recent];
            } else {
                name=item==0?"肖邦    第二奏鸣曲片段":item==1?"月光    模拟指法":coordination::studies[item-2];
                detail=item==0?"真人示范    左手跳跃与换位":item==1?"德彪西    开头 25 秒":coordination::look[item-2];
                cover=item==0?1:item==1?0:4;
                verb=recitalReady()?"观看":"对齐";
            }
        } else if(shows && menu.work>=0) {
            cover=repertoire::cover(menu.piece());
            if(!i){
                name=repertoire::simulated(menu.piece())?"模拟指法示范":"真人示范";
                detail=currentWork().detail;
                verb=recitalReady()?"观看":"对齐";
            } else {
                auto mode=progressForWork().partAt(i-1);
                int total=totals[menu.piece()][mode];
                auto saved=progressForWork().saved[mode];
                name=std::string(MoonParts::name(mode))+"跟弹";
                verb=keyboardAligned?(saved?"继续":"开始"):"对齐";
                detail=saved?"继续第 "+std::to_string(saved+1)+" 组":"从第一组开始";
                detail+="    共 "+std::to_string(total)+" 组";
                if(total) progress=float(saved)/total;
            }
        } else if(shows || (home && i==0)) {
            name=showIndex<0?coordination::studies[i]:showIndex==1?"肖邦    真人示范":"月光";
            detail=showIndex<0?coordination::look[i]:showIndex==0?"演示未载入":showIndex==1?"左手跳跃与换位":"模拟指法";
            verb=recitalReady()?"观看":"对齐";
        } else if(home) {
            if(i==1) {name=realMenu()?"真人课程":"分级课程";verb="选课";icon=1;}
            if(i==2) {name="名曲研习";verb="选择";icon=2;}
            if(i==3) {name="自由弹奏";detail="MIDI";icon=3;}
            if(i==4) {name="设置记录";icon=4;}
        } else if(songsPage) {
            {
                const auto ex=study::courseAt(lessons,i);
                using E=ghost::Exercise;
                cover=ex==E::Star?2:ex==E::Tigers?3:(ex==E::ThreeFingers || ex==E::FiveFingers)?4:5;
                name=study::number(i)+"  "+lessonName(ex);
                const int last=history.latest(ex);
                detail=std::string(study::stage(ex))+"   "+study::goal(ex);
                if(last>=0) {
                    const auto& result=history.rows()[last];
                    progress=float(result.first)/result.count;
                    detail=std::string(study::stage(ex))+"   "+(study::ready(result)?"已达标":result.unclear*5>result.count?"待确认指法":"待复习")+(ex==E::Pulse?"   节奏分":"   首次正确");
                    record=true;
                }
            }
            verb=keyboardAligned?(record?"复习":"开始"):"对齐";
            if(i==suggested) name+="  推荐";
        } else {
            switch(i) {
                case 0:name="对齐琴键";verb="开始";break;
                case 1:name="练习记录";verb="查看";break;
                case 2:name=strictPractice?"严格模式":"普通模式";detail=strictPractice?"基础课需弹对指法":"基础课弹对键就继续";verb="切换";break;
                case 3:name="重做手型校准";detail=lessonName(introExercise);verb="开始";break;

            }
        }
        if(home && i==0 && suggested>=0 && !realMenu()) {
            const int rounds=study::today(history.rows(),std::time(nullptr));
            if(suggested==0 && !rounds) view.lessonTag="今日热身    三指起步";
            view.lessonTag+=rounds>=3?"    今日单手目标已完成":"    今日单手 "+std::to_string(rounds)+" / 3";
        }
        const bool available=!((shows && showIndex==1 && chopinClip.frames.empty()) || ((shows || (home && suggested<0)) && showIndex==0 && liveClip.frames.empty()));
        view.rows.push_back({name,detail,verb,icon,available,progress,cover,record});
    }
    auto& panel=*engine->getGeometry(Mesh::menuPanel);
    if(menuCache.update(view,drawing)) {
        panel.updateVertices(drawing.vertices);
        panel.updateColors(drawing.colors);
        panel.updateIndices(drawing.indices);
    }
    drawing.clear();
    const bool settings=menu.page==PianoMenu::Page::More;
    const float handleY=handinput::Grip::bar(settings);
    const auto frame=handinput::Grip::frame(settings,view.library);
    // Draw only the rim. A transparent centre quad would write depth over labels.
    auto rim=[&](float outset,float width,scoreview::Ink ink) {
        const float rx=frame.x-frame.r,ry=frame.y-frame.r,r=frame.r+outset;
        for(float sx:{-1.f,1.f}) {
            drawing.line(sx*(rx+r),-ry,sx*(rx+r),ry,width,ink);
            drawing.line(-rx,sx*(ry+r),rx,sx*(ry+r),width,ink);
            for(float sy:{-1.f,1.f}) {
                float x=rx+r,y=ry;
                for(int j=1;j<=12;++j) {
                    float t=j*.130899694f;
                    float u=rx+r*std::cos(t),v=ry+r*std::sin(t);
                    drawing.line(sx*x,sy*y,sx*u,sy*v,width,ink);
                    x=u;y=v;
                }
            }
        }
    };
    drawing.z=5;
    rim(7,14,grip.mode?scoreview::Ink{73,233,219,156}:grip.nearby?
        scoreview::Ink{137,213,255,132}:scoreview::Ink{179,202,229,72});
    drawing.z=6;
    rim(11,grip.mode?5:3,grip.mode?scoreview::Ink{167,255,246,255}:grip.nearby?
        scoreview::Ink{234,252,255,247}:scoreview::Ink{221,239,255,155});
    for(int side:{-1,1}) {
        bool held=grip.mode & (side<0?1:2);
        drawing.card(side*(frame.x+10),0,held?12:9,96,5,
            held?scoreview::Ink{75,255,214,255}:scoreview::Ink{212,240,255,214});
    }
    drawing.z=8;
    const float toolScale=1.f/menuScale();
    const float baseY=handleY-20*toolScale;
    auto chip=[&](float x,float width,handinput::FloatingBar::Action id) {
        drawing.card(x*1000*toolScale,baseY,width*toolScale,42*toolScale,15*toolScale,
            homeTools.hover==id?scoreview::Ink{23,129,141,255}:scoreview::Ink{15,44,71,242});
    };
    chip(homeTools.handle(),100,handinput::FloatingBar::Move);
    for(int i=0;i<homeTools.count;i++)chip(homeTools.button(i),86,homeTools.ids[i]);

    if(pointer.visible && std::abs(pointer.x)<395 && std::abs(pointer.y)<267) {
        if(pointer.target>=0) {
            const auto b=pointer.box;
            const float down=pointer.pressure;
            drawing.z=7;
            drawing.card(b.x,b.y,b.w-8-down*12,b.h-6-down*7,16,
                {91,232,255,uint8_t(38+down*58)});
            drawing.z=8;
            drawing.card(b.x,b.y-b.h*.5f+6+down*4,b.w*.38f,4,2,{122,247,242,245});

        }
        drawing.z=9;
        const float radius=pointer.nearby?15-pointer.pressure*6:11;
        if(pointer.nearby && pointer.target>=0) {
            const float halo=radius+7+pointer.pressure*5;
            drawing.oval(pointer.x,pointer.y,halo,halo,{86,231,255,uint8_t(60+pointer.pressure*72)});
            drawing.z=9.5f;
        }
        drawing.oval(pointer.x,pointer.y,radius,radius,{12,38,68,246});
        drawing.z=10;
        drawing.oval(pointer.x,pointer.y,radius-4,radius-4,{177,251,255,255});
    }
    const float factor=menuScale();
    auto transform=translate(center)*rotate(rot)*scale({factor,factor,factor});
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    if(!grip.mode) engine->hands.contact.set(translate(center)*rotate(rot),frame.x*.001f*factor,frame.y*.001f*factor,.006f*factor);
    panel.render(transform);
    drawGlass(transform);
    const auto barModel=translate(center)*rotate(rot)*translate({0,baseY*.001f*factor,0});
    if(homeTools.near)engine->hands.contact.set(barModel,.149f,.023f,.008f*factor);
    auto barLabel=[&](const char* name,float x){
        engine->renderText(name,barModel.Transform({x,0,.012f}),{.015f,.015f,.015f},rot,{210,250,255,255},true);
    };
    barLabel("拖动",homeTools.handle());
    for(int i=0;i<homeTools.count;i++)barLabel(homeTools.labels[i],homeTools.button(i));
    if(grip.mode==3) {
        const float sz=.020f*factor;
        engine->renderText(std::to_string(int(std::round(grip.zoom*100)))+"%",
            transform.Transform({.148f,handleY*.001f,.007f}),{sz,sz,sz},rot,{196,249,255,255},true);
    }
    for(const auto& l:menuCache.labels) {
        const float size=l.size*.001f*factor;
        const auto& b=pointer.box;
        const float press=pointer.visible && pointer.target>=0 && std::abs(l.x-b.x)<b.w*.5f &&
            std::abs(l.y-b.y)<b.h*.5f?pointer.pressure*4:0.f;
        const vec3 pos=transform.Transform({l.x*.001f,(l.y-press-(l.centered?0:.36f*l.size))*.001f,.007f});
        engine->renderText(l.text,pos,{size,size,size},rot,
                           {l.ink[0],l.ink[1],l.ink[2],l.ink[3]},l.centered);
    }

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
    const bool blackKeys = calibrationMethod == CalibrationMethod::BlackKeys;
    const bool guided = introPage == IntroPage::Align || calibrationMethod==CalibrationMethod::Corners;
    const auto back = guided && blackKeys ? std::string("X 重来    Y 两端对齐    B 返回") : std::string(alignOnly ? "对齐琴键" : duet>=0 ? duetTitle() : moonPractice.enabled ? MoonParts::name(part) : wantLeap ? (liveMoon()?currentWork().title:"幽灵手演示") : lessonName(introExercise)) + "     B 返回首页";
    const auto guide = [&](const alignkeys::Keyboard& keyboard) {
        const auto model = translate(keyboard.center) * rotate({0, keyboard.yaw, 0})
            * scale({keyboard.pitch / widthWhite, 1, keyboard.depth / heightWhite});
        renderKeyboardOverlay(model, true, false);
        if(calibrationMethod==CalibrationMethod::Corners) {
            const auto front=alignkeys::anchorPosition(keyboard);
            const vec3 edge=vec3{std::cos(keyboard.yaw),0,-std::sin(keyboard.yaw)}*(keyboard.pitch*alignkeys::whiteCount*.5f);
            mark(front-edge,saved);
            mark(front+edge,saved);
        } else mark(alignkeys::anchorPosition(keyboard), saved);
    };
    if (calibration == Calibration::Preview) {
        guide(preview);
        {
            if(online && feedback>0 && lastKey>=offset && lastKey<offset+numKeys) {
                auto model=translate(preview.center)*rotate({0,preview.yaw,0})*
                    scale({preview.pitch/widthWhite,1,preview.depth/heightWhite});
                lightKey(model,lastKey-offset,{255,204,67,220});
            }
            renderTrimPanel("",{});
            return;
        }
    }
    const char* findCursor = "右食指贴琴键，左食指点取点";
    const char* startOver = "长按左 X 重来    B 取消";
    const color yellow{255, 208, 50, 255};
    if (calibration == Calibration::FirstFront || calibration == Calibration::AlongFront) {
        const bool first = calibration == Calibration::FirstFront;
        if(guided && calibrationMethod==CalibrationMethod::Corners && handGuide) {
            if(!first) mark(frontAnchor,saved);
            if(calibrationCursor) mark(*calibrationCursor,yellow);
            std::string tip=first?"左手食指按一下最左白键":"右手食指按一下最右白键";
            std::string help="按在前端正中，稍停再松开";
            std::string state="看着指尖，其他手指放松";
            if(dwellMode) {
                tip=first?"左食指轻放最左白键":"右食指轻放最右白键";
                help="伸出食指，其他手指弯曲";
                state="前端正中停稳    "+std::to_string(int(tap.hold*100/.75))+"%";
            } else if(!online) {
                tip="未连接钢琴，可用停留对齐";
                help="请点重来，重新标记两端";
                state="也可用手柄定位";
            } else if(tap.error==handinput::Tap::Error::Wrong) state="按错了，请只按边上的白键";
            else if(tap.error==handinput::Tap::Error::Lost || !calibrationCursor)
                state=first?"请露出左手食指再按":"请露出右手食指再按";
            else if(tap.error==handinput::Tap::Error::Moving) state="按稳一点再试";
            if(!calibrationError.empty() && tap.error==handinput::Tap::Error::None) state=calibrationError;
            renderPanel(first?"1 / 2    真手对齐    左边":"2 / 2    真手对齐    右边",
                {tip,help,state},"食指点重来或返回");
            return;
        }
        if (!first) {
            const auto keyboard = calibrationCursor ? previewAtFront(*calibrationCursor) : std::nullopt;
            if (keyboard) guide(*keyboard);
            else mark(frontAnchor, saved);
        }
        if (calibrationCursor) mark(*calibrationCursor, yellow);
        const auto instruction = !calibrationCursor ? findCursor
            : (calibrationError.empty() ? "右食指贴琴键，左食指点取点" : calibrationError);
        if(guided && calibrationMethod==CalibrationMethod::Corners) {
            std::string tip=calibrationCursor?"扣一下右手柄食指扳机":"抬起右手柄，找到黄十字";
            if(calibrationCursor && !calibrationError.empty()) tip=calibrationError;
            if(!first && calibrationCursor && previewAtFront(*calibrationCursor))
                tip="位置合适，扣右扳机";
            if(calibrationCursor && !cornerStable) tip="停稳再扣右扳机";
            renderPanel(first?"1 / 2    找最左边的白键":"2 / 2    找最右边的白键",
                {first?"黄十字放在白键左前角":"黄十字放在白键右前角",
                 "贴着白键，选靠自己的一角",tip},
                "P-121    X 重来    Y 黑键对齐    B 返回");
            return;
        }
        if (guided && first)
            renderPanel("第 1 步   标第一颗黑键",
                {"键盘中间偏左，两颗一组的黑键，选左边那颗",
                 "黄十字贴在这颗黑键靠你一端的正中", instruction}, back);
        else if (guided)
            renderPanel("第 2 步   标另一颗黑键",
                {"往左或右约 25 厘米，再选一颗黑键",
                 "黄十字仍然对准黑键靠你的一端", instruction}, back);
        else if (first && blackKeys)
            renderPanel("第 1 步   标记 C#4 黑键",
                {"找中央 C 右边紧挨的黑键", "黄十字贴着黑键顶面，靠琴凳一端的正中", instruction}, startOver);
        else if (first)
            renderPanel("第 1 步   找到中央 C",
                {"从左数第 20 个白键", "黄十字对准靠琴凳的前沿正中", instruction}, startOver);
        else if (blackKeys)
            renderPanel("第 2 步   对齐黑键前端",
                {"往左或右找约 25 厘米外另一颗黑键的前端", instruction}, startOver);
        else
            renderPanel("第 2 步   对齐整排琴键",
                {"沿同一条前沿往左或右移约 25 厘米", instruction}, startOver);
        return;
    }
    if (placed && keyboardAligned)
        renderKeyboardOverlay(translate(pianoScene.pos) * rotate(pianoScene.rot) * scale(pianoScene.scl), true, false);
    if (calibration != Calibration::Left) mark(frontAnchor, saved);
    if (calibration == Calibration::Back) mark(frontRight, saved);
    if (calibrationCursor) mark(*calibrationCursor, yellow);

    const bool fullWidth = calibration == Calibration::Back && frontAnchor.Distance(frontRight) > .6f;
    const char* heading = calibration == Calibration::Left ? "第 1 点   中央 C 前沿"
        : (calibration == Calibration::Right ? "第 2 点   C5 前沿"
            : (fullWidth ? "第 3 点   中央 E 后沿" : "第 3 点   中央 C 后沿"));
    const char* location = calibration == Calibration::Left ? "中央 C 靠琴凳的一端"
        : (calibration == Calibration::Right ? "中央 C 往右一个八度，靠琴凳的一端"
            : "对准靠琴身的一端，黄十字贴在白键面上");
    const auto instruction = !calibrationCursor ? findCursor
        : (calibrationError.empty() ? "右食指贴琴键，左食指点取点" : calibrationError);
    renderPanel(heading, {location, instruction}, startOver);
}

void Piarno::renderHelp() {
    if (placed)
        renderKeyboardOverlay(translate(pianoScene.pos) * rotate(pianoScene.rot) * scale(pianoScene.scl), false, true);
    renderPanel("显示与按键说明", {
        std::string("琴键显示   ") + keyVisibilityName[keyVisibility] + "    右摇杆左右切换",
        "A 直接预览并调整键盘",
        "长按左 X 黑键两点对齐",
        "短按左 X 白键两点对齐    左 Y 三点测量",
        "双扳机快捷对位，手柄对准 E3 和 E5 白键中部",
        "握住右手柄侧键再按 A 进入或退出幽灵手",
        "A 播放、暂停或重播    幽灵手左 Y 换练习",
        "说明页扣右扳机翻转键盘",
        "普通模式短按左 Y 切换右手、左手或关闭示范",
        "普通模式长按左 Y 切换骨骼线与半透明手"},
        "按下右摇杆或 B 关闭说明");
}

void Piarno::renderTrimPanel(const std::string& title,std::initializer_list<std::string> lines) {
    if(!trimWindow.valid)return;
    using namespace trimui;
    bool ready=calibration==Calibration::Preview;
    Layout layout(ready,trimExpanded);
    float z=tools.edge.zoom;
    tools.region={219,trimExpanded?138.f:89.f,17};tools.regionY=0;
    auto board=translate(trimWindow.center)*rotate(trimWindow.rotation)*scale({z,z,z});
    engine->hands.contact.set(board,.219f,trimExpanded?.138f:.089f,trimTouch.pressed==None?.004f:.001f);
    drawing.clear();
    drawing.slate(438,trimExpanded?276:178,17);
    auto label=[&](const std::string& s,float x,float y,float sz,color c) {
        engine->renderText(s,board.Transform({x*.001f,y*.001f,.006f}),
            vec3{sz*.001f,sz*.001f,sz*.001f}*z,trimWindow.rotation,c,true);
    };
    const color white{238,248,255,255},mint{111,250,222,255};
    const char* names[]={"","返回","重来","微调",alignOnly?"确认保存":"确认开始","复位",
        "左","右","远","近","降","升","窄","宽","短","长","左转","右转"};
    drawing.z=2;
    for(int i=0;i<layout.count;i++) {
        const auto& b=layout.cells[i];
        bool hot=trimTouch.owner>=0 && trimTouch.hover==b.id && (trimTouch.armed || trimTouch.pressed==b.id);
        bool down=hot && trimTouch.pressed==b.id;
        drawing.z=down?1:hot?4:2;
        drawing.card(b.x,b.y,b.w-(down?5:0),b.h-(down?4:0),10,
            down?scoreview::Ink{158,255,214,255}:hot?scoreview::Ink{119,242,254,255}:
            b.id==Confirm?scoreview::Ink{87,236,203,255}:scoreview::Ink{38,74,105,255});
    }
    if(trimTouch.owner>=0 && trimTouch.hover!=None && (trimTouch.armed || trimTouch.pressed==trimTouch.hover)) {
        drawing.z=9;
        if(trimTouch.pressed!=None) drawing.oval(trimTouch.x,trimTouch.y,11,11,{21,136,132,200});
        drawing.z=10;
        drawing.oval(trimTouch.x,trimTouch.y,5,5,{255,255,255,255});
    }
    drawGlass(board);
    for(int i=0;i<layout.count;i++) {
        const auto& b=layout.cells[i];
        label(names[b.id],b.x,b.y,16,b.id==Confirm || (trimTouch.owner>=0 && trimTouch.hover==b.id && (trimTouch.armed || trimTouch.pressed==b.id))?
            color{4,30,44,255}:white);
    }
    if(!ready) {
        label(title,0,66,17,mint);
        float y=38;
        for(auto& s:lines){label(s,0,y,14,white);y-=22;}
        label("食指点按按钮",119,-49,14,mint);
    } else if(!trimExpanded) {
        label("核对琴键位置",0,58,21,mint);
        label("伸出食指，直接点确认",0,21,18,white);
        label("可试弹检查黄光，偏了点微调",0,-6,14,white);
    } else {
        label("食指轻点微调    试弹看黄光",0,112,16,mint);
        auto mm=[](int n){return std::to_string(n)+" mm";};
        std::ostringstream angle;
        angle<<std::fixed<<std::setprecision(1)<<cornerTrim.angle*.1f<<" 度";
        const std::string values[]={mm(cornerTrim.x),mm(cornerTrim.z),mm(cornerTrim.h),
            mm(int(std::round(preview.pitch*alignkeys::whiteCount*1000))),mm(int(std::round(preview.depth*1000))),angle.str()};
        const char* axes[]={"左右","前后","高度","总宽","键深","转向"};
        for(int i=0;i<6;i++){
            float x=i<3?-108:108,y=63-54*(i%3);
            label(axes[i],x,y+9,12,white);
            label(values[i],x,y-9,13,mint);
        }
    }
}

void Piarno::renderPanel(const std::string& title, std::initializer_list<std::string> lines,
                         const std::string& footer,color heading,color firstLine) {
    if (!scene->headValid) return;
    const auto& look = scene->headViewForward;
    float yaw = pianoScene.rot.y;
    alignkeys::view(scene->headForward.x, scene->headForward.z, yaw);
    if(calibrationMethod==CalibrationMethod::Corners && calibration!=Calibration::Off) {
        renderTrimPanel(title,lines);
        return;
    }
    const vec3 rot=tools.pose.valid?tools.pose.rotation:vec3{std::asin(std::clamp(look.y,-1.f,1.f)),yaw,0};
    float z=tools.edge.zoom;
    const auto basis = rotate(rot)*scale({z,z,z});
    const auto up = basis.Transform(vec3{0, 1, 0});
    const auto right = basis.Transform(vec3{1, 0, 0});
    constexpr float width = .65f, margin = .026f, row = .034f;
    const float height = .096f + row * lines.size();
    tools.region={width*500,height*500,25};tools.regionY=tools.page>=6 && tools.y<0?.136f:0;
    const auto center=tools.pose.valid?tools.pose.center+up*tools.regionY:scene->headPosition+.48f*look;
    const auto top=center+height*.5f*up;
    engine->hands.contact.set(translate(center)*basis,width/2,height/2,.003f);
    drawing.clear();
    drawing.slate(width*1000,height*1000,25);
    drawing.z=1;
    drawing.box(0,height*500-57,width*1000-56,1.2f,{174,216,250,134});
    drawGlass(translate(center)*basis*translate({0,0,-.005f}));
    const auto start = top - (width / 2 - margin) * right;
    const color white{240, 248, 255, 255};
    engine->renderText(title, start - .041f * up, vec3{.027f, .029f, .027f}*z, rot, heading, false);
    float offsetY = .080f;
    const float initialOffset=offsetY;
    for (const auto& line : lines) {
        engine->renderText(line, start - offsetY * up, vec3{.0195f, .022f, .0195f}*z, rot, offsetY==initialOffset?firstLine:white, false);
        offsetY += row;
    }
    engine->renderText(footer, start - (height - .017f) * up, vec3{.016f, .019f, .016f}*z,
        rot, color{185, 217, 243, 255}, false);
}

void Piarno::renderGhost() {
    if (!placed) return;
    if(ghostLesson.pulse() && ghostLesson.phase()==ghost::Phase::Complete) {
        const auto& b=ghostLesson.rhythm;
        renderPanel("节奏反馈    80 BPM",{
            "合拍 "+std::to_string(b.onTime)+"/6    偏早 "+std::to_string(b.early)+"    偏晚 "+std::to_string(b.late),
            "漏音 "+std::to_string(b.miss)+"    多弹 "+std::to_string(b.extra)+"    长音保持 "+std::to_string(b.held)+"/2",
            b.held<2?"长音数两拍再松开":b.miss || b.extra?"先唱出音名再对拍":b.early>b.late?"听清拍点再弹":b.late?"提前把手指放到键上":"节拍稳定    试试独立读谱",
            "仅评节奏与琴键    不评手指"},"A 再练一次    B 返回首页");
        return;
    }
    const auto* target = ghostLesson.target();
    const bool guided = introPage == IntroPage::Lesson;
    const bool aligning = !guided && engine->isButtonPressed(IO::rightTrigger) &&
                          engine->isButtonPressed(IO::leftTrigger);
    const bool setup = !keyboardAligned || aligning;
    const auto phase = ghostLesson.phase();
    const char* exercise = lessonName(ghostLesson.exercise());
    const std::string hand = ghostLesson.leftHand() ? "左手" : "右手";
    const auto noteCount = std::to_string(ghostLesson.noteCount());
    std::string status, cue;
    color feedbackColor{220, 205, 255, 255};
    color cueColor{230, 243, 255, 255};
    mat4 worldFromPiano = translate(pianoScene.pos) * rotate(pianoScene.rot) * scale(pianoScene.scl);
    if(setup) renderKeyboardOverlay(worldFromPiano, true, true);
    else {
        auto& faces=*engine->getGeometry(Mesh::keyFaces);
        const auto& blend=engine->hands.blend;
        const int opacity=keyFillAlpha[keyVisibility];
        faces.updateColors({209,223,236,color_t(blend.mix(std::min(90,opacity),opacity))});
        faces.render(worldFromPiano);
        for(int k=0;k<numKeys;++k) if(isBlack(k))
            lightKey(worldFromPiano,k,{8,16,31,color_t(blend.mix(112,235))});
    }
    if (setup) {
        status = "请先对齐真实琴键";
        cue = guided ? "按右手柄 A 对齐" : "长按左 X 开始黑键对齐";
    } else if (target) {

        const auto& judged=ghostLesson.result();
        cueColor=ghostLesson.leftHand()?color{249,39,126,204}:color{8,145,255,204};
        bool targetFeedback=false;
        if (phase==ghost::Phase::Follow && online && feedback>0 && lastKey==judged.played &&
            !ghostLesson.checkingFinger() && lastKey>=offset && lastKey<offset+numKeys) {
            targetFeedback=lastKey==target->midi && judged.verdict!=ghost::Verdict::None;
            if(judged.verdict==ghost::Verdict::WrongKey)
                lightKey(worldFromPiano,lastKey-offset,{255,45,68,237});
            else if(judged.verdict==ghost::Verdict::Match)
                lightKey(worldFromPiano,lastKey-offset,{38,238,155,225});
            else if(judged.verdict==ghost::Verdict::WrongFinger || judged.verdict==ghost::Verdict::FingerUnclear)
                lightKey(worldFromPiano,lastKey-offset,{255,178,42,227});
        }
        if(!targetFeedback && !ghostLesson.approaching() &&
           (!ghostLesson.reading() || judged.verdict==ghost::Verdict::WrongKey)) lightKey(worldFromPiano,target->midi-offset,cueColor);
        cue = hand + fingerName(target->finger)
            + "   " + std::to_string(ghostLesson.step()+1-ghostLesson.firstShown()) + "/" +
              std::to_string(ghostLesson.endShown()-ghostLesson.firstShown());
        const auto note = target->midi == 60 ? std::string("中央 C") :
            target->midi == 48 ? std::string("C3 中央 C 左侧低八度") : noteName(target->midi);
        cue = note + "   " + cue;
        if (ghostLesson.melodySong()) {
            if (ghostLesson.exercise()==ghost::Exercise::Star) {
                const auto pos=ghostLesson.step()%14;
                if (ghostLesson.step()/14!=1 && (pos==2 || pos==7))
                    cue += pos==2 ? "   右移一白键" : "   左移一白键";
            }
            cue += target->beats==1 ? "   半拍" : target->beats==4 ? "   两拍" : "   一拍";
            if (target->midi==55) cue += "   中央 C 左边的低音 G";
        } else if (target->beats > 1) cue += "   " + std::to_string(target->beats) + " 拍";
        const auto& result = ghostLesson.result();
        if (phase == ghost::Phase::Watch) {
            status = guided ? std::string("先看示范    ")+study::goal(ghostLesson.exercise()) : std::string(exercise)+"    先看幽灵手示范";
        } else if (!online) {
            status = "未连接 MIDI，请检查钢琴和电脑转发";
            feedbackColor = color{255, 211, 95, 255};
        } else if (ghostLesson.approaching()) {
            status = "等音条落到琴键再弹";
        } else if (ghostLesson.checkingFinger()) {
            status = guided ? "正在看你用哪根手指" : "已收到 " + noteName(target->midi) + "，正在识别指法";
        } else if (result.verdict == ghost::Verdict::None) {
            status = guided ? "用提示的手指弹亮起的琴键" : "跟着幽灵手弹";
        } else {
            switch (result.verdict) {
                case ghost::Verdict::Match:
                    status = "弹对了";
                    feedbackColor = color{90, 255, 175, 255};
                    break;
                case ghost::Verdict::FingerUnclear:
                    if (!ghostLesson.strict())
                        status = "键对了，指法未确认，继续弹";
                    else if (result.evidence == ghost::Evidence::OutsideKey)
                        status = "指尖偏离亮键，请检查对齐";
                    else if (result.evidence == ghost::Evidence::WeakMotion)
                        status = "没看清下压，请抬指再弹";
                    else if (result.evidence == ghost::Evidence::Ambiguous)
                        status = "手指分不清，请单指再弹";
                    else
                        status = "没看清" + hand + "，请放下手柄再弹";
                    feedbackColor = color{255, 211, 95, 255};
                    break;
                case ghost::Verdict::WrongFinger:
                    status = std::string("键对了，用了") + fingerName(result.finger)
                        + (ghostLesson.strict() ? "，请换" : "，建议用") + fingerName(result.expected.finger);
                    feedbackColor = color{255, 181, 80, 255};
                    break;
                case ghost::Verdict::WrongKey:
                    status = "弹了 " + noteName(result.played) + "，请弹亮键 " + note;
                    feedbackColor = color{255, 130, 112, 255};
                    break;
                case ghost::Verdict::None:
                    break;
            }
        }
    } else {
        const auto& score = ghostLesson.summary();
        status = dock.segment?"分段练习完成":practice::Review::grade(score.firstCorrect,int(ghostLesson.noteCount()))+"    首次正确 "
            + std::to_string(score.firstCorrect) + "/" + noteCount;
        cue = "错键 " + std::to_string(score.wrongKeys) + "   错指 " + std::to_string(score.wrongFingers)
            + "   未看清 " + std::to_string(score.unclear);
        feedbackColor = color{90, 255, 175, 255};
    }
    if (!setup && ghostLesson.fitting() && online) {
        const auto v=ghostLesson.result().verdict;
        status=v==ghost::Verdict::WrongKey ? "手型校准   请弹亮起的白键" :
               v==ghost::Verdict::FingerUnclear ? "手型校准   露出五指，抬指再弹" :
               "手型校准   放下手柄，跟着亮键慢弹";
    } else if (!setup && justFitted && phase==ghost::Phase::Watch) {
        status=ghostLesson.fitSaved() ? "手型已保存   请看示范" : "本次手型已生效   请看示范";
    }
    if(!setup && target && !ghostLesson.fitting()) {
        lessonScore.clear();
        lessonScore.length=ghostLesson.scoreLead();
        double now=0;
        for(size_t i=ghostLesson.firstShown();i<ghostLesson.endShown();++i) {
            const double start=lessonScore.length;
            if(i==ghostLesson.step()) now=start+ghostLesson.scoreElapsed();
            lessonScore.add(start,start+ghostLesson.scoreDuration(i),
                            ghostLesson.scoreNote(i).midi,ghostLesson.leftHand()?0:1,ghostLesson.scoreNote(i).finger);
        }
        lessonScore.estimate();
        if(!lessonScore.notes.empty())lessonScore.beat=ghostLesson.scoreDuration(ghostLesson.firstShown())/
            ghostLesson.scoreNote(ghostLesson.firstShown()).beats;
        if(ghostLesson.reading()) {
            cue="第 "+std::to_string(ghostLesson.step()+1)+" 音";
            if(online && ghostLesson.result().verdict==ghost::Verdict::None)
                status=ghostLesson.approaching()?"看下一个音的位置":"看紫线上的音符    试着弹出来";
        }
        if(ghostLesson.reading() && ghostLesson.exercise()==ghost::Exercise::ReadSteps &&
           ghostLesson.step()==0 && !ghostLesson.drilling()) cue+="    从中央 C 开始";
        if(ghostLesson.timed()) {
            const auto& beat=ghostLesson.rhythm;
            if(beat.t<0) cue="预备    "+std::to_string(int(std::ceil(-beat.t/ghost::Rhythm::beat)));
            if(online) status="听拍弹奏    长音按两拍    不等音";
            if(beat.t>=0) status="合拍 "+std::to_string(beat.onTime)+"    偏早 "+std::to_string(beat.early)+
                "    偏晚 "+std::to_string(beat.late)+"    漏音 "+std::to_string(beat.miss);
        }
        const std::string mode=ghostLesson.timed()?"80 BPM":ghostLesson.reading()?"看谱":ghostLesson.drilling()?"错句练习":phase==ghost::Phase::Watch?(engine->hands.recital?"真人慢放":"动作适配"):ghostLesson.strict()?"严格跟弹":"跟弹";
        if(lessonPaused && ghostLesson.pulse()) status="已暂停    A 继续    跟弹重新数拍";
        const std::string help=guided && !(lessonPaused && ghostLesson.pulse())?(phase==ghost::Phase::Watch?"    Y 跳过示范    A 暂停":"    A 暂停"):"";
        if(audition) {
            renderScore(lessonScore,now,"示范    "+cue,"A 播放或暂停    B 返回跟练",true);
            return;
        }
        if(dock.flow && online) status="错段 "+std::to_string(dock.errors.size())+"    漏音 "+std::to_string(ghostLesson.skipped);
        renderScore(lessonScore,now,(dock.flow?std::string("连续演奏"):mode)+"    "+cue,status+help+"    B 返回",true,feedbackColor);
        return;
    }
    std::string extra;
    if (!setup && phase == ghost::Phase::Complete) {
        const auto& score = ghostLesson.summary();
        const int finger = score.reviewFinger();
        std::string advice = dock.segment?"分段练习不存成绩":lessonReview.wrong ? "常错音    "+lessonReview.frequent() : finger ? "再练一次，注意" + hand + fingerName(finger)
            : score.wrongKeys ? "再练一次，看准亮键再弹"
            : score.unclear && !ghostLesson.strict() ? "琴键正确，部分指法未确认" : "琴键和指法都对了";
        if(dock.freestyle) advice="漏音 "+std::to_string(ghostLesson.skipped)+"    错段 "+std::to_string(dock.errors.size())+"    不存成绩";
        else if(guided && ghostLesson.drilling()) {
            advice=score.wrongKeys || score.wrongFingers ? "再练这四音    看清琴键和指号" :
                   score.unclear ? "错句已弹完    部分指法未确认" : "这四音已弹对    试试完整一遍";
        } else if(guided && !dock.segment) {
            if(auto spot=ghostLesson.troubleSpot()) {
                const auto n=ghostLesson.scoreNote(*spot);
                advice="重点练第 "+std::to_string(*spot+1)+" 音    "+noteName(n.midi)+"    "+hand+fingerName(n.finger);
            } else if(score.unclear) advice="部分指法未确认    露出五指再试";
            else {
                const int next=suggestedCourse();
                if(next==courseCount()) advice="首页推荐    错句复习";
                else if(next>=0) advice="首页推荐    "+courseTitle(next);
                else advice="分级课已达标    到名曲研习看真人示范";
            }
        }
        if(!notebook.saved) advice="错句未存入本机";
        if(guided) {
            renderPanel(status,{cue,advice},nextLessonRow()<0?"分级课程最后一课":"下一课    "+courseTitle(nextLessonRow()));
            return;
        }
        extra=advice;
    }
    std::string controls = setup ? "E3、E5 双扳机快捷对位    B 按键说明"
        : "A 重播    左 Y 换练习    B 返回首页    按右摇杆看说明";
    if (guided) {
        controls = "B 返回首页";
        if (!setup && phase == ghost::Phase::Watch) controls = ghostLesson.melodySong() ? "看完自动跟弹   Y 跳过示范   B 返回首页" : "看完自动跟弹    B 返回首页";
        if (!setup && phase == ghost::Phase::Follow) controls = std::string(exercise) + "    跟弹    B 返回首页";
        if (!setup && phase == ghost::Phase::Complete) {
            controls="A 重练全课    B 首页";
            if(ghostLesson.drilling() || (!dock.segment && ghostLesson.troubleSpot()))
                controls="Y 或右中指捏合练错句    "+controls;
        }
    }
    if (!setup && phase == ghost::Phase::Complete)
        controls = std::string(dock.segment?"分段练习不存成绩    ":history.saved() ? "成绩已保存    " : "保存失败    ") + controls;
    if (!setup && !ghostLesson.fitting())
        controls=std::string(ghostLesson.strict()?"严格   ":"普通   ")+controls;
    if (!setup && ghostLesson.fitting()) controls="每指弹一次    A 跳过校准    B 返回首页";
    if(extra.empty())renderPanel(status,{cue},controls,feedbackColor,cueColor);
    else renderPanel(status,{cue,extra},controls,feedbackColor,cueColor);
}

// Follow the key outline behind neighbouring raised accidentals.
void Piarno::lightKey(mat4& model,int k,color tint) {
    const auto& key=pianoKeys[k];
    Object pad=ghostPad;
    pad.col=tint;
    const float back=-heightWhite/2, split=back+heightBlack;
    const auto strip=[&](float l,float r,float from,float to,float y) {
        pad.pos={(l+r)/2,y,(from+to)/2};
        pad.scl={r-l,to-from,1};
        pad.render(&model);
    };
    float l=key.pos.x-key.scl.x/2, r=key.pos.x+key.scl.x/2;
    if(isBlack(k)) {
        strip(l,r,back,split,blackHover+.0023f);
        return;
    }
    strip(l,r,split,heightWhite/2,.0023f);
    if(k && isBlack(k-1)) l=pianoKeys[k-1].pos.x+pianoKeys[k-1].scl.x/2+gap/2;
    if(k+1<numKeys && isBlack(k+1)) r=pianoKeys[k+1].pos.x-pianoKeys[k+1].scl.x/2-gap/2;
    strip(l,r,back,split,.0023f);
}

void Piarno::drawGlass(const mat4& model) {
    if(drawing.indices.empty()) return;
    auto& mesh=*engine->getGeometry(Mesh::scorePanel);
    mesh.updateVertices(drawing.vertices);
    mesh.updateColors(drawing.colors);
    mesh.updateIndices(drawing.indices);
    glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
    mesh.render(model);
    glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
}

void Piarno::renderScore(const scoreview::Timeline& music,double now,const std::string& heading,
                         const std::string& footer,bool waterfall,color footerColor) {
    const auto base=translate(pianoScene.pos)*rotate(pianoScene.rot);
    const vec3 tilt{-.18f,0,0};
    const bool practice=waterfall && (introPage==IntroPage::Lesson || moonPractice.enabled);
    const bool readOnly=introPage==IntroPage::Lesson && ghostLesson.reading();
    const bool compact=practice && !showStaff && !readOnly;
    const auto& layers=engine->hands.blend;
    const auto& blend=layers.current();
    const bool showBlend=moonPractice.enabled && introPage==IntroPage::Leap;
    const bool basic=introPage==IntroPage::Lesson;
    const bool controls=!audition && ((basic && lessonPaused && !ghostLesson.pulse()) || (showBlend && leap->paused && !moonPractice.done()));
    using B=handinput::FloatingBar;
    const bool local=tools.pose.valid;
    const float factor=local?B::layerScale*tools.edge.zoom:1.f;
    const bool small=compact && !controls;
    tools.region={(controls?390.f:405.f)*B::layerScale,(controls?199.f:small?40.f:175.f)*B::layerScale,16};
    tools.regionY=B::scoreY(small)+(small?.134f*B::layerScale:0);
    const auto board=local?translate(tools.pose.center)*rotate(tools.pose.rotation)*
        translate({0,B::scoreY(small)*tools.edge.zoom,0})*scale({factor,factor,factor}):
        translate(tools.shift)*base*translate({0,controls?.369f:compact?.093f:.337f,-.444f})*rotate(tilt);
    if(controls) {
        std::vector<scoreview::Caption> labels;
        if(duet>=0) {
            scoreview::layerSurface(drawing,labels,layers.selected,
                {layers.percent,layers.guide.percent,layers.skeleton.percent,layers.notes.percent},
                0,false,int(moonPractice.completed()),int(moonPractice.count()),
                int(std::lround(100*leap->speed())),showStaff,moonPractice.review,duetTitle());
        } else if(basic) {
            auto review=lessonReview;
            if(ghostLesson.phase()==ghost::Phase::Follow && !dock.segment) {
                review.groups=int(ghostLesson.step());
                review.clean=ghostLesson.summary().firstCorrect;
            }
            scoreview::layerSurface(drawing,labels,layers.selected,
                {layers.percent,layers.guide.percent,layers.skeleton.percent,layers.notes.percent},
                ghostLesson.leftHand()?1:2,false,int(ghostLesson.step()),int(ghostLesson.noteCount()),
                int(std::lround(100*lessonSpeed())),showStaff,review,lessonName(ghostLesson.exercise()),ghostLesson.summary().wrongFingers);
        } else {
            const auto shown=picker.preview<0?part:MoonParts::Part(picker.preview);
            const int total=totals[menu.piece()][shown];
            const int completed=picker.preview<0?int(moonPractice.completed()):int(progressForWork().saved[shown]);
            scoreview::layerSurface(drawing,labels,layers.selected,
                {layers.percent,layers.guide.percent,layers.skeleton.percent,layers.notes.percent},
                int(shown),picker.preview>=0,completed,total,int(std::lround(100*leap->speed())),showStaff,
                picker.preview<0?moonPractice.review:progressForWork().reviews[shown]);
        }
        if(local && tools.layerNear) {
            drawing.z=12;
            drawing.oval(tools.sx,tools.sy,8,8,{255,230,162,255});
        }
        drawGlass(board);
        for(const auto& l:labels) {
            const float size=l.size*.001f*factor;
            engine->renderText(l.text,board.Transform({l.x*.001f,(l.y-(l.centered?0:.36f*l.size))*.001f,.007f}),
                {size,size,size},local?tools.pose.rotation:pianoScene.rot+tilt,{l.ink[0],l.ink[1],l.ink[2],l.ink[3]},l.centered);
        }
    } else {
        if(compact) drawing.compact(showBlend,blend.percent,blend.hint>0);
        else {
            drawing.staff(music,now);
            if(showBlend) drawing.blendSlider(blend.percent,blend.hint>0);
        }
        drawGlass(board);
        auto label=[&](const std::string& text,float y,float size,color tint) {
            size=std::min(size,1.73f/std::max(1.f,float(text.size())));
            engine->renderText(text,board.Transform({0,y,.005f}),{size*factor,size*factor,size*factor},local?tools.pose.rotation:pianoScene.rot+tilt,tint);
        };
        if(showBlend) {
            auto header=[&](const std::string& text,float x,float size,color ink) {
                engine->renderText(text,board.Transform({x,.153f,.006f}),{size*factor,size*factor,size*factor},local?tools.pose.rotation:pianoScene.rot+tilt,ink);
            };
            header(blend.hint>0?"按下右摇杆重置当前项":heading,-.224f,
                   blend.hint>0?.018f:std::min(.018f,.62f/std::max(1.f,float(heading.size()))),{242,250,255,255});
            header(scoreview::layerName(layers.selected),.001f,.016f,{190,210,234,255});
            header("淡",.087f,.016f,{112,241,217,255});
            header("浓",.302f,.016f,{188,182,255,255});
            header(std::to_string(blend.percent)+"%",.362f,.017f,{242,250,255,255});
        } else label(heading,.153f,.021f,{242,250,255,255});
        if(!compact && music.bars.empty())
            engine->renderText("估算节拍",board.Transform({.315f,.117f,.009f}),
                vec3{.013f,.013f,.013f}*factor,local?tools.pose.rotation:pianoScene.rot+tilt,{69,83,102,255},true);
        label(footer+(practice && !readOnly?(compact?"    X 展开谱面":"    X 收起谱面"):""),
              compact?.117f:-.153f,.018f,footerColor);
    }
    if(!waterfall || readOnly) return;
    const vec3 incline{-1.15f,0,0};
    const auto ramp=base*translate({0,.016f,-heightWhite*pianoScene.scl.z/2-.013f})*rotate(incline);
    auto laneX=[&](int midi){return pianoKeys[midi-offset].pos.x*pianoScene.scl.x*1000;};
    constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    std::bitset<128> hits;
    const bool follow=practice && (showBlend || ghostLesson.phase()==ghost::Phase::Follow);
    scoreview::Cues cues;
    if(showBlend || basic) cues.intensity=layers.notes.percent*.01f;
    if(showBlend) {
        const size_t limit=dock.looping()?size_t(dock.b+1)*(duet==2?2:1):moonPractice.count();
        cues.follow(moonPractice,leap->cursor,PianoLeap::fps,leap->speed(),limit);
        for(int k=28;k<=100;k++) {
            const auto state=moonPractice.light(k);
            hits[k]=state==MoonPractice::Light::Correct;
            cues.partial[k]=state==MoonPractice::Light::Partial;
            cues.wrong[k]=state==MoonPractice::Light::Wrong;
        }
    } else if(follow && ghostLesson.target()) {
        if(!ghostLesson.approaching()) cues.targets.set(ghostLesson.target()->midi);
        const size_t index=ghostLesson.step() + (ghostLesson.scoreElapsed()>=0);
        for(size_t j=index;j<index+2 && j>=ghostLesson.firstShown() && j<ghostLesson.endShown() &&
           j-ghostLesson.firstShown()<music.notes.size() && (!dock.looping() || j<=size_t(dock.b));++j){
            const auto& n=music.notes[j-ghostLesson.firstShown()];
            cues.rate=lessonSpeed();
            cues.prepare(n.start-now,std::bitset<128>{}.set(n.midi));
        }
        const auto& result=ghostLesson.result();
        if(feedback>0 && lastKey>=28 && lastKey<=100 && result.played==lastKey && !ghostLesson.checkingFinger()) {
            hits[lastKey]=result.verdict==ghost::Verdict::Match;
            cues.wrong[lastKey]=result.verdict==ghost::Verdict::WrongKey;
            cues.partial[lastKey]=result.verdict==ghost::Verdict::WrongFinger || result.verdict==ghost::Verdict::FingerUnclear;
        }
    }
    struct Caption {float x,y,size;int value;bool finger;};
    static thread_local std::vector<Caption> captions;
    captions.clear();
    drawing.waterfall(music,now,laneX,[&](const scoreview::Note& n,float x,float y,float size,bool finger){
        captions.push_back({x*.001f,y*.001f,size*.001f,finger?n.finger:n.midi%12,finger});
    },follow?&hits:nullptr,cues);
    drawGlass(ramp);
    if(cues.strength()>0 || cues.targets.any()){
        const auto plane=base*translate({0,blackHover+.005f,-heightWhite*pianoScene.scl.z/2+.018f})*
                         rotate(vec3{-1.5707963f,0,0});
        drawing.landing(cues,laneX);
        drawGlass(plane);
        for(int k=28;k<=100;k++) if(cues.targets[k]){
            const float size=scoreview::sharp(k)?.012f:.016f;
            engine->renderText(names[k%12],
                plane.Transform({laneX(k)*.001f,scoreview::Drawing::targetY(k)*.001f,.003f}),
                {size,size,size},pianoScene.rot+vec3{-1.5707963f,0,0},
                {255,255,255,color_t(255*cues.intensity)});
        }
    }
    for(const auto& c:captions)
        engine->renderText(c.finger?std::to_string(c.value):names[c.value],
            ramp.Transform({c.x,c.y,.004f}),{c.size,c.size,c.size},pianoScene.rot+incline,
            {255,255,255,color_t(255*cues.intensity*std::clamp((.330f-c.y)/.094f,0.f,1.f))});
    if(practice) for(int k=0;k<numKeys;++k) {
        if(isBlack(k) || (showBlend && moonPractice.light(k+offset)!=MoonPractice::Light::None)) continue;
        const auto& key=pianoKeys[k];
        engine->renderText(k+offset==middleC?"C4":names[(k+offset)%12],
            key.globalPos(vec3{key.pos.x,.005f,heightWhite/2-.012f}),
            {.011f,.013f,.011f},pianoScene.rot+vec3{-1.24f,0,0},{11,23,39,246});
    }
}

practice::PalmMenu::Action Piarno::updatePalm(bool active,bool midi,double dt) {
    using Q=practice::PalmMenu;
    const auto eye=scene->headPosition;
    const bool up=active && ((palm.open && (palmTools.edge.mode || palmTools.quiet>0)) || engine->hands.leftPalmUp(eye,pianoScene.pos.y+.17f));
    if(palm.update(active,up,midi,dt)) {
        float z=palmTools.edge.zoom;
        palmTools={};palmTools.edge.zoom=z;palmTools.region={170,93,24};
        palmTools.setup(1,.124f);
        float yaw=pianoScene.rot.y;
        alignkeys::view(scene->headForward.x,scene->headForward.z,yaw);
        palm.rotation={-.22f,yaw,0};
        palm.center=eye+rotate({0,yaw,0}).Transform({0,-.10f,-.44f});
        palmTools.pose.valid=true;
        palmTools.pose.center=palmTools.pose.goal=palm.center;
        palmTools.pose.rotation=palm.rotation;
        log("Left palm opened");
    }
    if(!palm.open) return Q::None;
    const auto inv=(translate(palm.center)*rotate(palm.rotation)).InvertedHomogeneousTransform();
    handinput::Point world[2],tips[2];
    float distances[2][2];
    engine->hands.pinchDistances(eye.y-.8f,distances);
    float pinch[2]={distances[0][0],distances[1][0]};
    for(int i=0;i<2;i++)if(auto p=engine->hands.indexTip(i==0,false)){
        world[i]=p;tips[i]=palmTools.local(inv.Transform(*p));
    }
    const bool gripping=palmTools.edge.mode!=0;
    if(palmTools.manipulate(world,tips,pinch,eye,scene->headViewForward,float(dt),engine->hands.wristCenter())){
        if(!gripping && palmTools.edge.mode)engine->sound.button();
        palm.center=palmTools.pose.center;palm.rotation=palmTools.pose.rotation;
        palm.release();return Q::None;
    }
    tips[0].reset();
    auto tip=tips[1];
    const float open[2]={-1,-1};
    if(palmTools.tick(tips,open,float(dt))==handinput::FloatingBar::Move){
        engine->sound.button();
        log("Drag palm start");
    }
    auto& pose=palmTools.pose;
    auto grab=palmTools.dragPoint(tips,pose,rotate(pose.rotation));
    pose.update(eye,scene->headViewForward,false,true,grab,0,0,float(dt),true);
    palm.center=pose.center;
    palm.rotation=pose.rotation;
    if(palmTools.near || palmTools.quiet>0) {palm.release();return Q::None;}
    auto action=palm.touch(tip);
    if(action==Q::None) return action;
    engine->sound.button();
    log("Palm action="+std::to_string(action));
    auto& layers=engine->hands.blend;
    if(action==Q::Display && introPage==IntroPage::Leap && !moonPractice.enabled) {
        palm.settings=false;
        leap->fineSpeed=0;
        leap->rate=(leap->rate+1)%3;
    }
    if(action==Q::Layer) layers.selected=(layers.selected+1)%4;
    if(action==Q::Minus || action==Q::Plus || action==Q::Reset) {
        auto& level=layers.channel(layers.selected);
        level.percent=action==Q::Reset?(layers.selected==3?100:PracticeBlend::normal):
            std::clamp(level.percent+(action==Q::Plus?5:-5),layers.selected==3?25:0,100);
        level.hint=2;
        saveDisplaySettings();
    }
    if(action==Q::Staff && (introPage==IntroPage::Lesson || moonPractice.enabled)) {
        showStaff=!showStaff;
        saveDisplaySettings();
    }
    return action;
}

void Piarno::renderPalm() {
    using Q=practice::PalmMenu;
    const bool basic=introPage==IntroPage::Lesson;
    const bool finished=basic?ghostLesson.phase()==ghost::Phase::Complete:moonPractice.enabled?moonPractice.done():leap->gap();
    const auto& layers=engine->hands.blend;
    const char* play=finished?"再练一次":(basic?lessonPaused:leap->paused)?"继续":"暂停";
    const char* staff=showStaff?"收起谱面":"展开谱面";
    const char* display=basic || moonPractice.enabled?"显示设置":"变速";
    const char* names[]={play,display,"回首页","重新开始","重新对齐","收起",
        "切换图层","淡 5%","浓 5%",staff,"恢复默认","返回"};
    float z=palmTools.edge.zoom;
    const auto model=translate(palm.center)*rotate(palm.rotation)*scale({z,z,z});
    drawing.clear();
    drawing.slate(340,186,24);
    drawing.z=2;
    drawing.card(0,124,104,48,16,palmTools.near?scoreview::Ink{18,132,144,255}:scoreview::Ink{30,71,105,255});
    engine->hands.contact.set(model*translate({0,.027f,0}),.17f,.121f,.004f);
    int base=palm.settings?Q::Layer:Q::Play;
    for(int i=0;i<6;i++) {
        int id=base+i;
        drawing.z=2;
        drawing.card(Q::x(i),Q::y(i),palm.pressed==id?91:98,54,15,
            palm.pending==id?scoreview::Ink{150,87,29,255}:palm.hover==id?scoreview::Ink{33,131,150,255}:
            i==0?scoreview::Ink{19,102,115,255}:scoreview::Ink{40,67,100,238});
    }
    if(palm.cursor) {
        drawing.z=11;
        drawing.oval(palm.cursor->x*1000,palm.cursor->y*1000,6,6,{255,218,124,255});
    }
    drawGlass(model);
    auto caption=[&](std::string text,float x,float y,float size,color c) {
        engine->renderText(text,model.Transform({x*.001f,y*.001f,.007f}),vec3{size,size,size}*z,palm.rotation,c,true);
    };
    std::string title=palm.settings?std::string(scoreview::layerName(layers.selected))+"    "+std::to_string(layers.current().percent)+"%":
        palm.pending?"再点一次确认    放下左手取消":"快捷菜单    放下左手收起";
    caption("拖动",0,124,.017f,{225,252,255,255});
    caption(title,0,68,.016f,{133,244,231,255});
    for(int i=0;i<6;i++) caption(palm.pending==base+i?"确认":names[base+i-1],
        Q::x(i),Q::y(i),.016f,{248,252,255,255});
}

void Piarno::startAudition() {
    if(audition) return;
    const bool basic=introPage==IntroPage::Lesson;
    if(basic ? ghostLesson.phase()!=ghost::Phase::Follow :
        (!moonPractice.enabled || moonPractice.done() || leap->frames.empty())) return;
    auto& state=audition.emplace();
    dock.release();
    state.savedDock=dock;
    dock={};
    state.independent=recall;
    recall=false;
    state.rate=basic?lessonRate:leap->rate;
    state.fineSpeed=basic?lessonFine:leap->fineSpeed;
    state.paused=basic?lessonPaused:leap->paused;
    if(basic) {
        ghostLesson.clearPendingKeys();
        state.lesson=ghostLesson;
        ghostLesson.seekPractice(ghostLesson.step(),ghost::Phase::Watch);
        lessonPaused=false;
    } else {
        state.cursor=leap->cursor;
        moonPractice.enabled=false;
        leap->cursor=std::max(0,moonPractice.stop()-12);
        leap->paused=false;
    }
    feedback=0;
    log("Audition start index="+std::to_string(dockIndex()));
}

void Piarno::finishAudition() {
    auto& state=*audition;
    if(state.lesson) {
        ghostLesson=std::move(*state.lesson);
        lessonPaused=state.paused;
        lessonRate=state.rate;lessonFine=state.fineSpeed;
    } else {
        leap->cursor=state.cursor;
        leap->paused=state.paused;
        leap->rate=state.rate;leap->fineSpeed=state.fineSpeed;
        moonPractice.enabled=true;
        moonPractice.resetInput();
    }
    recall=state.independent;
    dock=state.savedDock;
    audition.reset();
    feedback=0;lastKey=-1;
    engine->sound.mute();
    gestures.quiet=.3;
    log("Audition resume index="+std::to_string(dockIndex()));
}

int Piarno::dockCount() const {
    if(introPage==IntroPage::Lesson) return !audition && ghostLesson.pulse()?0:int(ghostLesson.noteCount());
    if(!moonPractice.enabled) return int(leap->frames.size());
    return int(moonPractice.count())/(duet==2?2:1);
}
int Piarno::dockIndex() const {
    if(introPage==IntroPage::Lesson) return int(ghostLesson.step());
    if(!moonPractice.enabled) return leap->index();
    return int(moonPractice.completed())/(duet==2?2:1);
}
void Piarno::seekDock(int index) {
    if(dockCount()<=0) return;
    if(audition) {
        audition->ended=false;
        if(audition->lesson) ghostLesson.seekPractice(index,ghost::Phase::Watch);
        else leap->cursor=index;
        engine->sound.mute();
        return;
    }
    index=dock.seekIndex(index,dockCount());
    feedback=0;lastKey=-1;
    if(introPage==IntroPage::Lesson) {
        ghostLesson.seekPractice(index,ghostLesson.phase(),dock.flow);
        lessonReview={};
    } else if(moonPractice.enabled) {
        moonPractice.seekPractice(*leap,index*(duet==2?2:1));
        if(dock.flow) leap->cursor=std::max(0.,leap->cursor-.45*PianoLeap::fps*leap->speed());
    } else leap->cursor=index;
}
mat4 Piarno::dockPose() const {
    const auto& panel=tools.split?leftTools:tools;
    return translate(panel.pose.center)*rotate(panel.pose.rotation)*
        translate({0,handinput::FloatingBar::dockY*panel.edge.zoom,0});
}
bool Piarno::touchDock() {
    auto& panel=transport();
    if(!panel.pose.valid || (!audition && introPage==IntroPage::Lesson && ghostLesson.pulse())) return false;
    using D=practice::Dock;
    auto inverse=dockPose().InvertedHomogeneousTransform();
    auto tip=[&](bool left) -> D::Tip {
        auto t=engine->hands.indexTip(left,!dock.sliding() && !audition && !(introPage==IntroPage::Lesson?lessonPaused:leap->paused));
        if(t) t=panel.local(inverse.Transform(*t));
        return t;
    };
    const bool dragging=dock.sliding();
    const bool follow=introPage==IntroPage::Lesson?ghostLesson.phase()==ghost::Phase::Follow:moonPractice.enabled;
    const auto action=dock.tick(tip(true),tip(false),bool(audition),true,follow);
    if(action==D::None) return false;
    const int i=dockIndex(),n=dockCount();
    if(n<1 || i>=n) return false;
    const bool basic=introPage==IntroPage::Lesson;
    const int stride=basic || moonPractice.enabled?1:30;
    if(!dragging)engine->sound.button();
    if(action==D::Speed){
        (basic?lessonFine:leap->fineSpeed)=dock.percent()*.01f;
        if(!dock.held)log("Practice speed percent="+std::to_string(dock.percent()));
        return false;
    }
    if(!audition)(basic?lessonPaused:leap->paused)=true;
    if(action==D::Track) {
        // Only commit on lift: sweeping across a loop must not erase its markers.
        if(!dock.held){
            int dest=dock.selection(n);
            if(i!=dest || audition)seekDock(dest);
            log("Practice seek index="+std::to_string(dest));
        }
        return false;
    }
    log("Practice dock action="+std::to_string(action)+" index="+std::to_string(i));
    if(action==D::Mode){
        dock.flow=!dock.flow;
        dock.freestyle=true;
        if(basic) ghostLesson.seekPractice(i,ghost::Phase::Follow,true);
        else {
            moonPractice.seekPractice(*leap,i*(duet==2?2:1));
            if(dock.flow) leap->cursor=std::max(0.,leap->cursor-.45*PianoLeap::fps*leap->speed());
        }
        return false;
    }
    if(action==D::Errors) {
        int start=dock.drill(n);
        if(start>=0) seekDock(start);
        return false;
    }
    if(action==D::Previous || action==D::Next) {
        int dir=action==D::Previous?-1:1;
        int dest=i+dir*stride;
        if(!basic && captured()) {
            bool demo=!moonPractice.enabled;
            int section=session.phrase(i,demo);
            if(dir>0 && section+1==int(session.groups.size()))return false;
            dest=session.jump(i,demo,dir);
        }
        seekDock(dest);
    } else {
        int start=dock.mark(action,i);
        if(start>=0) seekDock(start);
    }
    return false;
}

void Piarno::renderDock() {
    using D=practice::Dock;
    int n=dockCount(),i=dockIndex();
    if(n<1 || i>=n) return;
    bool basic=introPage==IntroPage::Lesson;
    bool demo=!basic && !moonPractice.enabled;
    const int percent=int(std::lround(100*(basic?lessonSpeed():leap->speed())));
    const bool follow=!audition && (basic?ghostLesson.phase()==ghost::Phase::Follow:moonPractice.enabled);
    const int shown=dock.held==D::Track?dock.selection(n):i;
    float z=transport().edge.zoom;
    const auto board=dockPose()*scale({z,z,z});
    const vec3 rot=transport().pose.rotation;
    const color white{243,249,255,255},mint{117,248,226,255};
    auto label=[&](std::string text,float x,float y,float size,color c) {
        engine->renderText(text,board.Transform({x*.001f,y*.001f,.009f}),vec3{size,size,size}*z,rot,c,true);
    };
    auto point=[&](int index) {
        if(!demo) return std::to_string(index+1);
        const int t=int(index*10/PianoLeap::fps);
        return std::to_string(t/600)+":"+(t/10%60<10?"0":"")+std::to_string(t/10%60)+"."+std::to_string(t%10);
    };
    if(tools.grid || (!audition && basic && ghostLesson.pulse()))return;
    drawing.clear();
    engine->hands.contact.set(board,.243f,.066f,.005f);
    transport().dockVisible=true;
    drawing.slate(486,132,25);
    auto slider=[&](int id,float y,float cursor,scoreview::Ink ink){
        drawing.z=1;
        drawing.card(0,y,2*D::rail,6,3,{62,91,125,255});
        drawing.z=2;
        if(cursor>-D::rail)drawing.card((cursor-D::rail)/2,y,D::rail+cursor,6,3,ink);
        if(id==D::Track){
            drawing.z=3;
            if(dock.a>=0){
                float a=D::pos(dock.a,n),b=dock.looping()?D::pos(dock.b,n):a;
                if(b>a)drawing.card((a+b)/2,y,b-a,7,3,scoreview::gold);
                for(float x:{a,b})drawing.box(x,y,4,22,scoreview::gold);
            }
            if(follow)for(int err:dock.marks())drawing.box(D::pos(err,n),y+10,2,6,{255,126,100,255});
        }else for(int tick:{25,50,75,100})drawing.box(D::pos(tick-20,81),y-9,1.6f,5,ink);
        const float radius=dock.hover==id?12:9;
        drawing.z=4;
        drawing.oval(cursor,y,radius,radius,scoreview::paper);
        drawing.z=5;
        drawing.oval(cursor,y,4,4,ink);
    };
    slider(D::Speed,D::speedY,D::pos(percent-20,81),scoreview::mint);
    slider(D::Track,D::progressY,D::pos(shown,n),scoreview::sky);
    auto visible=[&](int j){return !audition && (follow || j>=D::Previous);};
    for(int j=D::Mode;j<=D::Next;++j)if(visible(j)){
        bool selected=(j==D::Start && dock.a>=0) || (j==D::End && dock.looping()) || j==D::Mode;
        drawing.card(D::column(j),D::buttonsY,dock.held==j?56:62,37,13,
            dock.hover==j?scoreview::Ink{49,135,167,255}:selected?scoreview::Ink{13,119,116,255}:
            j==D::Errors && !dock.marks().empty()?scoreview::Ink{147,65,75,255}:scoreview::Ink{44,70,101,246});
    }
    if(dock.owner>=0){
        drawing.z=12;
        drawing.oval(dock.x,dock.y,5,5,{255,218,129,255});
    }
    drawGlass(board);
    label("速度",-201,D::speedY,.016f,mint);
    label(std::to_string(percent)+"%",201,D::speedY+(basic?0:8),.016f,mint);
    if(!basic)label((recitalScore.bars.empty()?"约 ":"")+std::to_string(leap->bpm(recitalScore.bpm()))+" BPM",201,D::speedY-9,.011f,white);
    label(dock.held==D::Track?"定位中":"进度",-201,D::progressY,.016f,white);
    label(point(shown)+" / "+point(n-1),201,D::progressY,demo?.009f:.012f,white);
    if(audition){
        label(audition->ended?"示范结束    返回跟练":"拖动进度回看    返回跟练接着弹",0,D::buttonsY,.015f,white);
        return;
    }
    if(!follow)label("示范",-166,D::buttonsY,.015f,mint);
    const bool phrases=!basic && captured();
    const std::string names[]={dock.flow?"连续":"严格",dock.looping()?"下一错段":"练错段",
        phrases?"回句":demo?"-0.5s":"上一个",dock.a>=0?"A "+point(dock.a):"A 起点",
        dock.looping()?"B "+point(dock.b):"B 终点","清除",phrases?"下句":demo?"+0.5s":"下一个"};
    for(int j=D::Mode;j<=D::Next;++j)if(visible(j)){
        label(names[j-D::Mode],D::column(j),D::buttonsY,demo || j==D::Errors?.012f:.014f,
            j==D::Errors && dock.marks().empty()?color{129,152,173,255}:white);
    }

}

void Piarno::renderLeap() {
    if (!recitalReady()) {
        renderPanel("幽灵手示范",{"需要重新对齐琴键"},"A 对齐    B 返回首页");
        return;
    }
    mat4 model=translate(pianoScene.pos)*rotate(pianoScene.rot)*scale(pianoScene.scl);
    auto& faces=*engine->getGeometry(Mesh::keyFaces);
    const bool follow=moonPractice.enabled;
    const int opacity=keyboardAligned?keyFillAlpha[keyVisibility]:172;
    const auto& blend=engine->hands.blend;
    faces.updateColors({209,223,236,color_t(follow?blend.mix(std::min(90,opacity),opacity):opacity)});
    faces.render(model);
    for(int k=0;k<numKeys;++k) if(isBlack(k) && (recall || leap->gap() || !leap->frames[leap->index()].keys[k+offset])) lightKey(model,k,{8,16,31,color_t(follow?blend.mix(112,235):235)});
    const auto& frame=leap->frames[leap->index()];
    // A thin front marker identifies middle C without painting over the fingers.
    if(!follow) {
        const auto& c=pianoKeys[middleC-offset];
        engine->renderText("C4",c.globalPos(vec3{c.pos.x,.002f,heightWhite/2+.011f}),
                           {.012f,.014f,.012f},pianoScene.rot+vec3{-.9f,0,0},{181,235,255,245});
    }
    const bool waiting=follow && !dock.flow && moonPractice.waiting(leap->cursor);
    const auto missing=moonPractice.missing();
    const auto group=moonPractice.target();
    if (!leap->gap()) for(int k=0;k<numKeys;++k) {
        if(follow) {
            using Light=MoonPractice::Light;
            const auto light=moonPractice.light(k+offset);
            if(light!=Light::None && !(waiting && missing[k+offset])) {
                const bool error=light==Light::Wrong;
                const color tint=error?color{255,42,36,255}:light==Light::Correct?
                    color{42,244,105,255}:light==Light::Partial?color{255,188,53,235}:color{177,192,255,255};
                lightKey(model,k,tint);
                const auto& key=pianoKeys[k];
                const bool black=isBlack(k);
                const float z=black?-heightWhite/2+heightBlack-.010f:heightWhite/2-.012f;
                engine->renderText(error?"X":light==Light::Correct?"+":light==Light::Partial?"-":"...",
                    key.globalPos(vec3{key.pos.x,black?.014f:.009f,z}),
                    {.016f,.017f,.016f},pianoScene.rot+vec3{-.96f,0,0},
                    error?color{255,255,255,255}:color{8,38,41,255});
                continue;
            }
        }
        if (recall || !frame.keys[k+offset]) continue;
        if(waiting && !missing[k+offset]) {
            lightKey(model,k,group[k+offset]?color{66,244,141,255}:color{117,137,166,112});
            continue;
        }
        const auto& key=pianoKeys[k];
        const int f=frame.finger[k+offset]-1;
        if(f<0) { lightKey(model,k,{255,211,111,255}); continue; }
        const color accent=f<5?color{249,39,126,204}:color{8,145,255,204};
        lightKey(model,k,accent);
        engine->renderText(std::to_string(f%5+1),key.globalPos(vec3{key.pos.x,.020f,-heightWhite/2+.023f}),
                           {.017f,.019f,.017f},pianoScene.rot+vec3{-.74f,0,0},accent);
    }
    std::string speed=(recitalScore.bars.empty()?"约 ":"")+std::to_string(leap->bpm(recitalScore.bpm()))+" BPM";
    if(captured()) {
        int phrase=session.phrase(leap->index(),true);
        speed=std::to_string(phrase+1)+"/"+std::to_string(session.groups.size())+" 句   "+speed;
    }
    const char* phraseGoal=captured() && session.phrase(leap->index(),true)%2?
        "接下一句    看准起音和换指":duet>=0?duetGoal():"";
    if(follow) {
        const std::string progress=std::to_string(moonPractice.completed())+" / "+std::to_string(moonPractice.count());
        const std::string course=duet>=0?std::string(duetTitle()):std::string(currentWork().title)+"    "+MoonParts::name(part);
        std::string heading=course+(dock.flow?" 连续    ":" 跟弹    ")+progress+"    "+speed;
        std::string hint="看圆点准备    金线连在一起的音同时按    A 暂停    B 返回";
        if(duet>=0) hint=std::string(phraseGoal)+"    A 暂停    B 返回";
        if(moonPractice.done()) {
            const auto& stats=moonPractice.review;
            int step=captured() && !recall && stats.clean*5<stats.groups*4?recorded::bridge(recordedRow()):-1;
            const std::string advice=step>=0?"建议先练第 "+std::to_string(step+1)+" 课    "+recorded::list[step].title:"";
            renderPanel(course+(recall?" 独立弹  ":"    ")+(dock.segment?"分段完成":stats.score()),{
                "首次通过 "+std::to_string(stats.clean)+" / "+std::to_string(stats.groups)+" 组",
                "错键 "+std::to_string(stats.wrong)+(dock.flow?" 次    和弦偏差 ":" 次    和弦重试 ")+std::to_string(stats.chords)+" 次",
                dock.flow?"漏音 "+std::to_string(moonPractice.omissions)+"    错段 "+std::to_string(dock.errors.size()):
                duet==2?"左手提前松开 "+std::to_string(moonPractice.earlyLifts)+" 次":stats.wrong?"常错音    "+stats.frequent():"没有错键",
                dock.freestyle?"本轮仅供练习    不更新正式成绩":dock.segment?"分段练习不计入正式成绩":step>=0?advice:captured()?(recall?
                    (stats.clean*5>=stats.groups*4?"独立弹达标    再听一遍是否均匀":"先跟弹一次 再试独立弹"):
                    "试试独立弹    收起示范和音符提示"):"按首次通过的组数评分，不评指法与节奏"},
                duet<0?"A 再练一次    B 返回首页":nextLessonRow()<0?"分级课程最后一课":"下一课    "+courseTitle(nextLessonRow()));
            return;
        } else if(leap->paused) hint="暂停    点严格或连续切换模式    错段可循环";
        else if(!online) hint="未连接 MIDI，请检查钢琴和电脑转发";
        else if(dock.flow) hint="连续演奏    错段 "+std::to_string(dock.errors.size())+"    点连续切换模式";
        else if(waiting) {
            hint=moonPractice.retryChord()?"松开后一起重弹":
                group.count()>1?"同时按下":"请弹";
            if(duet==0 && moonPractice.wrong<0) hint=group[48] || group[50] || group[52]?"左手先弹":"右手接上";
            if(duet==2 && group.count()==1) hint="左手按住    右手弹";
            if(duet==2 && group.count()==2 && moonPractice.earlyLifts && !moonPractice.retryChord())
                hint="左手保持    双手一起弹";
            constexpr const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
            const auto chord=scoreview::triad(group);
            if(!chord.empty() && !moonPractice.retryChord()) hint=chord+"   "+hint;
            if(moonPractice.wrong>=0) {
                const int n=moonPractice.wrong;
                hint=std::string("弹了 ")+names[n%12]+std::to_string(n/12-1)+"   请改弹";
                if(captured() && missing.count()==1){
                    for(int k=28;k<=100;k++) if(missing[k] && k!=n)
                        hint=std::string("弹了 ")+names[n%12]+std::to_string(n/12-1)+(k<n?"   向左找":"   向右找");
                }
            }
            for(int k=28;k<=100;++k) if(missing[k]) {
                const int f=frame.finger[k];
                hint+="   ";
                if(f && captured() && group.count()==1){
                    constexpr const char* digit[]={"拇指","食指","中指","无名指","小指"};
                    hint+=std::string(f<=5?"左手":"右手")+digit[(f-1)%5]+" ";
                } else if(f) hint+=std::string(f<=5?"左":"右")+std::to_string((f-1)%5+1)+" ";
                hint+=std::string(names[k%12])+std::to_string(k/12-1);
            }
        }
        if(recall) {
            renderPanel(course+"    独立弹    "+progress,{
                !online?"未连接 MIDI":leap->paused?"已暂停":moonPractice.retryChord()?"松开后一起重弹":
                moonPractice.wrong>=0?"再听一听    重新试这个音组":waiting?"凭记忆弹这一组":"准备下一组"},
                "A 暂停或继续    B 返回首页");
            return;
        }
        renderScore(recitalScore,leap->cursor/PianoLeap::fps,heading,hint,true,
                    moonPractice.wrong>=0?color{255,190,108,255}:color{135,242,220,255});
        return;
    }
    const std::string title=(duetWatch || (audition && duet>=0))?std::string(duetTitle())+(captured()?"    真人慢放":"    动作适配示范"):
        leap==&studyClip?std::string("真人    ")+coordination::studies[menu.studyRow]:liveMoon()?std::string(currentWork().title)+(repertoire::simulated(menu.piece())?"    模拟指法":"    真人双手"):moonActive?"月光    模拟指法":"肖邦    真人双手";
    auto clock=[](int seconds) {
        return std::to_string(seconds/60)+(seconds%60<10?":0":":")+std::to_string(seconds%60);
    };
    const double now=std::min(recitalScore.length,leap->cursor/PianoLeap::fps);
    const std::string time=clock(int(now))+" / "+clock(int(recitalScore.length+.5));
    const std::string play=leap->gap() && !duetWatch?"A 重播":leap->paused?"A 继续":"A 暂停";
    const std::string guide=duetWatch?(captured()?std::string(phraseGoal)+"    看完跟弹":"看完自动跟弹"):leap==&studyClip?coordination::look[menu.studyRow]:leap==&chopinClip && leap->jump()?"看左腕移动，再看手指落键":"粉色左手    青色右手";
    if(audition) {
        renderScore(recitalScore,now,title+"    示范    "+speed,"A 播放或暂停    B 返回跟练",true);
        return;
    }
    renderScore(recitalScore,now,title+"      "+time+"      "+speed,
                guide+"      "+play+"    右摇杆变速    B 返回");
}

handinput::FloatingBar::Action Piarno::updateBar(float dt,bool active) {
    using B=handinput::FloatingBar;
    const bool home=introPage==IntroPage::Home;
    const bool historyPage=home && menu.page==PianoMenu::Page::History;
    const bool align=!home && calibration!=Calibration::Off;
    const bool trim=align && (calibrationMethod==CalibrationMethod::Corners || calibration==Calibration::Preview);
    const bool lesson=introPage==IntroPage::Lesson;
    const bool performance=introPage==IntroPage::Leap;
    const bool done=(lesson && ghostLesson.phase()==ghost::Phase::Complete) ||
        (performance && moonPractice.enabled && moonPractice.done());
    const bool paused=lesson?lessonPaused:performance?leap->paused:isPaused;
    const bool fit=lesson && ghostLesson.fitting();
    if(!scene->headValid){tools.edge.release();tools.release();return B::None;}
    if(home && !historyPage) {
        if(tools.pose.valid && tools.pose.moved) window.adopt(tools.pose);
        if(tools.page)grip.zoom=tools.edge.zoom;
        tools={};leftTools={};
        return B::None;
    }
    if(!tools.page)tools.edge.zoom=grip.zoom;
    if(!tools.page && window.valid && window.moved) {
        tools.pose.adopt(window);
        tools.origin=window.center;
    }
    int page=historyPage?1:trim?2:align?3:helpOpen?4:done?5:lesson?6:performance?7:8;
    const bool grid=!audition && tools.page==page && tools.expanded && page>=6 && !fit;
    const bool layers=!audition && !grid && !recall && page>=6 && paused && !fit && ((lesson && !ghostLesson.pulse()) ||
        (performance && moonPractice.enabled));
    const bool detached=(page==6 || page==7) && !grid && !fit &&
        !(performance && (recall || !recitalReady()));
    const bool entering=detached && !tools.split && !tools.grid;
    const bool leaving=tools.split && !detached;
    if(leaving) {
        leftTools.release();leftTools.edge.release();
        if(!grid)leftTools={};
    }
    tools.setup(page,grid?.145f:trim?(trimExpanded?.172f:.123f):helpOpen?.244f:page<=5?.155f:
        detached?B::staffHandleY:(fit || (performance && (recall || !recitalReady())))?.155f:B::barY);
    tools.split=detached;
    auto& buttons=transport();
    if(detached) {
        leftTools.setup(page,B::barY);
        const float yaw=pianoScene.rot.y;
        const vec3 forward{-std::sin(yaw),0,-std::cos(yaw)};
        const vec3 right{-forward.z,0,forward.x};
        if(entering || !leftTools.pose.valid) {
            tools.place(scene->headPosition,right,forward,false);
            leftTools.place(scene->headPosition,right,forward,true);
        }
    }
    tools.grid=grid;tools.layers=layers;
    if(!layers)tools.clearLayer();
    if(grid) {
        buttons.add(B::Align,"重新对齐");
        buttons.add(B::Visibility,keyVisibilityName[keyVisibility]);
        if(page==8) {
            buttons.add(B::Ghost,ghostLesson.active()?"退出幽灵手":"幽灵手");
            buttons.add(B::Side,ghostLesson.active()?"换练习":"切换示范");
            buttons.add(B::Bones,engine->hands.demo.skeleton?"半透明手":"骨骼线");
            buttons.add(B::Help,"说明");buttons.add(B::Black,"黑键对齐");
            buttons.add(B::Flip,"翻转琴键");
            buttons.add(B::Wait,waitEnabled?"等弹对":"自由弹");
            buttons.add(B::PrevSong,"上一曲");buttons.add(B::NextSong,"下一曲");
            buttons.add(B::Rewind,"后退 5 秒");buttons.add(B::Forward,"前进 5 秒");
            buttons.add(B::Slow,"减速");buttons.add(B::Fast,"加速");
            buttons.add(B::ScrollDown,"瀑布慢");buttons.add(B::ScrollUp,"瀑布快");
            buttons.add(B::ResetTime,"回到开头");
        } else {
            buttons.add(B::Restart,"重新开始");
            if(performance && captured() && recorded::bridge(recordedRow())>=0)
                buttons.add(B::Bridge,"分步练");
            if(lesson && ghostLesson.phase()==ghost::Phase::Watch && !paused)buttons.add(B::Alternate,"跳过示范");
            if(performance && !moonPractice.enabled)buttons.add(B::Alternate,"变速");
            if(lesson || moonPractice.enabled)buttons.add(B::Staff,showStaff?"收起谱面":"展开谱面");
        }
        buttons.add(B::Close,"收起");
    } else if(historyPage) {
        if(history.rows().size()>1) {buttons.add(B::Older,"上一条");buttons.add(B::Newer,"下一条");}
        if(!history.rows().empty() && study::rowOf(lessons,history.rows()[menu.row].exercise)>=0)
            buttons.add(B::Play,"再练一次");
    } else if(align) {
        if(!trim) {
            buttons.add(B::Mark,"取点");
            buttons.add(B::Align,"两端对齐");
        } else if(calibration!=Calibration::Preview)buttons.add(B::Black,"黑键对齐");
    } else if(helpOpen) {
        buttons.add(B::Play,"微调");buttons.add(B::Staff,"白键对齐");buttons.add(B::Alternate,"三点测量");
    } else if(done) {
        if(!dock.errors.empty() && !recall)buttons.add(B::Drill,"练错段");
        if(lesson || duet>=0) buttons.add(B::NextLesson,nextLessonRow()<0?"课程表":"下一课");
        buttons.add(B::Play,captured()?"再跟弹":"再练一次");
        if(captured() && !dock.segment && !dock.freestyle) {
            const auto& result=moonPractice.review;
            if(!recall && result.clean*5<result.groups*4 && recorded::bridge(recordedRow())>=0)
                buttons.add(B::Bridge,"分步练");
            else buttons.add(B::Alternate,"独立弹");
        }
        if(lesson && dock.errors.empty() && !ghostLesson.pulse() && (!dock.segment || ghostLesson.drilling()) &&
           (ghostLesson.troubleSpot() || ghostLesson.drilling())) buttons.add(B::Alternate,"练错句");
    } else if(audition) {
        buttons.add(B::Play,audition->ended?"重播":paused?"继续":"暂停");
        buttons.add(B::Again,"从头看");
        buttons.add(B::Back,"返回跟练");
    } else if(fit) buttons.add(B::Play,"跳过");
    else {
        if(keyboardAligned && ((lesson && ghostLesson.phase()==ghost::Phase::Follow) ||
           (performance && moonPractice.enabled && picker.preview<0))) buttons.add(B::Listen,"看示范");
        buttons.add(B::Play,page==8 && ghostLesson.active()?"重播":performance && picker.preview>=0?"切换跟弹":performance && leap->gap()?"重播":paused?"继续":"暂停");
        if(lesson && !paused && ghostLesson.phase()==ghost::Phase::Watch) buttons.add(B::Alternate,"跳过示范");
        else if(lesson || (performance && moonPractice.enabled)) buttons.add(B::Staff,showStaff?"收起谱面":"展开谱面");
        buttons.add(B::More,"更多");
    }
    if(!audition && !trim && !grid)buttons.add(B::Back,performance && picker.preview>=0?"取消":"返回");
    auto& w=tools.pose;
    const auto eye=scene->headPosition;
    if(!w.valid) {
        w.update(eye,scene->headViewForward,true,false,{},0,0,dt);
        tools.origin=w.center;
    }
    if(!active || !w.valid || palm.open || !scene->originChanges.empty()) {
        tools.edge.release();tools.release();tools.clearLayer();
        leftTools.edge.release();leftTools.release();
        if(!scene->originChanges.empty()){tools={};leftTools={};}
        return B::None;
    }
    const auto inv=(translate(w.center)*rotate(w.rotation)).InvertedHomogeneousTransform();
    handinput::Point tips[2];
    float distances[2][2];
    engine->hands.pinchDistances(eye.y-.8f,distances);
    float pinch[2]={distances[0][0],distances[1][0]};
    handinput::Point world[2];
    for(int i=0;i<2;i++)if(auto p=engine->hands.indexTip(i==0,false)){
        world[i]=p;tips[i]=tools.local(inv.Transform(*p));
    }
    B::Action sideAction=B::None;
    if(detached && !tools.edge.mode && tools.held!=B::Move && !tools.layerHeld) {
        auto& side=leftTools.pose;
        const auto inverse=(translate(side.center)*rotate(side.rotation)).InvertedHomogeneousTransform();
        handinput::Point local[2];
        for(int i=0;i<2;i++)if(world[i])local[i]=leftTools.local(inverse.Transform(*world[i]));
        const auto direction=side.center-eye;
        if(leftTools.manipulate(world,local,pinch,eye,direction,dt,engine->hands.wristCenter()))
            return B::None;
        sideAction=leftTools.tick(local,pinch,dt);
        leftTools.movePanel(local,eye,direction,dt,rotate(side.rotation));
        if(sideAction==B::Move) log("Drag left controls");
    }
    const int before=tools.edge.mode;
    if((!detached || !buttons.near) && tools.manipulate(world,tips,pinch,eye,scene->headViewForward,dt,engine->hands.wristCenter())) {
        if(!before && tools.edge.mode)engine->sound.button();
        if(before!=tools.edge.mode)log("Panel grip page="+std::to_string(page)+" mode="+std::to_string(tools.edge.mode)+" zoom="+std::to_string(tools.edge.zoom));
        return B::None;
    }
    auto action=sideAction;
    if(!detached || !leftTools.near) {
        action=tools.tick(tips,pinch,dt);
        if(detached && action==B::Move)log("Drag music stand");
    }
    if(layers && !tools.near && !buttons.near && tools.quiet<=0 && buttons.quiet<=0) {
        const int prior=tools.layerHeld;
        const int hit=tools.touchLayer(tips,performance && duet<0);
        if(hit && !prior) {
            log("Panel setting="+std::to_string(hit));
            engine->sound.button();
        }
        if(hit>=1 && hit<=4) {
            auto& blend=engine->hands.blend;
            blend.selected=hit-1;
            auto& level=blend.channel(hit-1);
            if(tools.sx>=-212 && tools.sx<=24) {
                int value=std::clamp(int(std::round((tools.sx+200)*20/209))*5,hit==4?25:0,100);
                if(level.percent!=value){level.percent=value;level.dirty=true;}
            }
        } else if(hit==5) {
            (lesson?lessonFine:leap->fineSpeed)=.01f*std::clamp(20+int(std::round((tools.sx-144)*80/190)),20,100);
        } else if(hit>=10 && hit<=12) {
            constexpr int order[]={1,0,2};
            picker.preview=int(part)==order[hit-10]?-1:order[hit-10];
        } else if(hit==20)action=B::Play;
        else if(hit==21)action=B::Back;
        else if(hit==22)action=B::Staff;
    } else tools.clearLayer();
    tools.movePanel(tips,eye,detached?w.center-eye:scene->headViewForward,dt,rotate(w.rotation));
    if(action==B::More)tools.expanded=true;
    if(action==B::Close || action==B::Bridge || action==B::Black || action==B::Align || action==B::Restart || action==B::Help ||
       action==B::Ghost || action==B::Side || action==B::Alternate || action==B::Staff)tools.expanded=false;
    if(action!=B::None) {
        engine->sound.button();
        log("Panel page="+std::to_string(page)+" action="+std::to_string(action));
    }
    return action;
}

void Piarno::freeControl(handinput::FloatingBar::Action action) {
    using B=handinput::FloatingBar;
    if(action==B::Align) {alignOnly=false;startCalibration(CalibrationMethod::Corners);}
    if(action==B::Help){helpOpen=true;visibilityStickCentered=false;}
    if(action==B::Flip){pianoScene.rot.y=std::remainder(pianoScene.rot.y+float(M_PI),float(2*M_PI));keyboardAligned=false;}
    if(action==B::Wait){waitEnabled=!waitEnabled;if(waitEnabled)gate.seek(currentTime);}
    if(action==B::Bones)engine->hands.demo.skeleton=!engine->hands.demo.skeleton;
    if(action==B::Side && !ghostLesson.active()){
        isPaused=true;
        auto& demo=engine->hands.demo;
        demo.side=(demo.side+1)%3;demo.elapsed=0;
    }
    if(action==B::Slow || action==B::Fast)
        playbackSpeed.set(std::clamp(float(playbackSpeed.get())+(action==B::Slow?-.25f:.25f),.25f,2.f));
    if(action==B::ScrollDown || action==B::ScrollUp)
        scrollSpeed.set(std::clamp(float(scrollSpeed.get())+(action==B::ScrollDown?-.05f:.05f),.05f,2.f));
    if(action==B::Rewind || action==B::Forward || action==B::ResetTime) {
        currentTime=action==B::ResetTime?0:std::clamp(double(currentTime)+(action==B::Forward?5.:-5.),0.,double(timeline.maxVal));
        timeline.set(currentTime);gate.seek(currentTime);isPaused=true;
    }
    if((action==B::PrevSong || action==B::NextSong) && !songs.empty()){
        int index=int(std::round(songListScroll.get()))+(action==B::NextSong?1:-1);
        songListScroll.set((index+int(songs.size()))%int(songs.size()));
        loadMidi(size_t(std::round(songListScroll.get())));
        createTiles();currentTime=0;isPaused=true;gate.seek(0);
        timeline.maxVal=midi.getFileDurationInSeconds()+waitTimeBegin;timeline.set(0);
    }
}

void Piarno::renderBar(handinput::FloatingBar& bar) {
    using B=handinput::FloatingBar;
    if(!bar.page || !bar.pose.valid || palm.open)return;
    auto& w=bar.pose;
    float z=bar.edge.zoom;
    const float zoom=z;
    auto model=translate(w.center)*rotate(w.rotation)*
        translate({0,bar.y*zoom,0})*scale({z,z,z});
    const float drop=bar.grid?.027f*((bar.count+3)/4):0;
    if(bar.grid)
        engine->hands.contact.set(model*translate({0,-drop,0}),bar.half(),drop+.027f,.004f);
    else if(bar.layerNear)
        engine->hands.contact.set(translate(w.center)*rotate(w.rotation)*scale({zoom,zoom,zoom})*translate({0,B::layerY,0}),
                                  .39f*B::layerScale,.199f*B::layerScale,.004f);
    else if(bar.near || bar.held==B::Move || engine->hands.contact.width==0)
        engine->hands.contact.set(model,bar.half(),.027f,.008f-.0045f*bar.depth(bar.held));
    drawing.clear();
    drawing.slate(bar.half()*2000,54,18);
    if(bar.grid)drawing.card(0,-drop*1000-22,468,drop*2000+12,16,{13,34,59,248});
    // The bezel stays on the base while the keycap and label travel together.
    auto cap=[&](float x,float y,float width,B::Action id) {
        const float t=bar.depth(id);
        const bool lit=bar.hover==id || t>.16f;
        drawing.z=1;
        drawing.card(x,y-1,width+2,46,15,{6,19,36,248});
        drawing.z=2;
        drawing.card(x,y-1,width,42,13,{19,51,82,255});
        drawing.z=7-4.5f*t;
        const float cy=y+1.5f-2.5f*t;
        drawing.glass(x,cy,width,40,13,
            lit?scoreview::Ink{140,255,232,255}:scoreview::Ink{52,114,157,255},
            lit?scoreview::Ink{39,180,178,255}:scoreview::Ink{16,55,96,255},
            lit?scoreview::Ink{186,255,249,255}:scoreview::Ink{98,162,201,255},1.15f);
        drawing.z+=.24f;
        drawing.card(x,cy+17,width-28,1.2f,.6f,{208,245,255,135});
    };
    cap(bar.handle()*1000,0,98,B::Move);
    drawing.z=8-4.5f*bar.depth(B::Move);
    for(int y:{-4,4})drawing.card(bar.handle()*1000-28,y+1.5f-2.5f*bar.depth(B::Move),18,3,1,
        bar.hover==B::Move?scoreview::Ink{6,33,54,255}:scoreview::Ink{213,246,255,255});
    for(int i=0;i<bar.count;i++)
        cap(bar.button(i)*1000,(bar.buttonY(i)-bar.y)*1000,bar.grid?106:88,bar.ids[i]);
    if(!bar.edge.mode && bar.near && bar.held!=B::Move) {
        drawing.z=10;
        drawing.oval(bar.x*1000,(bar.v-bar.y)*1000,5,5,{255,246,176,255});
    }
    drawGlass(model);
    auto text=[&](float x,const char* name,B::Action id,float y=0) {
        float travel=bar.depth(id);
        engine->renderText(name,model.Transform({x,y+.0015f-.0025f*travel,.009f-.0045f*travel}),vec3{.015f,.015f,.015f}*z,w.rotation,
            bar.hover==id || travel>.16f?color{6,33,54,255}:color{238,249,255,255},true);
    };
    const auto handle=bar.edge.mode==3?std::to_string(int(std::round(zoom*100)))+"%":bar.split?"琴谱":"拖动";
    text(bar.handle()+.012f,handle.c_str(),B::Move);
    if(bar.grid && bar.page==8) {
        std::ostringstream status;
        status<<std::fixed<<std::setprecision(2)<<playbackSpeed.get()<<" 倍    "<<int(currentTime)<<" 秒";
        engine->renderText(status.str(),model.Transform({-.145f,0,.007f}),vec3{.014f,.014f,.014f}*z,w.rotation,{190,235,255,255},true);
        std::ostringstream speed;
        speed<<"瀑布速度 "<<std::fixed<<std::setprecision(2)<<scrollSpeed.get();
        engine->renderText(speed.str(),model.Transform({.145f,0,.007f}),vec3{.014f,.014f,.014f}*z,w.rotation,{190,235,255,255},true);
    }
    for(int i=0;i<bar.count;i++)text(bar.button(i),bar.labels[i],bar.ids[i],bar.buttonY(i)-bar.y);
}

void Piarno::render() {
    tools.region={};tools.dockVisible=false;leftTools.dockVisible=false;
    if(!tools.grid)renderContent();
    else {engine->hands.contact={};engine->hands.calibrating=false;}
    renderBar(tools);
    if(tools.split)renderBar(leftTools);
}

void Piarno::renderContent() {
    engine->hands.contact={};
    engine->hands.calibrating=calibration!=Calibration::Off;
    if (introPage == IntroPage::Home) {
        renderIntroHome();
        return;
    }
    if (calibration != Calibration::Off) {
        renderCalibration();
        return;
    }
    if (helpOpen) {
        renderHelp();
        return;
    }
    if(palm.open && (introPage==IntroPage::Lesson || introPage==IntroPage::Leap)) {
        renderPalm();
        return;
    }
    if (introPage==IntroPage::Leap) {
        renderLeap();
        if(!recall && recitalReady() && !leap->gap() && picker.preview<0 && (!moonPractice.enabled || !moonPractice.done())) renderDock();
        return;
    }
    if (ghostLesson.active()) {
        renderGhost();
        if(introPage==IntroPage::Lesson && keyboardAligned && !ghostLesson.fitting() &&
           ghostLesson.phase()!=ghost::Phase::Complete) renderDock();
        return;
    }
    const bool waiting=!isPaused && waitEnabled && gate.waiting(currentTime);
    std::string cue="请弹";
    if(waiting){
        int count=0;
        for(int i=0;i<128 && count<4;i++)if(gate.expected()[i]){
            cue+=" "+noteName(i);++count;
        }
    }
    auto& demo = engine->hands.demo;
    if(imported && placed && !fileScore.notes.empty()) {
        const std::string status=!online?"MIDI 未连接":isPaused?"已暂停    A 开始":waiting?cue:"播放中";
        const bool finished=isPaused && currentTime==0 && lastMidiReview.groups;
        const auto& stats=finished?lastMidiReview:gate.review;
        std::string review=finished?"上次练习  ":"练习进度  ";
        review+=std::to_string(stats.groups)+" / "+std::to_string(gate.count());
        if(waitEnabled) {
            review+="    "+stats.score()+"    错键 "+std::to_string(stats.wrong);
            if(stats.wrong) review+="    常错音 "+stats.frequent(2);
        }
        renderScore(fileScore,currentTime,"MIDI    "+status,review,false);
    } else {
        std::string connection=!online?"MIDI 未连接":isPaused?(wifi?"无线 MIDI 已连接":"USB MIDI 已连接"):waiting?cue:"MIDI 已连接";
        std::string readout = imported ? "练习进度 " + std::to_string(gate.completed()) + " / "
            + std::to_string(gate.count()) : "P-121   73 键";
        const auto down = gate.pressed();
        if (online && down.any()) {
            readout = "按下";
            int shown = 0;
            for (int note = 0; note < 128 && shown < 5; ++note) {
                if (!down[note]) continue;
                readout += " " + noteName(note);
                ++shown;
            }
        }
        if(online && feedback>0 && lastKey>=0)
            readout="刚才弹了 "+noteName(lastKey);
        const std::string hint = demo.side ?
            std::string(demo.side==1 ? "右手示范" : "左手示范") +
                (demo.finger ? std::string("   ") + fingerName(demo.finger) : "   休息") +
                (demo.side==1 ? "   左 Y 切左手" : "   左 Y 关闭示范") :
            (isPaused ? "短按左 Y 示范" : "暂停后可看指法示范");
        renderPanel(connection,{readout,hint+(demo.skeleton?"    长按左 Y 显示半透明手":"    长按左 Y 显示骨骼线")},
                    "A 播放或暂停    B 返回首页    按下右摇杆查看说明",
                    online?color{80,255,190,255}:color{255,170,70,255},
                    feedback>0?(lastWrong?color{255,115,100,255}:color{90,255,175,255}):color{215,230,255,255});
    }
    pianoScene.render();
    if (placed)
        renderKeyboardOverlay(translate(pianoScene.pos) * rotate(pianoScene.rot) * scale(pianoScene.scl),
            engine->isButtonPressed(IO::rightTrigger) && engine->isButtonPressed(IO::leftTrigger), false);
    if (demoKey>=0) {
        auto& key = pianoKeys[demoKey];
        engine->renderText(std::to_string(demo.finger),
            key.globalPos({vec3{key.pos.x,.025f,-.083f}}),
            vec3{.018f,.022f,.018f},pianoScene.rot+vec3{-.55f,0,0},fingerColor(demo.finger));
    }

    if(imported) return;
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

void Piarno::buildKeyboardOverlay() {
    std::vector<vertex_t> strokes, faces;
    std::vector<index_t> strokeIndices, faceIndices;
    const auto quad = [](auto& vertices, auto& indices, float left, float right,
                         float back, float front, float y) {
        const auto i = static_cast<index_t>(vertices.size() / 3);
        vertices.insert(vertices.end(), {left, y, back, right, y, back, left, y, front, right, y, front});
        indices.insert(indices.end(), {i, index_t(i + 1), index_t(i + 2), index_t(i + 2), index_t(i + 1), index_t(i + 3)});
    };
    constexpr float halfLine = .0011f;
    constexpr float front = heightWhite / 2, back = -front;
    const float left = pianoKeys.front().pos.x - widthWhite / 2;
    const float right = pianoKeys.back().pos.x + widthWhite / 2;
    constexpr float surface = .0019f;
    quad(strokes, strokeIndices, left, right, front - .003f, front, surface);
    quad(strokes, strokeIndices, left, right, back, back + .003f, surface);
    for (int k = 0; k < numKeys; ++k) {
        const auto& key = pianoKeys[k];
        if (isBlack(k)) {
            const float l = key.pos.x - key.scl.x / 2, r = key.pos.x + key.scl.x / 2;
            const float edge = key.pos.z + key.scl.y / 2;
            const float y = blackHover + surface;
            quad(strokes, strokeIndices, l, l + halfLine, back, edge, y);
            quad(strokes, strokeIndices, r - halfLine, r, back, edge, y);
            quad(strokes, strokeIndices, l, r, edge - halfLine * 2, edge, y);
        } else {
            const float edge = key.pos.x - widthWhite / 2;
            quad(strokes, strokeIndices, edge - halfLine, edge + halfLine, k == 0 ? back : .019f, front, surface);
            quad(faces, faceIndices, key.pos.x - key.scl.x / 2, key.pos.x + key.scl.x / 2,
                back, front, 0);
        }
    }
    quad(strokes, strokeIndices, right - halfLine, right + halfLine, back, front, surface);
    auto& lineMesh = *engine->getGeometry(Mesh::keyGuides);
    auto& faceMesh = *engine->getGeometry(Mesh::keyFaces);
    lineMesh.updateVertices(strokes);
    lineMesh.updateIndices(strokeIndices);
    faceMesh.updateVertices(faces);
    faceMesh.updateIndices(faceIndices);
}

void Piarno::renderKeyboardOverlay(const mat4& model, bool calibrationView, bool drawFaces) {
    if (drawFaces && keyFillAlpha[keyVisibility]) {
        auto& faces = *engine->getGeometry(Mesh::keyFaces);
        faces.updateColors({104, 174, 208, static_cast<color_t>(keyFillAlpha[keyVisibility])});
        faces.render(model);
    }
    auto& lines = *engine->getGeometry(Mesh::keyGuides);
    lines.updateColors(calibrationView?std::vector<color_t>{88,224,255,255}:std::vector<color_t>{192,222,247,keyLineAlpha[keyVisibility]});
    lines.render(model);
}

void Piarno::importTiles(const std::vector<int>& data) {
    for(auto& t:allTiles) pianoScene.detach(&t.tile);
    allTiles.clear();
    allTiles.resize(data.size()/4);
    lastMidiReview={}; gate.clear(); imported=true; importEnd=0;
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
    fileScore.clear();
    for(const auto& t:allTiles) fileScore.add(t.startTime,t.endTime,t.key+offset,2);
    fileScore.estimate();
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
            rgb = FingerDemo::fingerTint(engine->hands.demo.finger);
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
        const int restingAlpha = isBlack(k) ? keyFillAlpha[keyVisibility] * 2 / 3 : keyFillAlpha[keyVisibility];
        const bool highlighted = target || k == demoKey || playedNow || pressed[note];
        const auto alpha = highlighted ? 242 : color_t(restingAlpha + (228 - restingAlpha) * std::clamp(h, 0.f, 1.f));
        c.setAll(A, alpha);
        pianoKeys[k].show = alpha > 0;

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
