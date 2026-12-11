#pragma once
#include "OVR_Math.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace alignkeys {
constexpr int endKeyGaps = 42;
constexpr int innerKeyGaps = 14;
constexpr float nominalPitch = .0236f;
constexpr float nominalDepth = .136f;
constexpr float cursorDrop = .05f;
constexpr float minPitch = .021f, maxPitch = .0265f;
constexpr float minDepth = .085f, maxDepth = .185f;
constexpr float maxHeightDifference = .026f;
constexpr int middleCToMiddleE = 2; // white-key steps

struct Keyboard {
    OVR::Vector3f center;
    float yaw;
    float pitch;
    float depth;
};

inline bool plausiblePitch(float pitch) {
    return pitch >= minPitch && pitch <= maxPitch;
}

// The symmetric E3/E5 or E1/E7 pair is placed halfway along the key depth.
inline std::optional<float> quickPitch(float span) {
    const float innerPitch = span / innerKeyGaps;
    if (plausiblePitch(innerPitch)) return innerPitch;
    const float endPitch = span / endKeyGaps;
    if (plausiblePitch(endPitch)) return endPitch;
    return {};
}

inline bool validFront(const OVR::Vector3f& left, const OVR::Vector3f& right) {
    const float span = std::hypot(right.x - left.x, right.z - left.z);
    return quickPitch(span).has_value() && std::abs(right.y - left.y) <= maxHeightDifference;
}

// The nearby marks are C3/C5 with a rear mark at C4. A full-span E1/E7
// placement uses E4 for the rear mark, as in the original calibration.
inline std::optional<Keyboard> measure(const OVR::Vector3f& left,
                                       const OVR::Vector3f& right,
                                       const OVR::Vector3f& back) {
    if (!validFront(left, right)) return {};
    const auto front = (left + right) / 2.f;
    const float span = std::hypot(right.x - left.x, right.z - left.z);
    const OVR::Vector3f along{(right.x - left.x) / span, 0, (right.z - left.z) / span};
    const OVR::Vector3f towardPlayer{-along.z, 0, along.x};
    const auto rearward = front - back;
    const float depth = rearward.Dot(towardPlayer);
    if (!(depth >= minDepth && depth <= maxDepth &&
          std::abs(rearward.Dot(along)) <= .047f && std::abs(rearward.y) <= maxHeightDifference))
        return {};
    auto center = front - towardPlayer * (depth / 2.f);
    center.y = (front.y + back.y) / 2.f;
    const bool inner = plausiblePitch(span / innerKeyGaps);
    const float pitch = span / (inner ? innerKeyGaps : endKeyGaps);
    if (inner) center += along * (middleCToMiddleE * pitch);
    return Keyboard{center, std::atan2(-along.z, along.x), pitch, depth};
}

inline void adjust(Keyboard& keyboard, float sideways, float forward, float pitchDelta, float depthDelta) {
    const OVR::Vector3f along{std::cos(keyboard.yaw), 0, -std::sin(keyboard.yaw)};
    const OVR::Vector3f towardPlayer{-along.z, 0, along.x};
    const float pitch = std::clamp(keyboard.pitch + pitchDelta, minPitch, maxPitch);
    const float depth = std::clamp(keyboard.depth + depthDelta, minDepth, maxDepth);
    // Keep the central C and the measured front edge fixed when resizing.
    keyboard.center += along * (sideways + middleCToMiddleE * (pitch - keyboard.pitch))
        + towardPlayer * (forward - (depth - keyboard.depth) / 2.f);
    keyboard.pitch = pitch;
    keyboard.depth = depth;
}

// The player's side is local +Z. Either controller can be on the left.
inline bool fit(float dx,float dz,float toHeadX,float toHeadZ,float& yaw){
    float span=std::hypot(dx,dz);
    if(span<0.16f || span>1.8f) return false;
    float side=(dx*toHeadZ-dz*toHeadX)/span;
    if(std::abs(side)<0.065f)return false;
    if(side<0){dx=-dx;dz=-dz;}
    yaw=std::atan2(-dz,dx);
    return true;
}
inline bool view(float x,float z,float& yaw){
    if(std::hypot(x,z)<0.15f)return false;
    yaw=std::atan2(-x,-z);
    return true;
}
}
