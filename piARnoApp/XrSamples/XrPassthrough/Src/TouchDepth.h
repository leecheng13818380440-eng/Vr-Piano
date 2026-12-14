#pragma once
namespace practice {
// Signed distance to the visible surface, in metres. Require approach
// from the front and a separate lift to avoid repeats from fingertip jitter.
struct TouchDepth {
    static constexpr float approach=.028f;
    static constexpr float press=.005f;
    static constexpr float lift=.018f;
};
}
