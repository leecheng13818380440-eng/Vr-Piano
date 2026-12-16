#pragma once
#include "GrandPiano.h"
#include "UiClick.h"
#include <atomic>
#include <cmath>
#include <aaudio/AAudio.h>
#include <android/asset_manager.h>
#include <android/log.h>

class DemoSound {
    GrandPiano piano;
    AAudioStream* stream=nullptr;
    bool loaded=false, active=false;
    int strikes=0;
    std::atomic<bool> requested{false};
    int remaining=0;
    UiClick ui;
    static aaudio_data_callback_result_t fill(AAudioStream*,void* user,void* out,int32_t n) {
        auto& self=*static_cast<DemoSound*>(user);
        auto samples=static_cast<float*>(out);
        self.piano.render(samples,n);
        if(self.requested.exchange(false)) self.remaining=1440;
        for(int i=0;i<n && self.remaining>0;++i,--self.remaining) {
            float a=self.remaining/1440.f;
            samples[i]+=.045f*a*a*std::sin((1440-self.remaining)*.126f);
        }
        self.ui.mix(samples,n);
        return AAUDIO_CALLBACK_RESULT_CONTINUE;
    }
    void open() {
        AAudioStreamBuilder* builder=nullptr;
        auto rc=AAudio_createStreamBuilder(&builder);
        if(rc==AAUDIO_OK) {
            AAudioStreamBuilder_setFormat(builder,AAUDIO_FORMAT_PCM_FLOAT);
            AAudioStreamBuilder_setSampleRate(builder,48000);
            AAudioStreamBuilder_setChannelCount(builder,1);
            AAudioStreamBuilder_setPerformanceMode(builder,AAUDIO_PERFORMANCE_MODE_LOW_LATENCY);
            AAudioStreamBuilder_setDataCallback(builder,fill,this);
            rc=AAudioStreamBuilder_openStream(builder,&stream);
            AAudioStreamBuilder_delete(builder);
            if(rc==AAUDIO_OK) {
                AAudioStream_setBufferSizeInFrames(stream,AAudioStream_getFramesPerBurst(stream)*2);
                rc=AAudioStream_requestStart(stream);
                if(rc!=AAUDIO_OK) close();
            }
        }
        __android_log_print(ANDROID_LOG_INFO,"PianoSound","Grand stream %s",AAudio_convertResultToText(rc));
    }
    bool begin() {
        if(!active) {
            if(stream && AAudioStream_getState(stream)==AAUDIO_STREAM_STATE_DISCONNECTED) close();
            if(loaded && !stream) open();
            active=true;
            strikes=0;
        }
        return stream!=nullptr;
    }
public:
    void init(AAssetManager* assets) {
        AAsset* asset=AAssetManager_open(assets,"grand.pcm",AASSET_MODE_BUFFER);
        if(asset) {
            loaded=piano.load(AAsset_getBuffer(asset),AAsset_getLength(asset));
            AAsset_close(asset);
        }
        open();
        if(!loaded) __android_log_print(ANDROID_LOG_ERROR,"PianoSound","Missing grand samples");
    }
    void uiFrame() { ui.frame(); }
    void button() {
        // An XR session pause closes AAudio even when the menu stays open.
        if(stream && AAudioStream_getState(stream)==AAUDIO_STREAM_STATE_DISCONNECTED) close();
        if(!stream) open();
        if(stream) ui.press();
    }
    void click() { if(stream) requested=true; }
    void finger(int key,float pressure) {
        if(begin()) strikes+=piano.finger(key,pressure);
    }
    void chord(const std::bitset<128>& keys) {
        if(begin()) strikes+=piano.keys(keys);
    }
    void mute() {
        if(!active) return;
        piano.silence();
        active=false;
        if(stream) __android_log_print(ANDROID_LOG_INFO,"PianoSound",
            "Demo ended attacks=%d frames=%lld xruns=%d",strikes,
            (long long)AAudioStream_getFramesWritten(stream),AAudioStream_getXRunCount(stream));
    }
    void close() {
        mute();
        if(stream) { AAudioStream_close(stream); stream=nullptr; ui.reset(); }
    }
    ~DemoSound() { close(); }
};
