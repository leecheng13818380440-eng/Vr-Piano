#include "HandTracking.h"
#include "PalmMenu.h"
#include "Object.h"
#include "Repertoire.h"
#include <android/log.h>
#include <cmath>

#define HAND_LOG(...) __android_log_print(ANDROID_LOG_INFO, "PiarnoHands", __VA_ARGS__)

namespace {
// OpenXR default joint order. Wrist is the root, followed by five finger chains.
constexpr int parent[] = {1, -1, 1,2,3,4, 1,6,7,8,9, 1,11,12,13,14,
                          1,16,17,18,19, 1,21,22,23,24};
static_assert(sizeof(parent)/sizeof(parent[0]) == XR_HAND_JOINT_COUNT_EXT);
constexpr XrHandJointEXT fingertip[] = {
    XR_HAND_JOINT_THUMB_TIP_EXT, XR_HAND_JOINT_INDEX_TIP_EXT, XR_HAND_JOINT_MIDDLE_TIP_EXT,
    XR_HAND_JOINT_RING_TIP_EXT, XR_HAND_JOINT_LITTLE_TIP_EXT
};
bool valid(const XrHandJointLocationEXT& j) {
    return j.locationFlags & XR_SPACE_LOCATION_POSITION_VALID_BIT;
}
bool tracked(const XrHandJointLocationEXT& j) {
    return valid(j) && (j.locationFlags & XR_SPACE_LOCATION_POSITION_TRACKED_BIT);
}
vec3 position(const XrHandJointLocationEXT& j) {
    const auto& p = j.pose.position;
    return {p.x, p.y, p.z};
}
}

void HandTracking::init(XrInstance instance, XrSession session, bool extension, bool supported) {
    HAND_LOG("extension=%d supported=%d liveView=%s", extension, supported, demo.skeleton ? "bones" : "glove");
    if (!extension || !supported) return;
    PFN_xrCreateHandTrackerEXT create = nullptr;
    if (XR_FAILED(xrGetInstanceProcAddr(instance, "xrCreateHandTrackerEXT", (PFN_xrVoidFunction*)&create)) ||
        XR_FAILED(xrGetInstanceProcAddr(instance, "xrDestroyHandTrackerEXT", (PFN_xrVoidFunction*)&destroy)) ||
        XR_FAILED(xrGetInstanceProcAddr(instance, "xrLocateHandJointsEXT", (PFN_xrVoidFunction*)&locate)) ||
        !create || !destroy || !locate) {
        HAND_LOG("Missing hand tracking entry points");
        return;
    }
    for (int i = 0; i < 2; ++i) {
        XrHandTrackerCreateInfoEXT info{XR_TYPE_HAND_TRACKER_CREATE_INFO_EXT};
        info.hand = i ? XR_HAND_RIGHT_EXT : XR_HAND_LEFT_EXT;
        info.handJointSet = XR_HAND_JOINT_SET_DEFAULT_EXT;
        const XrResult result = create(session, &info, &hands[i].tracker);
        if (XR_FAILED(result)) hands[i].tracker = XR_NULL_HANDLE;
        HAND_LOG("%c create=%d", i ? 'R' : 'L', result);
    }
}

void HandTracking::update(XrSpace space, XrTime time) {
    XrHandJointsLocateInfoEXT info{XR_TYPE_HAND_JOINTS_LOCATE_INFO_EXT};
    info.baseSpace = space;
    info.time = time;
    const bool report = time >= nextReport;
    if (report) nextReport = time + 2000000000LL;
    for (int i = 0; i < 2; ++i) {
        Hand& hand = hands[i];
        if (!hand.tracker) continue;
        XrHandJointLocationsEXT frame{XR_TYPE_HAND_JOINT_LOCATIONS_EXT};
        frame.jointCount = XR_HAND_JOINT_COUNT_EXT;
        frame.jointLocations = hand.joints;
        const XrResult result = locate(hand.tracker, &info, &frame);
        // Do not draw a stale inferred pose when the hand leaves the cameras.
        const auto& wrist = hand.joints[XR_HAND_JOINT_WRIST_EXT];
        const bool visible = result == XR_SUCCESS && frame.isActive && tracked(wrist);
        if (visible != hand.visible || result != hand.result || report) {
            int count = 0;
            int trackedTips = 0;
            int reach = -1;
            if (visible) {
                for (const auto& j : hand.joints) count += valid(j);
                for (auto j : fingertip) trackedTips += tracked(hand.joints[j]);
                const auto& tip = hand.joints[XR_HAND_JOINT_INDEX_TIP_EXT];
                const auto& palm = hand.joints[XR_HAND_JOINT_PALM_EXT];
                if (valid(tip) && valid(palm))
                    reach = int((position(tip) - position(palm)).Length() * 1000);
            }
            HAND_LOG("%c visible=%d valid=%d indexPalmMm=%d result=%d trackedTips=%d",
                     i ? 'R' : 'L', visible, count, reach, result, trackedTips);
        }
        hand.visible = visible;
        hand.result = result;
    }
}

