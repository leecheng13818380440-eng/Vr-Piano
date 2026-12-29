#pragma once
#include <stdint.h>
// Finds the start of a knock in a piezo signal. No Arduino calls, so the same
// code runs in DeskStrikeTest.cpp on a PC.
struct StrikeDetector {
  // One result per knock, a few ms after it begins, once the peak is known.
  struct Hit { uint32_t us; uint16_t peak, floor; };
  static constexpr uint32_t kPeakUs = 3000;    // watch this long for the peak
  static constexpr uint32_t kQuietUs = 60000;  // ignore the ringing afterwards
  static constexpr float kMinimum = 40;        // ADC counts, 12 bit

  float mean = -1, noise = 8, tail = 0;
  uint32_t start = 0;
  uint32_t settle = 0;
  float peak = 0;
  enum { Settling, Idle, Peak, Quiet } state = Settling;

  uint16_t level() const { return uint16_t(noise + .5f); }

  // Call at a steady rate of roughly 4-10 kHz. Wrap of micros() is fine.
  bool sample(uint16_t raw, uint32_t us, Hit &hit) {
    if (mean < 0) { mean = raw; settle = us; }
    float x = raw - mean;
    float a = x < 0 ? -x : x;
    if (state == Settling) {
      mean += .01f * x;
      noise += .01f * (a - noise);
      if (uint32_t(us - settle) > 500000) state = Idle;
      return false;
    }
    if (state == Idle) {
      float limit = 6 * noise;
      if (limit < kMinimum) limit = kMinimum;
      // The old knock may still ring. A new one must clearly exceed it.
      if (limit < 2.5f * tail) limit = 2.5f * tail;
      tail *= .998f;
      if (a > limit) { state = Peak; start = us; peak = a; return false; }
      mean += .002f * x;
      noise += .0005f * (a - noise);
      return false;
    }
    if (state == Peak) {
      if (a > peak) peak = a;
      if (uint32_t(us - start) < kPeakUs) return false;
      state = Quiet; tail = 0;
      hit.us = start;
      hit.peak = uint16_t(peak > 4095 ? 4095 : peak);
      hit.floor = level();
      return true;
    }
    tail = a > tail ? a : tail * .995f;
    if (uint32_t(us - start) >= kQuietUs) state = Idle;
    return false;
  }
};
