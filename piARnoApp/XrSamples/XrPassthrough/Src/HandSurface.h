#pragma once
#include "FingerDemo.h"
#include <algorithm>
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

    // Live hand shell. Reject missing or collapsed joints rather than bridging
    // an invalid fingertip to the origin. The outline follows the same pose.
    void glove(const V* p,const bool* valid,V eye,bool outline,float intensity) {
        for(int j:{1,7,12,17,22}) if(!valid[j]) return;
        const size_t first=vertices.size()/3;
        const float distance=(p[12]-eye).Length();
        const float pad=outline?std::clamp(distance*.0034f,.0011f,.0023f):0.f;
        recital(p,nullptr,0,eye,false,0,pad,valid);
        if(first==vertices.size()/3) return;
        const V axis=((p[7]+p[12]+p[17]+p[22])*.25f-p[1]).Normalized();
        for(size_t i=first;i<vertices.size()/3;++i) {
            V v{vertices[3*i],vertices[3*i+1],vertices[3*i+2]};
            float fade=std::clamp(((v-p[1]).Dot(axis)+.082f)/.092f,0.f,1.f);
            fade=fade*fade*(3-2*fade);
            const float rim=std::clamp((float(colors[4*i+3])-142.f)/90.f,0.f,1.f);
            colors[4*i]=outline?240:176;
            colors[4*i+1]=outline?247:189;
            colors[4*i+2]=outline?255:201;
            colors[4*i+3]=uint8_t(std::clamp((outline?168.f:42.f+32.f*rim)*intensity*fade,0.f,245.f));
        }
    }

    // Smooth teaching mesh. The wrist cuff and trail follow recorded landmarks.
    void recital(const V* p,const V* trail,int trailLength,V eye,bool left,unsigned pressed=0,float pad=0,const bool* valid=nullptr) {
        camera=eye;
        glass=true;
        shell=pad;
        const V tint=left ? V{248,173,204} : V{119,192,252};
        const V band=left ? V{253,130,189} : V{112,201,255};
        const V w=p[1];
        const V m=(p[7]+p[12]+p[17]+p[22])*.25f;
        V axis=m-w, span=p[22]-p[7];
        if(axis.LengthSq()<1e-6f || axis.Cross(span).LengthSq()<1e-9f) { glass=false; shell=0; return; }
        V n=axis.Cross(span).Normalized();
        V u=n.Cross(axis).Normalized();
        float half=std::clamp(span.Length()*.5f+.009f,.028f,.054f);
        // Short tapered forearm, fading towards the player.
        const V back=-axis.Normalized();
        ring(w+back*.092f,u*.032f,n*.024f,tint,8,false);
        ring(w+back*.055f,u*.029f,n*.020f,tint,55);
        ring(w+back*.012f,u*.026f,n*.016f,tint,115);
        ring(w,u*.026f,n*.016f,tint,122);
        ring(w+axis*.35f,u*(half*.83f),n*.017f,tint,130);
        ring(w+axis*.77f,u*half,n*.015f,tint,140);
        ring(m,u*half,n*.0105f,tint,147);
        ring(m+axis*.11f,u*(half*.73f),n*.002f,tint,125);
        if(!valid || valid[2]) link(w+axis*.25f,p[2],.017f,.012f,tint,140);
        for(int f=0;f<5;++f) {
            int root=2+5*f;
            if(valid) {
                bool ok=true;
                for(int j=root;j<=root+3;++j) {
                    if(!valid[j]) {ok=false;break;}
                    if(j>root) {
                        float d=(p[j]-p[j-1]).LengthSq();
                        if(d<1e-8f || d>.009f) ok=false;
                    }
                }
                if(!ok) continue;
            }
            const float radius=f==0?.0108f:(f==4?.0073f:.0089f);
            V start=(p[root+1]-p[root]).Normalized();
            V across=n.Cross(start);
            if(across.LengthSq()<1e-6f) across=u;
            across.Normalize();
            auto section=[&](V c,V tangent,float r,bool join=true) {
                V a=tangent.Cross(across);
                if(a.LengthSq()<1e-9f) return;
                a.Normalize();
                across=a.Cross(tangent).Normalized();
                const bool active=(pressed & (1u<<f)) && (c-p[root+3]).LengthSq()<.000625f;
                ring(c,across*r,a*(r*.94f),active?(left?V{255,40,121}:V{17,144,255}):tint,active?250:116,join);
            };
            section(p[root]-start*radius,start,.001f,false);
            for(int j=0;j<4;++j) {
                V t=p[root+std::min(3,j+1)]-p[root+std::max(0,j-1)];
                section(p[root+j],t,radius*(1.f-j*.085f));
            }
            const V end=(p[root+3]-p[root+2]).Normalized();
            section(p[root+3]+end*(radius*.48f+pad*.6f),end,radius*.54f);
            section(p[root+3]+end*(radius*.73f+pad),end,.0006f);
        }
        glass=false;
        shell=0;
        if(valid) return;
        ring(w+back*.006f,u*.027f,n*.017f,band,185,false);
        ring(w+back*.003f,u*.028f,n*.018f,band,250);
        ring(w-back*.002f,u*.028f,n*.018f,band,250);
        ring(w-back*.005f,u*.027f,n*.017f,band,185);
        wristPath(trail,trailLength,left);
    }

    void wristPath(const V* trail,int trailLength,bool left) {
        const V band=left ? V{253,130,189} : V{112,201,255};
        for(int i=1;i<trailLength;++i) {
            float a=1.f-float(i)/trailLength;
            link(trail[i-1],trail[i],.0007f+a*.0019f,.0006f+a*.0019f,band,int(96*a*a));
        }
    }

private:
    float shell=0;
    bool glass=false;
    V camera{};

    static constexpr int sides=12;
    void ring(V center, V a, V b, V tint, int alpha, bool join=true) {
        const int start = int(vertices.size()/3);
        for (int k=0; k<sides; ++k) {
            const float t = 6.2831853f*k/sides;
            V delta = a*cosf(t)+b*sinf(t);
            V n = delta.Normalized();
            V v = center+delta+n*shell;
            float light = .77f+.21f*n.y+.09f*n.z-.06f*n.x;
            vertices.insert(vertices.end(), {v.x,v.y,v.z});
            float rim=0;
            if (glass) {
                const V view=camera-v;
                const float facing=fabsf(n.Dot(view))/std::max(.001f,view.Length());
                rim=std::pow(std::max(0.f,1.f-facing),2.f);
            }
            for (float c : {tint.x,tint.y,tint.z})
                colors.push_back(uint8_t(std::min(255.f,c*light+14.f+rim*104.f)));
            colors.push_back(uint8_t(std::min(255.f,alpha+rim*91.f)));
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
