#pragma once
#include "HandSurface.h"
#include "ChopinContacts.h"
#include <cstring>
#include <array>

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
// M81A v1. Neutral pose, then thumb through little finger contacts.
    // All mesh samples share the recorded topology. Move each to a common
    // keyboard frame before blending so the original piece cannot shift keys.
    static constexpr int tip[]={745,317,444,556,673};
    static constexpr int neutral[]={2539,14240};
    static constexpr int strike[][5]={{11885,7900,6920,2124,7886},{7993,7979,12870,8024,9935}};
    using Weights=std::array<float,5>;
    struct Bank {
        std::vector<Weights> influence;
        std::vector<V> rest,action[5][6];
    } bank[2];

    static V key(int h,int f) {
        constexpr float depth[]={.055f,.036f,.029f,.036f,.051f};
        return {(h?1.f:-1.f)*.0236f*f,.016f,depth[f]};
    }
    void prepare(int h) {
        auto& b=bank[h];
        if(!b.rest.empty()) return;
        auto& hand=hands[h];
        auto sample=[&](int frame,int i){
            auto p=hand.xyz+3*(count*frame+i);
            return V{float(p[0]),float(p[1]),float(p[2])}*.0001f;
        };
        // Smooth deformation across the webs, keeping the fingertip pads fixed.
        b.influence.resize(count);
        for(int i=0;i<int(count);++i) {
            int f=chopin::digits[h][i]-'1';
            if(f<0 || f>=5) continue;
            float d=(sample(neutral[h],i)-sample(neutral[h],tip[f])).Length();
            float t=std::clamp((.083f-d)/.068f,0.f,1.f);
            b.influence[i][f]=t*t*(3-2*t);
        }
        std::vector<Weights> sums(count);
        std::vector<int> degree(count);
        for(auto i:hand.triangles) ++degree[i];
        for(int pass=0;pass<10;++pass) {
            std::fill(sums.begin(),sums.end(),Weights{});
            for(int i=0;i<int(indices);i+=3) for(int j=0;j<3;j++){
                auto a=hand.triangles[i+j],c=hand.triangles[i+(j+1)%3];
                for(int f=0;f<5;++f) {
                    sums[a][f]+=b.influence[c][f];
                    sums[c][f]+=b.influence[a][f];
                }
            }
            for(int i=0;i<int(count);++i) if(degree[i])
                for(int f=0;f<5;++f)
                    b.influence[i][f]=.5f*b.influence[i][f]+.25f*sums[i][f]/degree[i];
            for(int f=0;f<5;++f) {b.influence[tip[f]]={};b.influence[tip[f]][f]=1;}
        }
        auto align=[&](std::vector<V>& out,int frame) {
            V shift{0,0,0},fix[5];
            for(int f=0;f<5;++f) {
                fix[f]=key(h,f)-sample(frame,tip[f]);
                shift+=fix[f]*.2f;
            }
            shift.y*=.32f;
            out.resize(count);
            for(int i=0;i<int(count);++i) {
                V v=sample(frame,i)+shift;
                for(int f=0;f<5;++f) v+=(fix[f]-shift)*b.influence[i][f];
                out[i]=v;
            }
        };
        align(b.rest,neutral[h]);
        for(int f=0;f<5;++f) for(int j=0;j<6;++j)
            align(b.action[f][j],strike[h][f]-5+j);
    }

    void adapt(int h,const V* joints,const OVR::Matrix4f& model) {
        prepare(h);
        auto& b=bank[h];
        const V origin=joints[15]-key(h,2);
        V base{origin.x,0,0},offset[5];
        float amount[5],total=0;
        int frame[5];
        for(int f=0;f<5;f++){
            V contact=joints[5*(f+1)];
            float y=f==0?.005f:.003f;
            float t=std::clamp(1.f-(contact.y-y)/.018f,0.f,1.f);
            amount[f]=t;
            total+=t;
            frame[f]=std::min(4,int(5*t));
            offset[f]=contact-base-key(h,f);
        }
        for(int i=0;i<int(count);++i) {
            V point=base+b.rest[i];
            for(int f=0;f<5;++f) {
                point+=offset[f]*b.influence[i][f];
                if(amount[f]<=0) continue;
                int k=frame[f];
                const auto& a=b.action[f][k][i];
                const auto& next=b.action[f][k+1][i];
                point+=(a+(next-a)*(5*amount[f]-k)-b.rest[i])*(.62f*amount[f]/std::max(1.f,total));
            }
            point.y=std::max(.0005f,point.y);
            positions[i]=model.Transform(point);
            normals[i]={0,0,0};
        }
    }
