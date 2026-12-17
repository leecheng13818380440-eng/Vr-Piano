//
// Created by JW on 24/06/2022.
//
#pragma once

#include "Global.h"
#include "Object.h"
#include "midi/MidiFile.h"
#include <unordered_map>
#include <chrono>
#include <initializer_list>
#include "WaitGate.h"
#include "GhostLesson.h"
#include "LessonHistory.h"
#include "StudyPath.h"
#include "Duet.h"
#include "RecordedLessons.h"
#include "PianoLeap.h"
#include "MoonPractice.h"
#include "Repertoire.h"
#include "PerformanceScore.h"
#include "GlassMenu.h"
#include "PianoMenu.h"
#include "PracticeGesture.h"
#include "Alignment.h"
#include "AlignmentTouch.h"
#include "HandInput.h"
#include "FloatingBar.h"
#include "PracticeDock.h"
#include "PalmMenu.h"

const std::vector<std::string> songs = {
#ifdef PIARNO_INPUT_TEST
    "单键练习", "双键练习"
#else
    "卡农",
    "凌晨两点",
    "瑞典",
    "小星星",
    "超级马里奥",
    "Hit the Road Jack",
    "吉诺佩蒂第二号",
    "致爱丽丝",
    "Jacque",
    "欢乐颂",
    "Heart n Soul 1",
    "Heart n Soul 2",
    "抬棺舞",
    "湿手",
    "瑞典 简易版",
    "四季 春",
    "四季 冬",
    "权力的游戏",
    "F 大调小步舞曲",
    "贝多芬第七交响曲",
    "妖精的尾巴",
    "River Flows in You",
    "天使爱美丽 主题曲",
    "In the Name of Love",
    "Imagine",
    "The Winner Takes It All",
    "彩虹之上",
    "Paradise",
    "Let Her Go",
    "Take On Me",
    "哈利波特"
#endif
};

// Represents a falling tile of a note for song visualization
struct Tile {
    Object tile;
    int key; //key index of this tile
    double startTime; //timestamp of this note start
    double endTime; //timestamp of this note end
};

class Piarno {
public:
    void init(const char* dataPath);
    void openMoonProgress(const char* folder);
    bool loadLeap(const std::string& text) { return chopinClip.load(text); }
    bool loadStudy(const void* data,size_t bytes) {return studySource.loadStudy(data,bytes);}
    bool loadMoon(const void* data,size_t bytes) { return liveClip.loadMoon(data,bytes); }
    bool loadWork(int i,const void* data,size_t length) {
        return repertoire::decode(works[i],i,data,length);
    }
    bool loadStar(const std::string& bytes) { return ghostLesson.loadSong(bytes,ghost::Exercise::Star); }
    bool loadTigers(const std::string& bytes) { return ghostLesson.loadTigers(bytes); }
    bool loadScore(const std::string& text) { return ghostLesson.loadScore(text); }

    //run once per frame after input/state update and before rendering
    void update();

    //run once per frame to render
    void render();
    bool showTrackedHands() const { return introPage!=IntroPage::Home && !palm.open && !tools.near && !tools.layerNear && !(tools.split && leftTools.near) &&
            !(dock.owner>=0 && (introPage==IntroPage::Lesson?lessonPaused:introPage==IntroPage::Leap && leap->paused)); }

private:
    //internal helpers
    bool isBlack(int index);
    void buildPiano();
    void buildKeyboardOverlay();
    void loadMidi(int index);
    void createTiles();
    void importTiles(const std::vector<int>& data);
    bool imported=false;
    double importEnd=0;
    int visibleCount=0;
    void updateTiles();
    float distFromTime(double time);
    void updateSongControls(const std::vector<Rigid>& controllers, bool playEdge);
    void showIntroHome();
    void beginIntroLesson();
    void renderIntroHome();
    void beginGhost(ghost::Exercise exercise);
    void endGhost();
    void updateGhost(double now, double dt, bool ready, bool reset,
                     const std::vector<practice::Change>& changes);
    void renderGhost();
    enum class CalibrationMethod { Corners, BlackKeys, WhiteKeys, MeasureSize };
    void startCalibration(CalibrationMethod method);
    void startCalibration() {
        startCalibration(introPage==IntroPage::Align ? CalibrationMethod::Corners : CalibrationMethod::BlackKeys);
    }
    void updateCalibration(const Rigid& right, bool triggerEdge,bool mark=false);
    alignkeys::Anchor anchorFor(CalibrationMethod method) const;
    std::optional<alignkeys::Keyboard> previewAtFront(const vec3& edge) const;
    void saveDisplaySettings() const;
    void renderCalibration();
    void renderHelp();
    void renderPanel(const std::string& title, std::initializer_list<std::string> lines,
                     const std::string& footer,color heading={112,234,255,255},color firstLine={240,245,255,255});
    void renderKeyboardOverlay(const mat4& model, bool calibrationView, bool drawFaces);
    void placeDemoHand(const mat4& worldFromPiano);

