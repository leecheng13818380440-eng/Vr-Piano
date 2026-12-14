#pragma once
#include "OVR_Math.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace alignkeys {
constexpr int endKeyGaps = 42;
constexpr int innerKeyGaps = 14;
constexpr int octaveKeyGaps = 7;
constexpr float nominalPitch = .0236f;
constexpr float nominalDepth = .136f;
constexpr float cursorDrop = .05f;
constexpr float minPitch = .021f, maxPitch = .0265f;
constexpr float minDepth = .085f, maxDepth = .185f;
constexpr float maxHeightDifference = .026f;
constexpr int middleCToMiddleE = 2; // white-key steps

struct Anchor {
    float acrossKeys;    // White-key centre intervals from the centre of the keyboard.
    float height;        // Metres above the white-key surface.
    float depthFraction; // Fraction of the white-key depth from the centre towards the player.
};

constexpr Anchor middleCFront{-float(middleCToMiddleE), 0, .5f};

struct Keyboard {
    OVR::Vector3f center;
    float yaw;
    float pitch;
    float depth;
    Anchor anchor = middleCFront;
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
    return (plausiblePitch(span / octaveKeyGaps) || quickPitch(span).has_value())
        && std::abs(right.y - left.y) <= maxHeightDifference;
}

// The rear mark identifies C4 at either end of a one-octave pair, or the
// midpoint of C3/C5. Full-span E1/E7 uses the rear of E4.
inline std::optional<Keyboard> measure(const OVR::Vector3f& left,
                                       const OVR::Vector3f& right,
                                       const OVR::Vector3f& back) {
    if (!validFront(left, right)) return {};
    const auto middle = (left + right) / 2.f;
    auto front = middle;
    const float span = std::hypot(right.x - left.x, right.z - left.z);
    const OVR::Vector3f along{(right.x - left.x) / span, 0, (right.z - left.z) / span};
    const OVR::Vector3f towardPlayer{-along.z, 0, along.x};
    const bool octave = plausiblePitch(span / octaveKeyGaps);
    const bool inner = plausiblePitch(span / innerKeyGaps);
    if (octave) front = (back - middle).Dot(along) < 0.f ? left : right;
    const auto rearward = front - back;
    const float depth = rearward.Dot(towardPlayer);
    if (!(depth >= minDepth && depth <= maxDepth &&
          std::abs(rearward.Dot(along)) <= .047f && std::abs(rearward.y) <= maxHeightDifference))
        return {};
    auto center = front - towardPlayer * (depth / 2.f);
    center.y = (middle.y + back.y) / 2.f;
    const float pitch = span / (octave ? octaveKeyGaps : (inner ? innerKeyGaps : endKeyGaps));
    if (octave || inner) center += along * (middleCToMiddleE * pitch);
    return Keyboard{center, std::atan2(-along.z, along.x), pitch, depth};
}

inline OVR::Vector3f anchorOffset(const Keyboard& keyboard, const OVR::Vector3f& along) {
    const OVR::Vector3f towardPlayer{-along.z, 0, along.x};
    return along * (keyboard.anchor.acrossKeys * keyboard.pitch)
        + OVR::Vector3f{0, keyboard.anchor.height, 0}
        + towardPlayer * (keyboard.anchor.depthFraction * keyboard.depth);
}

inline OVR::Vector3f anchorPosition(const Keyboard& keyboard) {
    return keyboard.center + anchorOffset(keyboard, {std::cos(keyboard.yaw), 0, -std::sin(keyboard.yaw)});
}

inline void adjust(Keyboard& keyboard, float sideways, float forward,
                   float pitchDelta, float depthDelta, float yawDelta = 0) {
    if (!sideways && !forward && !pitchDelta && !depthDelta && !yawDelta) return;
    const auto reference = anchorPosition(keyboard);
    keyboard.pitch = std::clamp(keyboard.pitch + pitchDelta, minPitch, maxPitch);
    keyboard.depth = std::clamp(keyboard.depth + depthDelta, minDepth, maxDepth);
    keyboard.yaw = std::remainder(keyboard.yaw + yawDelta, 6.28318531f);
    const OVR::Vector3f along{std::cos(keyboard.yaw), 0, -std::sin(keyboard.yaw)};
    const OVR::Vector3f towardPlayer{-along.z, 0, along.x};
    keyboard.center = reference + along * sideways + towardPlayer * forward - anchorOffset(keyboard, along);
}

// The player's side is local +Z. Either controller can be on the left.
inline bool fit(float dx,float dz,float toHeadX,float toHeadZ,float& yaw){
    float span=std::hypot(dx,dz);
    if(!(span>=0.16f && span<=1.8f)) return false;
    float side=(dx*toHeadZ-dz*toHeadX)/span;
    if(!(std::abs(side)>=0.065f))return false;
    if(side<0){dx=-dx;dz=-dz;}
    yaw=std::atan2(-dz,dx);
    return true;
}

// P-121: E1 to E7 spans 42 centre intervals, or 43 full white keys
// between the two outside corners. Use the front midpoint for trimming.
constexpr int whiteCount=endKeyGaps+1;
constexpr Anchor frontMidpoint{0,0,.5f};
enum class CornerIssue {None,Short,Long,Height,View};
inline CornerIssue checkCorners(const OVR::Vector3f& first,const OVR::Vector3f& second,
                                const OVR::Vector3f& head,float& yaw) {
    const auto d=second-first;
    const float span=std::hypot(d.x,d.z);
    constexpr float width=nominalPitch*whiteCount;
    if(!std::isfinite(span) || span<width-.035f) return CornerIssue::Short;
    if(span>width+.035f) return CornerIssue::Long;
    if(!(std::abs(d.y)<=maxHeightDifference)) return CornerIssue::Height;
    if(!fit(d.x,d.z,head.x-first.x,head.z-first.z,yaw)) return CornerIssue::View;
    return CornerIssue::None;
}
inline std::optional<Keyboard> placeCorners(const OVR::Vector3f& first,const OVR::Vector3f& second,
                                            const OVR::Vector3f& head,float depth) {
    float yaw;
    if(checkCorners(first,second,head,yaw)!=CornerIssue::None ||
       !(depth>=minDepth && depth<=maxDepth)) return {};
    const auto d=second-first;
    const OVR::Vector3f towardPlayer{std::sin(yaw),0,std::cos(yaw)};
    return Keyboard{(first+second)*.5f-towardPlayer*(depth*.5f),yaw,
                    std::hypot(d.x,d.z)/whiteCount,depth,frontMidpoint};
}

// The second point lies on the same row of key fronts and supplies yaw.
inline std::optional<Keyboard> placeFromFront(const OVR::Vector3f& anchor,
                                              const OVR::Vector3f& edge,
                                              const OVR::Vector3f& head,
                                              float pitch, float depth, Anchor keyAnchor = middleCFront) {
    float yaw;
    if (!fit(edge.x - anchor.x, edge.z - anchor.z, head.x - anchor.x, head.z - anchor.z, yaw))
        return {};
    const OVR::Vector3f along{std::cos(yaw), 0, -std::sin(yaw)};
    Keyboard keyboard{anchor, yaw, pitch, depth, keyAnchor};
    keyboard.center -= anchorOffset(keyboard, along);
    return keyboard;
}

inline bool view(float x,float z,float& yaw){
    if(std::hypot(x,z)<0.15f)return false;
    yaw=std::atan2(-x,-z);
    return true;
}
}
