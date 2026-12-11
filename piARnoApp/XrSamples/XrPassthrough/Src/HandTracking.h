#pragma once

#include <openxr/openxr.h>
struct Geometry;

class HandTracking {
public:
    void init(XrInstance instance, XrSession session, bool extension, bool supported);
    void update(XrSpace space, XrTime time);
    void render(Geometry& cube) const;
    void shutdown();

private:
    struct Hand {
        XrHandTrackerEXT tracker = XR_NULL_HANDLE;
        XrHandJointLocationEXT joints[XR_HAND_JOINT_COUNT_EXT]{};
        bool visible = false;
        XrResult result = XR_SUCCESS;
    } hands[2];
    PFN_xrLocateHandJointsEXT locate = nullptr;
    PFN_xrDestroyHandTrackerEXT destroy = nullptr;
    XrTime nextReport = 0;
};