bool HandTracking::leftPalmUp(OVR::Vector3f eye,float floor) const {
    const auto& h=hands[0];
    if(!h.visible) return false;
    const auto& j=h.joints;
    constexpr int wrist=XR_HAND_JOINT_WRIST_EXT,idx=XR_HAND_JOINT_INDEX_PROXIMAL_EXT,
        pinky=XR_HAND_JOINT_LITTLE_PROXIMAL_EXT;
    for(int i:{wrist,idx,pinky,int(fingertip[1]),int(fingertip[2]),int(fingertip[3])})
        if(!tracked(j[i])) return false;
    return position(j[idx]).y>floor && practice::PalmMenu::facing(eye,position(j[wrist]),
        position(j[idx]),position(j[pinky]),position(j[fingertip[2]]),
        position(j[fingertip[1]]),position(j[fingertip[3]]));
}

std::optional<OVR::Vector3f> HandTracking::indexTip(bool left,bool pointing) const {
    const auto& h=hands[left?0:1];
    const auto& index=h.joints[XR_HAND_JOINT_INDEX_TIP_EXT];
    if(!h.visible || !tracked(index)) return {};
    const auto p=position(index);
    if(!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return {};
    if(pointing) {
        const auto& wrist=h.joints[XR_HAND_JOINT_WRIST_EXT];
        const auto& middle=h.joints[XR_HAND_JOINT_MIDDLE_TIP_EXT];
        if(!tracked(wrist) || !valid(middle)) return {};
        auto w=position(wrist);
        if((p-w).Length()<.12f || (p-w).Length()<(position(middle)-w).Length()+.035f) return {};
    }
    return p;
}

std::optional<OVR::Vector3f> HandTracking::wristCenter() const {
    const auto& a=hands[0].joints[XR_HAND_JOINT_WRIST_EXT];
    const auto& b=hands[1].joints[XR_HAND_JOINT_WRIST_EXT];
    if(!hands[0].visible || !hands[1].visible || !tracked(a) || !tracked(b))return {};
    return (position(a)+position(b))*.5f;
}

void HandTracking::pinchDistances(float minimumY,float (&out)[2][2]) const {
    for(int h=0;h<2;++h) {
        const auto& hand=hands[h];
        const auto& thumb=hand.joints[fingertip[0]];
        out[h][0]=out[h][1]=-1;
        if(!hand.visible || !tracked(thumb) || position(thumb).y<minimumY) continue;
        for(int j=0;j<2;++j) {
            const auto& tip=hand.joints[fingertip[j+1]];
            if(tracked(tip)) out[h][j]=(position(tip)-position(thumb)).Length();
        }
    }
}

handfit::Pose HandTracking::lessonPose(bool left, const OVR::Matrix4f& pianoFromWorld) const {
    const auto& hand=hands[left ? 0 : 1];
    if (!hand.visible) return {};
    handfit::Joints points;
    static_assert(XR_HAND_JOINT_COUNT_EXT == 26);
    for (int i=0;i<26;++i) {
        const auto& joint=hand.joints[i];
        if (!valid(joint) || (i>=5 && i%5==0 && !tracked(joint))) return {};
        points[i]=pianoFromWorld.Transform(position(joint));
    }
    return handfit::pose(points);
}

ghost::Tips HandTracking::lessonFingertips(bool left, const OVR::Matrix4f& pianoFromWorld) const {
    ghost::Tips tips{};
    const auto& hand = hands[left ? 0 : 1];
    if (!hand.visible) return tips;
    for (size_t i = 0; i < tips.size(); ++i) {
        const auto& joint = hand.joints[fingertip[i]];
        if (!tracked(joint)) continue;
        const auto p = pianoFromWorld.Transform(position(joint));
        if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z))
            tips[i] = p;
    }
    return tips;
}

