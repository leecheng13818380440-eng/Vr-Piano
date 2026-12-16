//
// Created by JW on 25/06/2022.
//

#include "Engine.h"
#include <vector>
#include <memory>
#include <android/asset_manager.h>
#include <openxr/openxr.h>
#include <string>

Scene* global::scene = nullptr;
Engine* global::engine = nullptr;
Piarno* global::piarno = nullptr;

void log(std::string s) {
    LOGE("%s", s.c_str());
}


Engine::Engine(Scene *scene, AAssetManager* assets, const char* dataPath) : scene(scene) {
    global::scene = scene;
    global::engine = this;
    global::piarno = &piarno;

#define register_io(button) buttonStates[(size_t) IO::button] = &scene-> button##Pressed;
    register_io(leftTrigger);
    register_io(rightTrigger);
    register_io(leftSqueeze);
    register_io(rightSqueeze);
    register_io(xButton);
    register_io(yButton);
    register_io(aButton);
    register_io(bButton);

    for(int i = 0; i < 2; i++) {
        auto &c = scene->trackedController[i*2];
        Rigid r{getGeometry(Mesh::cube)};
        r.pos = c.pose.Translation;
        r.rot = vec3{c.pose.Rotation.x, c.pose.Rotation.y, c.pose.Rotation.z};
        r.scl = vec3{0.01f, 0.01f, 0.01f};
        r.col = color{255, 255, 255, 255};
        r.radius = 0.03;
        controllers.push_back(std::move(r));
    }

    if (uiFont.load(assets))
        __android_log_print(ANDROID_LOG_INFO, "PiarnoUi", "Chinese font atlas ready");
    else
        log("Unable to load Chinese UI font atlas");
    std::unique_ptr<AAsset, decltype(&AAsset_close)> lesson{
        AAssetManager_open(assets, "footsteps.lesson", AASSET_MODE_BUFFER), &AAsset_close};
    const auto* bytes = lesson ? static_cast<const char*>(AAsset_getBuffer(lesson.get())) : nullptr;
    const bool loaded = bytes && piarno.loadScore(std::string(bytes, AAsset_getLength(lesson.get())));
    log(loaded ? "Footsteps lesson ready" : "Footsteps unavailable, keeping warm-ups");
    std::unique_ptr<AAsset, decltype(&AAsset_close)> clip{
        AAssetManager_open(assets, "chopin.leap", AASSET_MODE_BUFFER), &AAsset_close};
    const auto* data = clip ? static_cast<const char*>(AAsset_getBuffer(clip.get())) : nullptr;
    log(data && piarno.loadLeap(std::string(data,AAsset_getLength(clip.get()))) ?
        "Chopin leap ready" : "Chopin leap unavailable");
    std::unique_ptr<AAsset, decltype(&AAsset_close)> song{
        AAssetManager_open(assets, "tigers.mid", AASSET_MODE_BUFFER), &AAsset_close};
    const auto* tune=song ? static_cast<const char*>(AAsset_getBuffer(song.get())) : nullptr;
    log(tune && piarno.loadTigers(std::string(tune,AAsset_getLength(song.get()))) ?
        "Tigers MIDI planned" : "Tigers MIDI unavailable");
    std::unique_ptr<AAsset, decltype(&AAsset_close)> star{
        AAssetManager_open(assets, "star.mid", AASSET_MODE_BUFFER), &AAsset_close};
    const auto* melody=star ? static_cast<const char*>(AAsset_getBuffer(star.get())) : nullptr;
    log(melody && piarno.loadStar(std::string(melody,AAsset_getLength(star.get()))) ?
        "Star MIDI planned" : "Star MIDI unavailable");
    {
        chopinAsset.reset(AAssetManager_open(assets,"chopin.skin",AASSET_MODE_BUFFER));
        auto data=chopinAsset ? static_cast<const uint8_t*>(AAsset_getBuffer(chopinAsset.get())) : nullptr;
        size_t length=data ? AAsset_getLength(chopinAsset.get()) : 0;
        log(length>4 && !std::memcmp(data,"SKN1",4) && hands.skin.load(data+4,length-4) ?
            "Chopin surface ready" : "Chopin surface fallback");
        moonAsset.reset(AAssetManager_open(assets,"moon81.bin",AASSET_MODE_BUFFER));
        data=moonAsset ? static_cast<const uint8_t*>(AAsset_getBuffer(moonAsset.get())) : nullptr;
        length=data ? AAsset_getLength(moonAsset.get()) : 0;
        constexpr auto header=PianoLeap::moonHeader;
        log(length>header && hands.moonSkin.load(data+header,length-header,PianoLeap::moonFrames)
            && piarno.loadMoon(data,length) ? "Moon81 ready 16309 frames 1475 attacks" : "Moon81 unavailable");
    }
    {
        studyAsset.reset(AAssetManager_open(assets,"study105.bin",AASSET_MODE_BUFFER));
        auto data=studyAsset?static_cast<const uint8_t*>(AAsset_getBuffer(studyAsset.get())):nullptr;
        auto length=data?size_t(AAsset_getLength(studyAsset.get())):0;
        constexpr auto header=PianoLeap::studyHeader;
        log(length>header && hands.studySkin.load(data+header,length-header,PianoLeap::studyFrames)
            && piarno.loadStudy(data,length) ? "Study105 ready 951 frames 185 attacks" : "Study105 unavailable");
    }
    for(int i=1;i<repertoire::count;i++){
        if(i==repertoire::silenceIndex) continue;
        if(i==repertoire::weddingIndex){
            Asset song{AAssetManager_open(assets,"mariage.bin",AASSET_MODE_BUFFER),&AAsset_close};
            log(song && piarno.loadWork(i,AAsset_getBuffer(song.get()),AAsset_getLength(song.get()))
                ? "Mariage ready 1354 attacks" : "Mariage unavailable");
            continue;
        }
        auto name="piece"+std::to_string(repertoire::list[i].id)+".bin";
        Asset asset{AAssetManager_open(assets,name.c_str(),AASSET_MODE_BUFFER),&AAsset_close};
        auto data=asset?static_cast<const uint8_t*>(AAsset_getBuffer(asset.get())):nullptr;
        size_t length=data?AAsset_getLength(asset.get()):0, header=repertoire::header(i);
        if(length>header && hands.pieces[i-1].load(data+header,length-header,repertoire::samples(i))
           && piarno.loadWork(i,data,length)){
            repertoireAssets.push_back(std::move(asset));
            log(name+" ready");
        } else log(name+" unavailable");
    }
    sound.init(assets);
    piarno.init(dataPath);
}

