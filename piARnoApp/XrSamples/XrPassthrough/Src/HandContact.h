#pragma once
#include "OVR_Math.h"
#include <algorithm>
#include <cmath>
#include <vector>

// World-space collision for the rendered glove only. Never move tracked joints.
struct HandContact {
    using V=OVR::Vector3f;
    V center{},right{},up{},normal{};
    float width=0,height=0,front=0;
    void set(const OVR::Matrix4f& pose,float halfWidth,float halfHeight,float face) {
        center=pose.Transform(V{0,0,0});
        right=pose.Transform(V{1,0,0})-center;
        up=pose.Transform(V{0,1,0})-center;
        normal=pose.Transform(V{0,0,1})-center;
        width=halfWidth*right.Length();height=halfHeight*up.Length();front=face*normal.Length();
        right.Normalize();up.Normalize();normal.Normalize();
    }
    bool atPanel(V tip) const {
        if(width<=0)return false;
        const V d=tip-center;
        return std::abs(d.Dot(right))<=width+.012f && std::abs(d.Dot(up))<=height+.012f &&
               d.Dot(normal)>=-.18f && d.Dot(normal)<=.085f;
    }
    V correction(const std::vector<float>& xyz,size_t first) const {
        if(width<=0)return {};
        float move=0;
        for(size_t i=first;i+2<xyz.size();i+=3) {
            const V d=V{xyz[i],xyz[i+1],xyz[i+2]}-center;
            // Include the outline shell and a margin for triangles across the edge.
            const float depth=front+.0025f-d.Dot(normal);
            if(depth<=move)continue;
            const float outside=std::max(std::abs(d.Dot(right))-width,std::abs(d.Dot(up))-height);
            const float t=std::clamp((outside-.006f)/.035f,0.f,1.f);
            move=std::max(move,depth*(1-t*t*(3-2*t)));
        }
        return normal*move;
    }
    static void shift(std::vector<float>& xyz,size_t first,V delta) {
        if(delta.LengthSq()==0)return;
        for(size_t i=first;i+2<xyz.size();i+=3) {
            xyz[i]+=delta.x;xyz[i+1]+=delta.y;xyz[i+2]+=delta.z;
        }
    }
};