void HandTracking::render(Geometry& cube, Geometry& mesh) {
    renderSurface(mesh);
    // A panel must not push the other hand away from the real piano.
    int panelHands=0;
    for(int side=0;side<2;++side) {
        auto tip=indexTip(side==0,false);
        if(tip && contact.atPanel(*tip)) panelHands|=1<<side;
    }
    // Keep the stronger UI glove local to the hand touching the panel.
    if(panelHands) drawGloves(mesh,124,1.f,panelHands);
    const int pianoHands=3 & ~panelHands;
    if(!pianoHands) return;
    if(calibrating || practiceBones || recital || lesson || !demo.skeleton) {
        // Preserve passthrough at the keys even with the glove tint turned off.
        const float tint=calibrating ? .30f : practiceBones ? blend.skeleton.mix(.48f,1.f) : .48f;
        drawGloves(mesh,78,tint,pianoHands);
    } else {
        glDepthRangef(0.f,.4f);
        renderBones(cube,pianoHands);
        glDepthRangef(0.f,1.f);
    }
}

void HandTracking::menuHands(Geometry& mesh) {
    drawGloves(mesh,124,1.f);
}

void HandTracking::drawGloves(Geometry& mesh,int cap,float intensity,int sides) {
    const int mask=int(hands[0].visible) | (int(hands[1].visible)<<1);
    if(mask!=lastOverlay) {
        HAND_LOG("Glove visible mask=%d",mask);
        lastOverlay=mask;
    }
    if(!mask) return;
    vec3 offsets[2]{};
    auto build=[&](bool outline) {
        surface.clear();
        for(auto& hand:hands) {
            if(!hand.visible || !(sides & (1<<(&hand-hands)))) continue;
            vec3 p[XR_HAND_JOINT_COUNT_EXT]{};
            bool ok[XR_HAND_JOINT_COUNT_EXT]{};
            for(int j=0;j<XR_HAND_JOINT_COUNT_EXT;++j) {
                if(!valid(hand.joints[j])) continue;
                p[j]=position(hand.joints[j]);
                ok[j]=std::isfinite(p[j].x) && std::isfinite(p[j].y) && std::isfinite(p[j].z);
            }
            const auto first=surface.vertices.size();
            surface.glove(p,ok,eye,outline,intensity);
            auto& offset=offsets[&hand-hands];
            if(!outline) offset=contact.correction(surface.vertices,first);
            HandContact::shift(surface.vertices,first,offset);
        }
        if(surface.indices.empty()) return false;
        mesh.updateVertices(surface.vertices);
        mesh.updateIndices(surface.indices);
        return true;
    };
    if(!build(false)) return;
    // Reserve near depth for the tracked hands, after scene and teacher.
    // Only the nearest surface receives tint, including where fingers cross.
    glDepthRangef(0.f,.4f);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_TRUE);
    glColorMask(GL_FALSE,GL_FALSE,GL_FALSE,GL_TRUE);
    glBlendEquationSeparate(GL_FUNC_ADD,GL_MIN);
    maskColors.assign(surface.colors.size(),uint8_t(cap));
    mesh.updateColors(maskColors);
    mesh.render(mat4::Identity());
    glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
    glBlendEquation(GL_FUNC_ADD);
    if(intensity>0) {
        glDepthMask(GL_FALSE);
        glDepthFunc(GL_EQUAL);
        glBlendFuncSeparate(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA,GL_ONE,GL_ONE_MINUS_SRC_ALPHA);
        mesh.updateColors(surface.colors);
        mesh.render(mat4::Identity());
        // A single depth for the dilated shell rejects duplicate fragments and
        // all interior pixels. No outlines around individual bones or joints.
        glDepthRangef(.5f,.5f);
        glDepthFunc(GL_LESS);
        glDepthMask(GL_TRUE);
        if(build(true)) {
            mesh.updateColors(surface.colors);
            mesh.render(mat4::Identity());
        }
        glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
    }
    glDepthRangef(0.f,1.f);
    glDepthFunc(GL_LEQUAL);
}

