#pragma once
#include "OVR_Math.h"
#include <cmath>
#include <optional>

namespace alignkeys {
constexpr int endKeyGaps = 42;
constexpr int innerKeyGaps = 14;
constexpr float nominalPitch = .0236f;
constexpr float nominalDepth = .136f;
constexpr float cursorDrop = .05f;

struct Keyboard {
    OVR::Vector3f center;
    float yaw;
    float pitch;
    float depth;
};

inline bool plausiblePitch(float pitch) {
    return pitch >= .021f && pitch <= .0265f;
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
    return plausiblePitch(span / endKeyGaps) && std::abs(right.y - left.y) <= .026f;
}

// Both front points are at the outer white key centres. The third point is the
// casing-side edge of the middle E white key. All three are on the key surface.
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
    if (!(depth >= .085f && depth <= .185f &&
          std::abs(rearward.Dot(along)) <= .047f && std::abs(rearward.y) <= .026f))
        return {};
    auto center = front - towardPlayer * (depth / 2.f);
    center.y = (front.y + back.y) / 2.f;
    return Keyboard{center, std::atan2(-along.z, along.x), span / endKeyGaps, depth};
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