    //piano overlay
    ObjectGroup pianoScene;
    std::vector<Object> pianoKeys;
    //int numKeys = 49, offset = 24+12;
    // Yamaha P-121: E1 through E7, 43 white keys.
    static constexpr int offset = 28, numKeys = 73;
    static_assert(offset + numKeys - 1 == 100);
    static_assert(60 - offset == 32); // middle C is physical key 33
    static constexpr float widthWhite = alignkeys::nominalPitch, heightWhite = alignkeys::nominalDepth;
    float widthBlack = 0.011f, heightBlack = 0.09f;
    float gap = 0.0012f, blackHover = 0.006f;

    //song visualization
    std::vector<Tile> allTiles; //tile objects and their start time in seconds
    std::vector<float> keyHighlight; //highlight value for each key for incoming/current key
    std::vector<color> tileColor {
        color{0, 228, 255, 255}, //cyan - track 0 white
        color{0, 188, 215, 255}, //darker cyan - track 0 black
        color{255, 134, 0, 255}, //orange - track 1
        color{215, 94, 0, 255}, //darker orange - track 1 black
        color{140, 0, 252, 255}, //violet - track 2
        color{100, 0, 212, 255}, //darker violet - track 2 black
        color{255, 254, 55, 255}, // yellow - track 3
        color{215, 214, 15, 255} // yellow - track 3 black
    };
    std::unordered_map<int, size_t> trackToIndex;
    float keyPressDepth = blackHover - 0.001;

    //playback & UI
    smf::MidiFile midi;
    double currentTime = 0, waitTimeBegin = 3;
    Slider playbackSpeed{0.25, 1, 2}; //min default max
    Slider timeline;
    Slider songListScroll;