uint64_t Engine::getFrame() {
    return frame;
}

const std::vector<Rigid>& Engine::getControllers() {
    return controllers;
}

bool Engine::isButtonPressed(IO button) {
    return *buttonStates[(size_t) button] == XR_TRUE;
}

float Engine::getRightTriggerHoldLevel() {
    return scene->rightTriggerHoldLevel;
}

Geometry *Engine::getGeometry(Mesh mesh) {
    return &scene->geometries[(size_t) mesh];
}

void Engine::renderText(const std::string& text, vec3 pos, vec3 scl, vec3 rot,
                        const color& col, bool centered) {
    uiFont.render(text, translate(pos) * rotate(rot) * scale(scl),
                  col.data.data(), centered, scene->sceneMatrices);
}

void Engine::shutdown() {
    sound.close();
    uiFont.destroy();
}

void Engine::update() {
    frame++;

    for(int i=0; i<controllers.size(); i++) {
        auto &c = scene->trackedController[i*2];
        controllers[i].show=c.active;
        if(c.active) {
            auto &r = controllers[i];
            r.pos = c.pose.Translation;
            r.rot = vec3{c.pose.Rotation.x, c.pose.Rotation.y, c.pose.Rotation.z};
        }
    }

    piarno.update();
}

void Engine::render() {
    piarno.render();
    if(piarno.showTrackedHands()) hands.render(*getGeometry(Mesh::cube), *getGeometry(Mesh::handSurface));
    else hands.menuHands(*getGeometry(Mesh::handSurface));

    //render controllers
    for(auto &c : controllers)
        c.render();


}

std::vector<Geometry> Engine::loadGeometries() {
    std::vector<Geometry> g((size_t) Mesh::NUM);
    g[(size_t) Mesh::handSurface].create(false);
    g[(size_t) Mesh::scorePanel].create(false);
    g[(size_t) Mesh::menuPanel].create(false);
    g[(size_t) Mesh::keyGuides].create(true);
    g[(size_t) Mesh::keyFaces].create(true);

    {
#include "models/axes.h"

        g[(size_t) Mesh::axes] = Geometry(vertices, colors, indices, GL_LINES);
    }

    {
#include "models/cube.h"

        g[(size_t) Mesh::cube] = Geometry(vertices, indices);
    }

    {
#include "models/rect.h"

        g[(size_t) Mesh::rect] = Geometry(vertices, indices);
    }

    {
#include "models/rect.h"

        g[(size_t) Mesh::rectGradient] = Geometry(vertices, colors, indices);
    }

    {
#include "models/piano_wireframe.h"

        g[(size_t) Mesh::wireframe] = Geometry(vertices, indices, GL_LINES);
    }

    {
#include "models/teapot.h"

        for (auto &v: vertices)
            v /= 100.0;

        g[(size_t) Mesh::teapot] = Geometry(vertices, indices);
    }

    return g;
}


