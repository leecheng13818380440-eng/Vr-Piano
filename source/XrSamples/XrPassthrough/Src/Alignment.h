#pragma once
#include <cmath>
namespace alignkeys {
// The player's side is local +Z. Either controller can be on the left.
inline bool fit(float dx,float dz,float toHeadX,float toHeadZ,float& yaw){
    float span=std::hypot(dx,dz);
    if(span<0.16f || span>1.8f) return false;
    float side=(dx*toHeadZ-dz*toHeadX)/span;
    if(std::abs(side)<0.065f)return false;
    if(side<0){dx=-dx;dz=-dz;}
    yaw=std::atan2(-dz,dx);
    return true;
}
inline bool view(float x,float z,float& yaw){
    if(std::hypot(x,z)<0.15f)return false;
    yaw=std::atan2(-x,-z);
    return true;
}
}
