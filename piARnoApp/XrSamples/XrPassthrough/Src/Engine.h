//
// Created by JW on 25/06/2022.
//

#pragma once

#include <array>
#include <memory>
#include <android/asset_manager.h>
#include <string>

#include "Global.h"
#include "XrPassthroughGl.h"
#include "Piarno.h"
#include "DemoSound.h"
#include "HandTracking.h"
#include "UiFont.h"

//DEBUG LOGGING
#include "android/log.h"
#define LOGE(...) __android_log_print(ANDROID_LOG_ERROR, "PIARNO", __VA_ARGS__)
void log(std::string s);


enum class Mesh : size_t {
    axes,
    cube,
    rect,
    rectGradient,
    wireframe,
    teapot,
    handSurface,
    scorePanel,
    keyGuides,
    keyFaces,
    menuPanel,
    NUM
};

enum class IO : size_t {
    leftTrigger,
    rightTrigger,
    leftSqueeze,
    rightSqueeze,
    xButton,
    yButton,
    aButton,
    bButton,
    NUM
};

//a layer that abstracts away a lot of the confusing OpenXR implementation details
//use this class to communicate with the rest of the openxr stuffs
class Engine {

public:
    /// API calls for higher level stuff (piARno)

    // General
    uint64_t getFrame();

    // Input
    const std::vector<Rigid>& getControllers();
    bool isButtonPressed(IO button);
    float getRightTriggerHoldLevel();

    // Render related
    Geometry* getGeometry(Mesh mesh);
    void renderText(const std::string &text, vec3 pos, vec3 scl, vec3 rot, const color &col, bool centered = true);

    /**************** YOU ARE NOW ENTERING LOW LEVEL ****************/

    //API calls for lower level stuff (OpenXR and OpenGL)
    using Asset=std::unique_ptr<AAsset,decltype(&AAsset_close)>;
    Asset chopinAsset{nullptr,&AAsset_close}, moonAsset{nullptr,&AAsset_close}, studyAsset{nullptr,&AAsset_close};
    std::vector<Asset> repertoireAssets;
    HandTracking hands;
    DemoSound sound;
    Engine(Scene *scene, AAssetManager* assets, const char* dataPath);
    void shutdown();
    void update();
    void render();
    static std::vector<Geometry> loadGeometries();


protected:
    Scene *scene;
    Piarno piarno;
    std::vector<Rigid> controllers;

    uint64_t frame = 0;
    std::array<XrBool32*, (size_t) IO::NUM> buttonStates;

    UiFont uiFont;
};