void HandTracking::renderSurface(Geometry& mesh) {
    surface.clear();
    vec3 p[XR_HAND_JOINT_COUNT_EXT]{};
    if (recital) {
        if (!trailLength || (practiceBones && !blend.guide.percent)) return;
        for (int h=0;h<2;++h) {
            if (!(teacherMask & (1<<h))) continue;
            bool drawn=false;
            if(simulated) {
                const auto local=skinModel.Inverted();
                for(int j=0;j<26;++j) p[j]=local.Transform(performance[h][j]);
                drawn=moonSkin.draw(surface,h,0,skinModel,eye,pressedDigits[h],fingerLight[h],p);
            } else if(piece) {
                drawn=pieces[piece-1].draw(surface,h,repertoire::study(piece)?skinTime:skinTime/3.,skinModel,eye,pressedDigits[h],fingerLight[h]);
            } else drawn=(study105 ? studySkin : liveMoon ? moonSkin : skin).draw(
                surface,h,skinTime,skinModel,eye,pressedDigits[h],fingerLight[h]);
            if(drawn)
                surface.wristPath(trail[h],trailLength,h==0);
            else
                surface.recital(performance[h],trail[h],trailLength,eye,h==0,pressedDigits[h]);
        }
    }
    if (!recital && demo.side) {
        demo.pose(p, spacing);
        if(lesson && !blend.guide.percent) return;
        unsigned mask=demo.finger ? 1u<<(demo.finger-1) : 0u;
        if(!moonSkin.draw(surface,demo.side==2?0:1,0,demoTransform,eye,mask,{},p)) {
            for(auto& v:p) v=demoTransform.Transform(v);
            surface.recital(p,nullptr,0,eye,demo.side==2,mask);
        }
    }
    if (surface.indices.empty()) return;
    if (!practiceBones) {
        for(size_t i=3;i<surface.colors.size();i+=4)
            surface.colors[i]=uint8_t(PracticeBlend::demoAlpha(surface.colors[i]));
    } else {
        const float resting=blend.guide.teacher(false);
        const float pressed=blend.guide.teacher(true);
        for(size_t i=3;i<surface.colors.size();i+=4) {
            float w=std::clamp((surface.colors[i]-180.f)/68.f,0.f,1.f);
            float gain=resting*(1-w)+pressed*w;
            surface.colors[i]=uint8_t(surface.colors[i]*gain);
        }
    }
    mesh.updateVertices(surface.vertices);
    mesh.updateColors(surface.colors);
    mesh.updateIndices(surface.indices);

    // Resolve the nearest skin surface first, so overlapping parts stay translucent.
    glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    mesh.render(mat4::Identity());
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glDepthFunc(GL_EQUAL);
    glDepthMask(GL_FALSE);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    mesh.render(mat4::Identity());
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LEQUAL);
}

void HandTracking::renderBones(Geometry& cube,int sides) const {
    static const std::vector<color_t> colors[] = {{39,221,255,255}, {255,173,46,255}};
    // Only enabled by an explicit switch in normal mode.
    for (int i = 0; i < 2; ++i) {
        if (!(sides & (1<<i)) || !hands[i].visible) continue;
        cube.updateColors(colors[i]);
        const auto* joints = hands[i].joints;
        for (int j = 0; j < XR_HAND_JOINT_COUNT_EXT; ++j) {
            if (!valid(joints[j])) continue;
            const vec3 p = position(joints[j]);
            // Unit cube spans [-1,1]. Give fingertips a larger marker.
            const float r = (j >= 5 && j % 5 == 0) ? .0045f : .0025f;
            cube.render(translate(p) * scale({r,r,r}));
            if (parent[j] < 0 || !valid(joints[parent[j]])) continue;
            const vec3 d = position(joints[parent[j]]) - p;
            const float len = d.Length();
            if (len < 0.0001f) continue;
            const float yaw = atan2f(d.x, d.z);
            const float pitch = -atan2f(d.y, hypotf(d.x, d.z));
            const float width=.0015f;
            cube.render(translate(p + d * 0.5f) * mat4::RotationY(yaw) *
                        mat4::RotationX(pitch) * scale({width,width,len * 0.5f}));
        }
    }
}

void HandTracking::shutdown() {
    for (auto& hand : hands) {
        if (hand.tracker) destroy(hand.tracker);
        hand = Hand{};
    }
}
