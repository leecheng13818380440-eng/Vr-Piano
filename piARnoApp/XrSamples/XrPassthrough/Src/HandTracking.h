#pragma once

#include <openxr/openxr.h>
#include "HandSurface.h"
#include "HandContact.h"
#include "PracticeBlend.h"
#include "RecitalSkin.h"
#include "Repertoire.h"
#include "FingerDemo.h"
#include "GhostLesson.h"
struct Geometry;

class HandTracking {
public:
    void init(XrInstance instance, XrSession session, bool extension, bool supported);
    void update(XrSpace space, XrTime time);
    handfit::Pose lessonPose(bool left, const OVR::Matrix4f& pianoFromWorld) const;
    ghost::Tips lessonFingertips(bool left, const OVR::Matrix4f& pianoFromWorld) const;
    HandContact contact;
    bool calibrating=false;
    FingerDemo demo;
    bool recital=false, simulated=false, practiceBones=false, lesson=false;
    RecitalSkin skin, moonSkin, studySkin;
    RecitalSkin pieces[repertoire::count-1];
    int piece=0;
    bool study105=false;
    bool liveMoon=false;
    PracticeLayers blend;
    int teacherMask=3;
    unsigned pressedDigits[2]{};
    std::array<float,5> fingerLight[2]{};
    double skinTime=0;
    OVR::Matrix4f skinModel;
    OVR::Vector3f performance[2][26]{}, trail[2][10]{}, eye{};
    int trailLength=0;
    OVR::Matrix4f demoTransform;
    float spacing = .0236f;
    void render(Geometry& cube, Geometry& mesh);
    void menuHands(Geometry& mesh);
    bool leftPalmUp(OVR::Vector3f eye,float floor) const;
    bool visible(bool left) const {return hands[left?0:1].visible;}
    std::optional<OVR::Vector3f> indexTip(bool left,bool pointing) const;
    std::optional<OVR::Vector3f> wristCenter() const;
    void pinchDistances(float minimumY,float (&out)[2][2]) const;
    void shutdown();

private:
    HandSurface surface;
    std::vector<uint8_t> maskColors;
    int lastOverlay=-1;
    void renderSurface(Geometry& mesh);
    void drawGloves(Geometry& mesh,int cap,float intensity,int sides=3);
    void renderBones(Geometry& cube,int sides=3) const;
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
