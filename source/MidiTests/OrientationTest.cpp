#include "../XrSamples/XrPassthrough/Src/Alignment.h"
#include <cassert>
#include <iostream>
int main(){
  float yaw=0;
  for(int d=-180;d<=180;d++){
    float a=d*3.14159265f/180, s=std::sin(a),c=std::cos(a);
    assert(alignkeys::view(-s,-c,yaw) && std::cos(yaw-a)>.9999);
    for(float span:{.6f,-.6f}){
      assert(alignkeys::fit(span*c,-span*s,.4f*s,.4f*c,yaw));
      assert(std::cos(yaw-a)>.9999);
    }
  }
  assert(!alignkeys::fit(0,0,0,.3,yaw));
  assert(!alignkeys::fit(.3,0,0,.01,yaw));
  assert(!alignkeys::view(0,0,yaw));
  std::cout<<"Orientation OK: 361 headings, both hand orders, invalid poses\n";
}
