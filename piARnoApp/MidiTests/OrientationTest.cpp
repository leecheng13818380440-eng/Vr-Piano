#include "../XrSamples/XrPassthrough/Src/Alignment.h"
#include <cassert>
#include <iostream>
int main(){
  float yaw=0;
  constexpr float pitch=.0241f, depth=.149f;
  constexpr alignkeys::Anchor blackFront{-1.56f,.006f,.162f};
  const OVR::Vector3f centre{.27f,.73f,-.64f};
  for(int d=-180;d<=180;d++){
    float a=d*3.14159265f/180, s=std::sin(a),c=std::cos(a);
    assert(alignkeys::view(-s,-c,yaw) && std::cos(yaw-a)>.9999);
    for(float span:{.6f,-.6f}){
      assert(alignkeys::fit(span*c,-span*s,.4f*s,.4f*c,yaw));
      assert(std::cos(yaw-a)>.9999);
    }
    const OVR::Vector3f along{c,0,-s}, player{s,0,c};
    const auto front=centre+player*(depth/2);
    const auto back=centre-player*(depth/2);
    const auto cornerL=front-along*(21.5f*pitch), cornerR=front+along*(21.5f*pitch);
    const auto cornerHead=front+player*.44f;
    for(bool reverse:{false,true}) {
        auto corners=alignkeys::placeCorners(reverse?cornerR:cornerL,reverse?cornerL:cornerR,cornerHead);
        assert(corners && corners->center.Distance(front-player*(alignkeys::nominalDepth*.5f))<.0001f);
        assert(std::cos(corners->yaw-a)>.9999f && corners->pitch==alignkeys::nominalPitch && corners->depth==alignkeys::nominalDepth);
        assert(alignkeys::anchorPosition(*corners).Distance(front)<.0001f);
        alignkeys::Trim trim;
        assert(!trim.update(*corners,0,0,1,0));
        assert(!trim.update(*corners,0,0,0,0));
        assert(trim.update(*corners,0,0,1,0));
        assert(!trim.update(*corners,0,0,1,0));
        assert(trim.angle==1 && corners->pitch==alignkeys::nominalPitch && corners->depth==alignkeys::nominalDepth);
        assert(alignkeys::anchorPosition(*corners).Distance(front)<.0001f);
    }
    using Issue=alignkeys::CornerIssue;
    assert(alignkeys::checkCorners(cornerL,front,cornerHead,yaw)==Issue::Short);
    assert(alignkeys::checkCorners(cornerL,cornerR+along*.1f,cornerHead,yaw)==Issue::Long);
    assert(alignkeys::checkCorners(cornerL,cornerR+OVR::Vector3f{0,.03f,0},cornerHead,yaw)==Issue::Height);
    assert(alignkeys::checkCorners(cornerL,cornerR,front,yaw)==Issue::View);
    assert(!alignkeys::placeCorners(cornerL,cornerL,cornerHead));
    const auto left=front-along*(21*pitch), right=front+along*(21*pitch);
    const auto measured=alignkeys::measure(left,right,back);
    assert(measured && std::cos(measured->yaw-a)>.9999);
    assert(measured->center.Distance(centre)<.0001f);
    assert(std::abs(measured->pitch-pitch)<.0001f && std::abs(measured->depth-depth)<.0001f);
    assert(!alignkeys::measure(right,left,back));
    assert(!alignkeys::measure(left,right,back+along*.065f));
    assert(!alignkeys::measure(left,right,front));
    assert(!alignkeys::measure(left,right+OVR::Vector3f{0,.04f,0},back));
    const auto cFront=front-along*(2*pitch), cBack=back-along*(2*pitch);
    const auto head=cFront+player*.4f+OVR::Vector3f{0,.5f,0};
    const auto cSharpFront=centre + along*(blackFront.acrossKeys*pitch)
        + player*(blackFront.depthFraction*depth) + OVR::Vector3f{0,blackFront.height,0};
    for (float span : {-.38f,-.22f,.22f,.38f}) {
      const auto edge=cFront+along*span+OVR::Vector3f{0,.04f,0};
      auto placed=alignkeys::placeFromFront(cFront,edge,head,pitch,depth);
      assert(placed && std::cos(placed->yaw-a)>.9999 && placed->center.Distance(centre)<.0001f);
      assert(placed->pitch==pitch && placed->depth==depth);
      alignkeys::adjust(*placed,0,0,alignkeys::nominalPitch-pitch,alignkeys::nominalDepth-depth);
      const auto anchorAfterReset=placed->center-along*(2*placed->pitch)+player*(placed->depth/2);
      assert(anchorAfterReset.Distance(cFront)<.0001f);
      assert(placed->pitch==alignkeys::nominalPitch && placed->depth==alignkeys::nominalDepth);

      const auto nextBlack=cSharpFront+along*span+OVR::Vector3f{0,.01f,0};
      auto fromBlack=alignkeys::placeFromFront(cSharpFront,nextBlack,head,pitch,depth,blackFront);
      assert(fromBlack && std::cos(fromBlack->yaw-a)>.9999);
      assert(fromBlack->center.Distance(centre)<.0001f && fromBlack->pitch==pitch && fromBlack->depth==depth);
      assert(alignkeys::anchorPosition(*fromBlack).Distance(cSharpFront)<.0001f);
      alignkeys::adjust(*fromBlack,0,0,.0007f,.012f,.08f);
      assert(alignkeys::anchorPosition(*fromBlack).Distance(cSharpFront)<.0001f);
      assert(std::abs(fromBlack->pitch-(pitch+.0007f))<.0001f);
      assert(std::abs(fromBlack->depth-(depth+.012f))<.0001f);
    }
    assert(!alignkeys::placeFromFront(cFront,cFront+along*.10f,head,pitch,depth));
    assert(!alignkeys::placeFromFront(cFront,cFront+along*.25f,cFront+along*.6f,pitch,depth));
    auto inner=alignkeys::measure(cFront-along*(7*pitch),cFront+along*(7*pitch),cBack);
    assert(inner && inner->center.Distance(centre)<.0001f && std::abs(inner->depth-depth)<.0001f);
    auto octave=alignkeys::measure(cFront,cFront+along*(7*pitch),cBack);
    const auto lowerOctave=alignkeys::measure(cFront-along*(7*pitch),cFront,cBack);
    assert(octave && lowerOctave && octave->center.Distance(centre)<.0001f);
    assert(lowerOctave->center.Distance(centre)<.0001f);
    assert(!alignkeys::measure(cFront,cFront+along*(7*pitch),cBack+along*(3.5f*pitch)));
    alignkeys::adjust(*octave,0,0,0,0,.12f);
    const OVR::Vector3f turn{std::cos(octave->yaw),0,-std::sin(octave->yaw)};
    const OVR::Vector3f turnedPlayer{-turn.z,0,turn.x};
    assert((octave->center-turn*(2*octave->pitch)+turnedPlayer*(octave->depth/2)).Distance(cFront)<.0001f);
    alignkeys::adjust(*inner,.006f,-.011f,.0004f,.009f);
    const auto newCFront=inner->center-along*(2*inner->pitch)+player*(inner->depth/2);
    assert(newCFront.Distance(cFront+along*.006f-player*.011f)<.0001f);
    alignkeys::adjust(*inner,0,0,.10f,-.20f);
    assert(inner->pitch==alignkeys::maxPitch && inner->depth==alignkeys::minDepth);
  }
  using V=OVR::Vector3f;
  auto session=alignkeys::placeCorners({-.5170014f,0,0},{.5170014f,0,0},{0,.5f,.45f});
  assert(session && std::abs(43*session->pitch-1.0148f)<.00001f);
  assert(session->depth==.136f);
  alignkeys::Trim trim;
  for(int i=0;i<6;i++) {
      assert(!trim.update(*session,0,0,0,0));
      assert(trim.update(*session,1,0,0,1));
      assert(!trim.update(*session,1,0,0,1));
  }
  assert(session->center.Distance(V{.006f,.006f,-.068f})<.00001f);
  assert(session->pitch==alignkeys::nominalPitch && session->depth==alignkeys::nominalDepth);
  alignkeys::CornerFilter filter;
  for(int i=0;i<4;i++) assert(!filter.sample(centre));
  assert(filter.sample(centre));
  auto filtered=filter.sample(centre+V{.009f,0,0});
  assert(filtered && filtered->Distance(centre)<.0001f);
  assert(!filter.sample(centre+V{.03f,0,0}));
  filter.clear();
  for(int i=0;i<10;i++) assert(!filter.sample(centre+V{i*.006f,0,0}));
  V tip{.105f,.008f,.046f};
  auto error=alignkeys::indexDelta(tip,{},.1f);
  assert(error && std::abs(*error-.005f)<.00001f);
  assert(!alignkeys::indexDelta(tip,tip,.1f));
  assert(!alignkeys::indexDelta(tip,{},.2f));
  assert(!alignkeys::indexDelta({},V{.105f,.06f,.04f},.1f));
  assert(!alignkeys::validFront(centre,centre));
  for (float span : {14*pitch,42*pitch}) {
    const auto quick=alignkeys::quickPitch(span);
    assert(quick && std::abs(*quick-pitch)<.0001f);
  }
  assert(!alignkeys::quickPitch(.60f));
  assert(!alignkeys::fit(0,0,0,.3,yaw));
  assert(!alignkeys::fit(.3,0,0,.01,yaw));
  assert(!alignkeys::view(0,0,yaw));
  std::cout<<"Alignment OK: 361 headings, both corner orders, invalid corners, white and raised black key anchors, pinned size trim and three-point measurement\n";
}