public:
    // Captures must use the same vertex order and connectivity as the fallback rig.
    bool compatible(const RecitalSkin& other) const {
        for(int h=0;h<2;++h) if(hands[h].triangles!=other.hands[h].triangles)return false;
        return frames && other.frames;
    }
    V samplePoint(int h,float time,int vertex) const {
        time=std::clamp(time,0.f,float(frames-1));
        size_t i=size_t(time),j=std::min(i+1,frames-1);
        auto a=hands[h].xyz+(count*i+vertex)*3,b=hands[h].xyz+(count*j+vertex)*3;
        V v;
        for(int k=0;k<3;++k)v[k]=(a[k]+(b[k]-a[k])*(time-i))*.0001f;
        return v;
    }
    struct Motion {
        const RecitalSkin* source=nullptr;
        float time=0,weight=0;
        V shift{0,0,0};
    };
    struct Blend {
        std::array<Motion,2> arcs{};
        std::array<float,5> lock{};
        std::array<V,5> contact{};
    };
    static constexpr unsigned strikeGold=0xffcd39;
    static constexpr unsigned demoColor(int side){return side?0x009fff:0xff297f;}
    static constexpr int fingertip(int f){return tip[f];}
    bool load(const void* bytes,size_t length,size_t samples=360) {
        for(auto& b:bank) b={};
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

    bool draw(HandSurface& mesh,int side,double cursor,const OVR::Matrix4f& model,V eye,unsigned pressed=0,
              const std::array<float,5>& approach={},const V* targets=nullptr,bool guide=false, float palmOpacity=-1.f,float tipOpacity=-1.f,bool demo=false,bool solidTutor=false,const Blend* motion=nullptr) {
        if(positions.empty() || (targets && frames!=16309)) return false;
        const auto& hand=hands[side];
        const double time=std::clamp(cursor,0.,double(frames-1));
        size_t frame=size_t(time);
        const float blend=float(time-frame);
        const auto* a=hand.xyz+frame*count*3;
        const auto* b=frame+1<frames ? a+count*3 : a;
        if(targets) {
            adapt(side,targets,model);
            if(motion)for(auto& m:motion->arcs)if(m.source&&m.weight>0){
                // Carry the recorded palm, wrist and unoccupied fingers together.
                // Ease into and out of the constraint; lock exactly while sounding.
                V pin[5]{};
                for(int f=0;f<5;++f)if(motion->lock[f]>0)
                    pin[f]=(motion->contact[f]-m.source->samplePoint(side,m.time,tip[f])-m.shift)*motion->lock[f];
                for(int i=0;i<int(count);++i){
                    V v=m.source->samplePoint(side,m.time,i)+m.shift;
                    for(int f=0;f<5;++f)if(motion->lock[f]>0)v+=pin[f]*bank[side].influence[i][f];
                    v.y=std::max(.0005f,v.y);
                    positions[i]+=(model.Transform(v)-positions[i])*m.weight;
                }
            }
        }
        else for(size_t i=0;i<count;++i) {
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
        // Same topology and fingertip landmarks as BakeContacts.py. Restrict
        // the falloff to the labelled finger so a crossing cannot light its neighbour.
        const bool contrast=palmOpacity>=0&&tipOpacity>=0;
        const V tint=contrast ? (side==0 ? V{239,92,155}:V{40,133,243})
                              : (side==0 ? V{248,173,204}:V{119,192,252});
        const V accent=contrast ? (side==0 ? V{248,12,88}:V{0,68,237})
                                : (side==0 ? V{255,40,121}:V{0,105,255});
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
            const bool down=digit && (pressed & (1u<<(digit-1)));
            const float level=down?1.f:digit?approach[digit-1]:0.f;
            float cap=0;
            if(level>0) {
                const float dist2=(v-positions[tip[digit-1]]).LengthSq();
                const float t=std::clamp((.002025f-dist2)/.001241f,0.f,1.f);
                cap=t*t*(3-2*t);
            }
            // Let the colour wrap over the nail when the pad faces the keys.
            const float weight=level*(.39f+.61f*cap);
            const float pigment=level*(.72f+.28f*cap);
            const float shine=rim*74.f+18.f*cap*cap*level;
            for(int j=0;j<3;++j) {
                float body=tint[j]*diffuse+20.f;
                float color=body+(accent[j]*(.82f+.18f*diffuse)-body)*pigment+shine;
                if(solidTutor){
                    // A shaded matte hand, with only the striking digit lit along its full length.
                    const V neutral{195,134,108};
                    const float lit=float((strikeGold>>(16-8*j))&255);
                    color=neutral[j]*diffuse+9.f+rim*26.f;
                    if(down)color=lit*(.63f+.28f*diffuse+.12f*cap)+rim*22.f+cap*11.f;
                }else if(demo){
                    // Tint the glass and its rim with the same hue as the key.
                    float key=float((demoColor(side)>>(16-8*j))&255);
                    float glass=key*(.27f+.20f*diffuse+.55f*edge)+5.f;
                    if(down)glass+=(key-glass)*(.42f+.58f*cap);
                    color=glass+rim*(down?0.f:58.f);
                }
                mesh.colors.push_back(uint8_t(std::clamp(color,0.f,255.f)));
            }
            if(contrast){
                // Split by anatomical position, independently of which finger is active.
                float pad=0;
                if(digit){
                    float d=(v-positions[tip[digit-1]]).LengthSq();
                    float u=std::clamp((.000625f-d)/.000525f,0.f,1.f);
                    pad=u*u*(3-2*u);
                }
                if(solidTutor){
                    float alpha=palmOpacity+(tipOpacity-palmOpacity)*pad;
                    mesh.colors.push_back(uint8_t(255.f*std::clamp(alpha,0.f,1.f)+.5f));
                    continue;
                }
                float body=guide ? (digit?.34f:.23f)+.61f*rim+.16f*level
                                 : (digit?.72f:.57f)+.28f*rim;
                float end=guide ? .25f+.18f*rim+.75f*level : .52f+.18f*rim+.30f*level;
                if(demo){
                    body=(guide?.43f:.72f)+(guide?.54f:.28f)*edge;
                    if(down)body+=.19f*cap;
                    end=down?1.f:(guide?.20f:.36f)+.22f*rim;
                }
                float opacity=palmOpacity*body*(1-pad)+tipOpacity*end*pad;
                mesh.colors.push_back(uint8_t(255.f*std::clamp(opacity*fade,0.f,1.f)));
                continue;
            }
            const float baseAlpha=(digit?116.f:84.f)+rim*64.f;
            mesh.colors.push_back(uint8_t((baseAlpha+(252.f-baseAlpha)*weight)*fade));
        }
        return true;
    }
};
