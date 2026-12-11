#pragma once
#include "WaitGate.h"
#include <mutex>
#include <chrono>
#include <jni.h>
namespace practice {
struct Frame { bool online = false, wifi = false, reset = false; std::vector<Change> changes; };
inline std::mutex inputLock;
inline Frame pending;
inline bool usbOnline = false, wifiOnline = false;
inline Keys usbKeys, wifiKeys, delivered;
// Called under inputLock. USB takes priority if both paths are available.
inline void publish(bool reset = false) {
    const bool wifi = !usbOnline && wifiOnline;
    const bool online = usbOnline || wifiOnline;
    const Keys current = usbOnline ? usbKeys : wifiKeys;
    if (reset || online != pending.online || wifi != pending.wifi || pending.changes.size() > 896) {
        pending.changes.clear();
        pending.reset = true;
        delivered.reset();
    }
    pending.online = online;
    pending.wifi = wifi;
    const auto diff = current ^ delivered;
    if (diff.any()) {
        const double receivedAt = std::chrono::duration<double>(
            std::chrono::steady_clock::now().time_since_epoch()).count();
        for (int i=0; i<128; ++i) if (diff[i] && !current[i]) pending.changes.push_back({i,false,receivedAt});
        for (int i=0; i<128; ++i) if (diff[i] && current[i]) pending.changes.push_back({i,true,receivedAt});
        delivered = current;
    }
}
inline Frame poll() {
    std::lock_guard<std::mutex> guard(inputLock);
    Frame result;
    result.online = pending.online; result.wifi = pending.wifi;
    result.reset = pending.reset;
    pending.reset = false;
    result.changes.swap(pending.changes);
    return result;
}
}
extern "C" JNIEXPORT void JNICALL
Java_com_oculus_MidiInput_event(JNIEnv*, jclass, jint n, jboolean down) {
    using namespace practice;
    std::lock_guard<std::mutex> guard(inputLock);
    if (n < 0) {
        usbKeys.reset();
        if (n == -1) usbOnline = down;
    } else if (usbOnline && n < 128) usbKeys.set(n,down);
    publish(n == -2 && usbOnline);
}
extern "C" JNIEXPORT void JNICALL
Java_com_oculus_WifiKeys_state(JNIEnv*, jclass, jlong low, jlong high, jboolean online) {
    using namespace practice;
    std::lock_guard<std::mutex> guard(inputLock);
    wifiOnline = online;
    wifiKeys = online ? Keys(static_cast<uint64_t>(low)) |
        (Keys(static_cast<uint64_t>(high)) << 64) : Keys{};
    publish();
}
