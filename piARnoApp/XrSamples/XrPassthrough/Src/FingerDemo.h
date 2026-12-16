#pragma once
#include "OVR_Math.h"
#include <cmath>

// Silent five-finger exercise, independent of the practice clock and MIDI input.
struct FingerDemo {
    using V = OVR::Vector3f;

    static V fingerTint(int finger) {
        static const V palette[] = {
            {75, 162, 255},   // Thumb
            {255, 178, 54},   // Index
            {63, 231, 124},   // Middle
            {185, 126, 255},  // Ring
            {255, 97, 162},   // Little
        };
        return palette[finger - 1];
    }

    int side = 0; // off, right, left
    int finger = 0; // thumb = 1
    float press = 0;
    float thumbReach = 0;
    bool skeleton = false;
    double elapsed = 0;
    double held = 0;
    bool armed = false;

    void update(bool active, bool y, double dt, bool playing) {
        if (!active) {
            armed = false;
            held = 0;
        } else if (!y) {
            if (armed && held > 0) {
                side = (side + 1) % 3;
                elapsed = 0;
            }
            armed = true;
            held = 0;
        } else if (armed) {
            held += dt;
            if (held >= 0.7) {
                skeleton = !skeleton;
                armed = false;
                held = 0;
            }
        }
        if (playing) side = 0;
        if (!side) {
            finger = 0;
            press = 0;
            return;
        }
        // One second per finger, then a short rest before repeating.
        elapsed = fmod(elapsed + dt, 6.0);
        finger = elapsed < 5 ? 1 + int(elapsed) : 0;
        float phase = float(elapsed - floor(elapsed));
        float t = clamp(std::min(phase / .32f, (1.f - phase) / .35f), 0.f, 1.f);
        press = finger ? t*t*(3.f-2.f*t) : 0;
    }

    // Coordinates in metres relative to the thumb's key. Mirror for the left hand.
    void pose(V* p, float spacing) const {
        const float sign = side == 2 ? -1.f : 1.f;
        p[1] = {2.35f*spacing, .047f, .182f};
        p[0] = {2.38f*spacing, .052f, .139f};
        const float knuckle[] = {.96f,1.28f,2.08f,2.88f,3.65f};
        const float depth[] = {.111f,.095f,.090f,.095f,.106f};
        const float tipZ[] = {.055f,.036f,.029f,.036f,.051f};
        for (int f=0; f<5; ++f) {
            const int base = 2 + 5*f;
            const int tip = 5 + 5*f;
            const V root{spacing*knuckle[f], f ? .052f : .033f, depth[f]};
            const V end{spacing*(f ? float(f) : thumbReach), f ? .003f : .005f, tipZ[f]};
            p[base] = root;
            if (f) p[base-1] = p[1]*.72f + root*.28f;
            if (f) p[base+1] = root*.52f + end*.48f + V{0,.017f,-.008f};
            p[tip-1] = root*.22f + end*.78f + V{0,.009f,-.006f};
            p[tip] = end;
            // Rotate the bent digit about its knuckle to preserve segment lengths.
            const float angle = (f ? .30f : .34f)*(1.f-(finger==f+1 ? press : 0.f));
            for (int j=base+1; j<=tip; ++j) {
                if (!f && j==3) p[j] = root*.64f + end*.36f + V{0,.004f,0};
                V d = p[j]-root;
                p[j] = root + V{d.x, d.y*cosf(angle)-d.z*sinf(angle),
                                d.z*cosf(angle)+d.y*sinf(angle)};
            }
        }
        for (int j=0; j<26; ++j) p[j].x *= sign;
    }
};
