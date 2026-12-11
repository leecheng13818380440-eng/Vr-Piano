#pragma once
#include "FingerDemo.h"
#include "OVR_Math.h"
#include <vector>
#include <cmath>

// One indexed mesh for both hands. Sweep elliptical rings between tracked joints.
// The same builder accepts the independent demonstration pose in piano space.
struct HandSurface {
    using V = OVR::Vector3f;
    std::vector<float> vertices;
    std::vector<uint8_t> colors;
    std::vector<uint16_t> indices;
    void clear() { vertices.clear(); colors.clear(); indices.clear(); }

    void add(const V* p, const bool* valid, bool left, int highlight = 0, bool teacher = false) {
        const V tint = teacher ? V{124,143,170} : (left ? V{48,203,245} : V{255,158,59});
        const int alpha = teacher ? 160 : 115;
        if (valid[1] && valid[7] && valid[12] && valid[17] && valid[22]) {
            const V knuckles = (p[7]+p[12]+p[17]+p[22])*.25f;
            V span = p[22]-p[7];
            float half = clamp(span.Length()*.5f+.009f,.029f,.052f);
            V axis = knuckles-p[1];
            V normal = axis.Cross(span);
            if (normal.LengthSq() > 1e-10f) {
                normal.Normalize();
                V across = normal.Cross(axis).Normalized();
                // Fan out from the wrist, then round over the knuckles.
                ring(p[1]-axis*.08f, across*.001f, normal*.001f, tint, alpha, false);
                ring(p[1], across*(half*.68f), normal*.014f, tint, alpha);
                ring(p[1]+axis*.40f, across*(half*.89f), normal*.017f, tint, alpha);
                ring(p[1]+axis*.82f, across*half, normal*.014f, tint, alpha);
                ring(knuckles, across*half, normal*.010f, tint, alpha);
                ring(knuckles+axis*.10f, across*(half*.70f), normal*.001f, tint, alpha);
                if (valid[2]) link(p[1]+axis*.30f,p[2],.018f,.012f,tint,alpha);
            }
        }
        for (int f=0; f<5; ++f) {
            const int root = 2+5*f;
            const float size = f==0 ? .0105f : (f==4 ? .0074f : .0088f);
            const bool lit = f+1 == highlight;
            const V fingerTint = teacher ? FingerDemo::fingerTint(f+1) : tint;
            for (int j=root; j<root+3; ++j) {
                if (!valid[j] || !valid[j+1]) continue;
                float radius = size*(1.f-.098f*(j-root));
                link(p[j],p[j+1],radius,radius*.91f,fingerTint,
                     lit ? 248 : alpha + 10*(j-root));
            }
        }
    }

private:
    static constexpr int sides=12;
    void ring(V center, V a, V b, V tint, int alpha, bool join=true) {
        const int start = int(vertices.size()/3);
        for (int k=0; k<sides; ++k) {
            const float t = 6.2831853f*k/sides;
            V delta = a*cosf(t)+b*sinf(t);
            V v = center+delta;
            V n = delta.Normalized();
            float light = .77f+.21f*n.y+.09f*n.z-.06f*n.x;
            vertices.insert(vertices.end(), {v.x,v.y,v.z});
            for (float c : {tint.x,tint.y,tint.z})
                colors.push_back(uint8_t(std::min(255.f,c*light+14.f)));
            colors.push_back(uint8_t(alpha));
            if (!join) continue;
            const int i=start+k, next=start+(k+1)%sides;
            for (int id : {i-sides,next-sides,i, i,next-sides,next})
                indices.push_back(uint16_t(id));
        }
    }
    void link(V a, V b, float r, float s, V tint, int alpha) {
        V d=b-a;
        if (d.LengthSq()<1e-10f) return;
        d.Normalize();
        V u = d.Cross(fabsf(d.y)<.9f ? V{0,1,0} : V{1,0,0}).Normalized();
        V v = d.Cross(u);
        ring(a-d*r,u*.0001f,v*.0001f,tint,alpha,false);
        ring(a-d*(.68f*r),u*(.74f*r),v*(.74f*r),tint,alpha);
        ring(a,u*r,v*r,tint,alpha);
        ring(b,u*s,v*s,tint,alpha);
        ring(b+d*(.68f*s),u*(.74f*s),v*(.74f*s),tint,alpha);
        ring(b+d*s,u*.0001f,v*.0001f,tint,alpha);
    }
};