    int demoKey = -1;
    PianoLeap studySource,studyClip,duetClip;
    recorded::Session session;
    int studies() const { return studySource.frames.empty()?0:3; }
    bool realShelf=true;
    bool catalogReady() const {return !works[5].frames.empty() && !works[6].frames.empty() && !works[7].frames.empty() && !works[8].frames.empty() && !works[9].frames.empty() && !studySource.frames.empty() && !liveClip.frames.empty() && !chopinClip.frames.empty();}
    bool realMenu() const {return realShelf && catalogReady();}
    int shelfSuggestion() const;
    int duet=-1;
    bool captured() const {return duet>=coordination::count;}
    int recordedRow() const {return duet-coordination::count;}
    const recorded::Lesson& recording() const {return recorded::list[recordedRow()];}
    const char* duetTitle() const {return captured()?recording().title:coordination::pieces[duet].title;}
    const char* duetGoal() const {return captured()?recording().goal:coordination::pieces[duet].goal;}
    bool duetWatch=false, recall=false;
    std::string duetPath;
    std::array<int,coordination::count+recorded::scoreCount> duetBest=[]{
        std::array<int,coordination::count+recorded::scoreCount> scores{};
        scores.fill(-1);
        return scores;
    }();
    int courseCount() const {return coordination::total(int(lessons.size()));}
    int nextLessonRow() const;
    std::string courseTitle(int row) const;
    void openCourse(int row);
    int suggestedCourse() const;
    void saveDuet();
    PianoLeap chopinClip, simulatedClip, liveClip, soloClip;
    PianoLeap* leap=&chopinClip;
    bool liveMoon() const { return leap==&liveClip || leap==&soloClip || (menu.piece() && leap==&works[menu.piece()]); }
    bool moonActive=false;
    bool wantLeap=false, alignOnly=false;
    MoonPractice moonPractice;
    std::string moonPath;
    PianoLeap works[repertoire::count];
    MoonParts checkpoints[repertoire::count];
    int totals[repertoire::count][3]{};
    MoonParts& progressForWork() {return checkpoints[menu.piece()];}
    PianoLeap& performanceClip() {return menu.piece()?works[menu.piece()]:liveClip;}
    const repertoire::Work& currentWork() const {return repertoire::list[menu.piece()];}
    MoonParts::Part part=MoonParts::Both;
    bool resumeMoon=false, pendingReview=false;
    std::array<practice::Dock,3> workErrors{};
    void saveMoonProgress();
    int extraSongs() const {return menu.works.empty()?0:checkpoints[menu.piece()].rows();}
    void renderLeap();
    practice::Dock dock;
    struct Audition {
        practice::Dock savedDock;
        std::optional<ghost::Lesson> lesson;
        double cursor=0;
        int rate=0;
        float fineSpeed=0;
        bool paused=false, independent=false, ended=false;
    };
    std::optional<Audition> audition;
    void startAudition();
    void finishAudition();
    practice::PalmMenu palm;
    void renderPalm();
    practice::PalmMenu::Action updatePalm(bool active,bool midi,double dt);
    int dockCount() const;
    int dockIndex() const;
    void seekDock(int index);
    void renderDock();
    mat4 dockPose() const;
    bool touchDock();
    scoreview::Timeline recitalScore, lessonScore, fileScore;
    scoreview::Drawing drawing;
    scoreview::MenuCache menuCache;
    void drawGlass(const mat4& model);
    void renderScore(const scoreview::Timeline& music, double now, const std::string& heading,
                     const std::string& footer, bool waterfall=true, color footerColor={135,242,220,255});
    void lightKey(mat4& model,int k,color tint);
    enum class IntroPage { Home, Align, Lesson, Free, Leap };
    IntroPage introPage = IntroPage::Home;
    ghost::Exercise introExercise = ghost::Exercise::ThreeFingers;
    ghost::Exercise freeExercise = ghost::Exercise::FiveFingers;
    ghost::Lesson ghostLesson;
    ghost::History history;
    bool refit=false, justFitted=false;
    practice::Gestures gestures;
    bool lessonPaused=false;
    int lessonRate=2;
    float lessonFine=0;
    float lessonSpeed() const {return lessonFine>0?lessonFine:lessonRate==0?.25f:lessonRate==1?.5f:1.f;}
    void cycleLessonSpeed(){lessonFine=0;lessonRate=(lessonRate+1)%3;}
    study::Notebook notebook;
    int pendingSpot=-1;
    int librarySize() const {return realMenu()?recorded::count:courseCount()+(notebook.pending(lessons,ghostLesson)>=0?1:0);}
    practice::Review lessonReview, lastMidiReview;
    PianoMenu menu;
    HandPicker picker;
    std::vector<ghost::Exercise> lessons;
    Object ghostPad;
    enum class Calibration { Off, Left, Right, Back, Preview, FirstFront, AlongFront };
    Calibration calibration = Calibration::Off;
    CalibrationMethod calibrationMethod = CalibrationMethod::BlackKeys;
    CalibrationMethod placementMethod = CalibrationMethod::WhiteKeys;
    alignkeys::Keyboard preview{};
    vec3 frontAnchor{}, frontRight{};
    alignkeys::CornerFilter cornerFilter;
    alignkeys::Trim cornerTrim;
    handinput::Window trimWindow;
    handinput::FloatingBar tools,homeTools,palmTools,leftTools;
    handinput::FloatingBar& transport() {return tools.split?leftTools:tools;}
    handinput::FloatingBar::Action updateBar(float dt,bool active);
    void renderBar(handinput::FloatingBar& bar);
    void freeControl(handinput::FloatingBar::Action action);
    void renderContent();
    trimui::PanelTouch trimTouch;
    alignkeys::Keyboard trimStart{};
    bool trimExpanded=false,trimReady=false;
    void renderTrimPanel(const std::string& title,std::initializer_list<std::string> lines);
    handinput::Window window=handinput::Window::menu();
    handinput::Pointer pointer;
    handinput::Grip grip;
    handinput::Scroll scroll;
    float menuScale() const {return handinput::Pointer::size(window.distance)*grip.zoom;}
    handinput::Tap tap;
    bool fingerAnchor=false, dwellMode=false, handGuide=false;
    void updateHandAlignment(double dt,bool reset,const std::vector<practice::Change>& changes);
    bool cornerStable=false;
    unsigned checkedZones=0;
    void checkCornerKey(int midi);
    std::optional<vec3> calibrationCursor;
    Object calibrationMark;
    std::string calibrationError;
    bool helpOpen = false;
    bool savedSize = false;
    bool showStaff = true;
    int keyVisibility = 2;
    std::string settingsPath;
    bool strictPractice=false;
    bool prevRightTrigger = false, prevMenu = false, prevY = false;
    bool calibrationTriggerArmed = false;
    bool visibilityStickCentered = false;
    bool keyboardAligned = false;
    bool recitalReady() const {return placed && keyboardAligned;}
    bool isPaused = true;
    bool placed=false, prevA=false, prevB=false;
    bool xArmed=false;
    double xHeld=0;
    int lastKey=-1;
    double feedback=0;
    bool lastWrong=false;
    Button pauseButton, waitButton;
    practice::Gate gate;
    bool waitEnabled = true, online = false, wifi = false;
    std::chrono::steady_clock::time_point lastFrame{};
    Slider scrollSpeed{0.05, 0.2, 2}; //min default max of tile velocity, meters per second

    Button toggleOutline;
};

