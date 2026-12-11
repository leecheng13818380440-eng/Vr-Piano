#include "../XrSamples/XrPassthrough/Src/Alignment.h"
#include <cassert>
#include <iostream>
int main(){
  float yaw=0;
  constexpr float pitch=.0241f, depth=.149f;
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
    const auto left=front-along*(21*pitch), right=front+along*(21*pitch);
    const auto measured=alignkeys::measure(left,right,back);
    assert(measured && std::cos(measured->yaw-a)>.9999);
    assert(measured->center.Distance(centre)<.0001f);
    assert(std::abs(measured->pitch-pitch)<.0001f && std::abs(measured->depth-depth)<.0001f);
    assert(!alignkeys::measure(right,left,back));
    assert(!alignkeys::measure(left,right,back+along*.065f));
    assert(!alignkeys::measure(left,right,front));
    assert(!alignkeys::measure(left,right+OVR::Vector3f{0,.04f,0},back));
  }
  assert(!alignkeys::validFront(centre,centre));
  for (float span : {14*pitch,42*pitch}) {
    const auto quick=alignkeys::quickPitch(span);
    assert(quick && std::abs(*quick-pitch)<.0001f);
  }
  assert(!alignkeys::quickPitch(.60f));
  assert(!alignkeys::fit(0,0,0,.3,yaw));
  assert(!alignkeys::fit(.3,0,0,.01,yaw));
  assert(!alignkeys::view(0,0,yaw));
  std::cout<<"Alignment OK: 361 headings, both hand orders, measured key pitch and depth, invalid anchors\n";
}
