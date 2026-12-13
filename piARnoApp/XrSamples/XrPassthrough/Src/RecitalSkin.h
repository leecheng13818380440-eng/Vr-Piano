#pragma once
#include "HandSurface.h"
#include "ChopinContacts.h"
#include <cstring>

// Animated, piano-relative surface samples. See assets/FurElise-NOTICE.txt.
class RecitalSkin {
    using V=OVR::Vector3f;
    static constexpr size_t count=2380, indices=4742*3;
    size_t frames=0;
    struct Hand {
        std::vector<uint16_t> triangles;
        const int16_t* xyz=nullptr;
    } hands[2];
    std::vector<V> positions, normals;
public:
    bool load(const void* bytes,size_t length,size_t samples=360) {
        frames=samples;
        if(!bytes || !frames || length!=4*(indices+frames*count*3)) return false;
        auto* p=static_cast<const uint8_t*>(bytes);
        for(auto& hand:hands) {
            hand.triangles.resize(indices);
            std::memcpy(hand.triangles.data(),p,indices*2);
            p+=indices*2;
            if(*std::max_element(hand.triangles.begin(),hand.triangles.end())>=count) return false;
            // Owned by Engine for the render lifetime. Only page in visible frames.
            hand.xyz=reinterpret_cast<const int16_t*>(p);
            p+=frames*count*6;
        }
        positions.resize(count);
        normals.resize(count);
        return true;
    }

    bool draw(HandSurface& mesh,int side,double cursor,const OVR::Matrix4f& model,V eye,unsigned pressed=0) {
        if(positions.empty()) return false;
        const auto& hand=hands[side];
        const double time=std::clamp(cursor,0.,double(frames-1));
        size_t frame=size_t(time);
        const float blend=float(time-frame);
        const auto* a=hand.xyz+frame*count*3;
        const auto* b=frame+1<frames ? a+count*3 : a;
        for(size_t i=0;i<count;++i) {
            V point;
            for(int j=0;j<3;++j) {
                int k=int(3*i)+j;
                point[j]=(a[k]+(int(b[k])-a[k])*blend)*.0001f;
            }
            positions[i]=model.Transform(point);
            normals[i]={0,0,0};
        }
        const auto base=mesh.vertices.size()/3;
        for(size_t i=0;i<indices;i+=3) {
            const auto* t=hand.triangles.data()+i;
            auto n=(positions[t[1]]-positions[t[0]]).Cross(positions[t[2]]-positions[t[0]]);
            for(int k=0;k<3;++k) {
                normals[t[k]]+=n;
                mesh.indices.push_back(uint16_t(base+t[k]));
            }
        }
        const V tint=side==0 ? V{246,183,122} : V{97,183,249};
        const V light=V{-.46f,.83f,-.31f}.Normalized();
        for(size_t i=0;i<count;++i) {
            const auto& v=positions[i];
            auto n=normals[i];
            if(n.LengthSq()>1e-17f) n.Normalize();
            const V view=eye-v;
            const float edge=std::clamp(1.f-std::abs(n.Dot(view))/std::max(.001f,view.Length()),0.f,1.f);
            const float rim=edge*edge;
            const float diffuse=.57f+.46f*std::max(0.f,n.Dot(light));
            float fade=1.f;
            if(i>=count-64) {
                constexpr float sleeve[]={.95f,.68f,.22f,0.f};
                fade=sleeve[(i-count+64)/16];
            }
            mesh.vertices.insert(mesh.vertices.end(),{v.x,v.y,v.z});
            const int digit=chopin::digits[side][i]-'0';
            if(digit && (pressed & (1u<<(digit-1)))) {
                const V accent=side==0 ? V{255,42,132} : V{10,248,230};
                for(float c:{accent.x,accent.y,accent.z})
                    mesh.colors.push_back(uint8_t(std::min(255.f,c*(.72f+.29f*diffuse)+rim*114.f)));
                mesh.colors.push_back(252);
                continue;
            }
            for(float c:{tint.x,tint.y,tint.z})
                mesh.colors.push_back(uint8_t(std::min(255.f,c*diffuse+17.f+rim*102.f)));
            mesh.colors.push_back(uint8_t((156.f+rim*79.f)*fade));
        }
        return true;
    }
};
