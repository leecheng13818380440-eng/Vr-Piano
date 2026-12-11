//
// Created by JW on 24/06/2022.
//
#pragma once

#include "Global.h"
#include "Object.h"
#include "midi/MidiFile.h"
#include <unordered_map>
#include <chrono>
#include "WaitGate.h"
#include "GhostLesson.h"
#include "Alignment.h"

const std::vector<std::string> songs = {
#ifdef PIARNO_INPUT_TEST
    "ONE KEY", "TWO KEYS"
#else
    "Canon",
    "2AM",
    "Sweden",
    "Twinkle",
    "Supermario",
    "Hit the Road Jack",
    "Gymnopedie No.2",
    "Fuer Elise",
    "Jacque",
    "Ode to Joy",
    "Heart n Soul 1",
    "Heart n Soul 2",
    "Coffin Dance",
    "Wet Hands",
    "Sweden  I Easy I",
    "Four Seasons Spring",
    "Four Seasons Winter",
    "Game of Thrones",
    "Minuet in F Major",
    "Beethoven 7th Symphony",
    "Fairy Tail",
    "River Flows in You",
    "Amelie Theme",
    "In the Name of Love",
    "Imagine",
    "The Winner Takes It All",
    "Somewhere over the Rainbow",
    "Paradise",
    "Let Her Go",
    "Take On Me",
    "Harry Potter"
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
    void init();

    //run once per frame after input/state update and before rendering
    void update();

    //run once per frame to render
    void render();

private:
    //internal helpers
    bool isBlack(int index);
    void buildPiano();
    void loadMidi(int index);
    void createTiles();
    void importTiles(const std::vector<int>& data);
    bool imported=false;
    double importEnd=0;
    int visibleCount=0;
    void updateTiles();
    float distFromTime(double time);
    void updateSongControls(const std::vector<Rigid>& controllers, bool aligning, bool playEdge);
    void beginGhost();
    void endGhost();
    void updateGhost(double now, double dt, bool ready, bool reset,
                     const std::vector<practice::Change>& changes);
    void renderGhost();
    bool updateCalibration(const Rigid& right, bool triggerEdge);
    void renderCalibration();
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
    ghost::Lesson ghostLesson;
    Object ghostPad;
    enum class Calibration { Off, Left, Right, Back };
    Calibration calibration = Calibration::Off;
    vec3 frontLeft{}, frontRight{};
    std::optional<vec3> calibrationCursor;
    Object calibrationMark;
    bool calibrationRetry = false;
    bool prevRightTrigger = false;
    bool keyboardAligned = false;
    bool isPaused = true;
    bool placed=false, prevA=false, prevB=false;
    bool centerArmed=false;
    double centerHeld=0;
    int lastKey=-1;
    double feedback=0;
    bool lastWrong=false;
    Button pauseButton, waitButton;
    practice::Gate gate;
    bool waitEnabled = true, online = false, wifi = false;
    std::chrono::steady_clock::time_point lastFrame{};
    Slider scrollSpeed{0.05, 0.2, 2}; //min default max of tile velocity, meters per second

    Object pianoOutline; //to help aligning
    Button toggleOutline;
};

