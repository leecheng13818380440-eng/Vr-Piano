#pragma once
#include "DeskKeys.h"
namespace desk {
struct PinchClick {
 bool down=false; int closeFrames=0,openFrames=0; double distance=1;
 void reset(){*this=PinchClick{};}
 bool update(const Palm& palm){
  auto& p=palm.joints.p;
  double span=std::max(.025,static_cast<double>(std::hypot(p[5].x-p[17].x,p[5].y-p[17].y)));
  distance=std::hypot(p[4].x-p[8].x,p[4].y-p[8].y)/span;
  if(!std::isfinite(distance)){reset();return false;}
  if(!down){openFrames=0;closeFrames=distance<.48?closeFrames+1:0;if(closeFrames>=2){down=true;closeFrames=0;return true;}}
  else{closeFrames=0;openFrames=distance>.68?openFrames+1:0;if(openFrames>=2){down=false;openFrames=0;return true;}}
  return false;
 }
};
}
