#pragma once
#include "OVR_Math.h"
#include <array>
#include <optional>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <string>

namespace handfit {
using Joints = std::array<std::optional<OVR::Vector3f>,26>;
struct Pose {
    // Metres in piano coordinates. Bend is chain length minus chord.
    struct Digit { float x, y, z, bend, distal; };
    std::array<Digit,5> digits{};
    float base = 0;
    bool valid = false;
};

inline Pose pose(const Joints& j) {
    Pose out;
    for (const auto& point : j)
        if (!point || !std::isfinite(point->x) || !std::isfinite(point->y) ||
            !std::isfinite(point->z)) return {};
    out.base = (j[0]->y + j[1]->y)*.5f;
    for (int f=0; f<5; ++f) {
        const int end = 5+5*f, first = f ? end-4 : 2;
        float length=0;
        for (int k=first; k<end; ++k) length += (*j[k+1]-*j[k]).Length();
        if (length < .025f || length > .26f) return {};
        const auto& p = *j[end];
        out.digits[f] = {p.x,p.y,p.z,length-(p-*j[first]).Length(),
                         (p.y+j[end-1]->y+j[end-2]->y)/3.f};
    }
    out.valid=true;
    return out;
}

struct Stroke {
    struct Digit { float x=0,y=0,z=0,drop=0,flex=0; };
    std::array<Digit,5> d{};
    // Average the approach and landing separately to suppress isolated spikes.
    template<class Frames, class Key>
    static std::optional<Stroke> measure(const Frames& frames, double hit, const Key& key, double window=.070) {
        Stroke pre, post;
        int a=0,b=0;
        double last=-1;
        for (const auto& frame : frames) {
            const double t=frame.time-hit;
            if (t < -.14 || t > window) continue;
            const auto& p=frame.pose;
            if (!p.valid) {
                if (t >= -.025) return {};
                continue;
            }
            if (t > -.045 && t < .005) continue;
            auto& group = t<0 ? pre : post;
            if (t<0) ++a; else { ++b; last=t; }
            for (int i=0;i<5;++i) {
                const auto& q=p.digits[i];
                auto& r=group.d[i];
                r.x+=q.x-key.x; r.y+=q.y; r.z+=q.z-key.z;
                r.drop+=.6f*q.y+.4f*q.distal-p.base;
                r.flex+=q.bend;
            }
        }
        if (a<2 || b<2 || last<.025) return {};
        for (int i=0;i<5;++i) {
            auto& r=post.d[i];
            r.x/=b; r.y/=b; r.z/=b;
            r.drop=pre.d[i].drop/a-r.drop/b;
            r.flex=r.flex/b-pre.d[i].flex/a;
        }
        return post;
    }

    template<class Key> bool plausible(int f,const Key& key) const {
        const auto& q=d[f];
        if (std::abs(q.x)>key.halfWidth+.005f || std::abs(q.z)>key.halfDepth+.009f ||
            q.y<-.025f || q.y>.065f || q.drop<.002f || q.drop>.085f) return false;
        int peers=0;
        for (int i=0;i<5;++i) if (i!=f) {
            if (q.drop-d[i].drop>.0015f) ++peers;
            if (std::abs(d[i].x)<key.halfWidth && d[i].drop>q.drop+.004f) return false;
        }
        return peers>=2;
    }
};

struct Profile {
    std::array<Stroke,5> strokes{};
    bool ready=false;
    bool read(const std::string& path) {
        std::ifstream in(path);
        std::string tag;
        if (!(in>>tag) || tag!="hand-v1") return false;
        Profile next;
        for (auto& s:next.strokes) for(auto& q:s.d) {
            if (!(in>>q.x>>q.y>>q.z>>q.drop>>q.flex)) return false;
            for(float n:{q.x,q.y,q.z,q.drop,q.flex})
                if (!std::isfinite(n) || std::abs(n)>.4f) return false;
        }
        for(int i=0;i<5;++i) if(next.strokes[i].d[i].drop<.002f) return false;
        *this=next; ready=true;
        return true;
    }
    bool write(const std::string& path) const {
        if (!ready || path.empty()) return false;
        std::ofstream out(path+".tmp");
        out<<"hand-v1\n";
        for(const auto& s:strokes) for(const auto& q:s.d)
            out<<q.x<<' '<<q.y<<' '<<q.z<<' '<<q.drop<<' '<<q.flex<<'\n';
        out.close();
        return out && std::rename((path+".tmp").c_str(),path.c_str())==0;
    }
    // Slow bounded update of the demonstrated digit and its neighbour movements.
    void blend(int finger,const Stroke& live) {
        auto& ref=strokes[finger-1];
        for (int i=0;i<5;++i) {
            auto& r=ref.d[i];
            const auto& p=live.d[i];
            auto adjust=[](float& a,float b) { a+=.08f*std::clamp(b-a,-.010f,.010f); };
            if (i==finger-1) {
                adjust(r.x,p.x); adjust(r.y,p.y); adjust(r.z,p.z); adjust(r.flex,p.flex);
            }
            adjust(r.drop,p.drop);
        }
    }
    // Compare with every demonstrated digit, never use the lesson's answer.
    template<class Key> int infer(const Stroke& live,const Key& key, bool* confident=nullptr) const {
        if (confident) *confident=false;
        if (!ready) return 0;
        float best=1000,second=1000;
        int winner=-1;
        for (int f=0;f<5;++f) {
            const auto& ref=strokes[f];
            const auto& p=live.d[f]; const auto& r=ref.d[f];
            float cost=std::abs(p.x-r.x)/.009f+std::abs(p.y-r.y)/.022f+
                       std::abs(p.z-r.z)/.035f+std::abs(p.flex-r.flex)/.009f;
            for (int i=0;i<5;++i) {
                // Relative movement captures the user's neighbouring finger coupling.
                const float delta=(p.drop-live.d[i].drop)-(r.drop-ref.d[i].drop);
                cost+=std::min(1.f,std::abs(delta)/.025f);
            }
            if(cost<best){second=best;best=cost;winner=f;}
            else second=std::min(second,cost);
        }
        if(winner<0 || best>5.f || second-best<1.f || !live.plausible(winner,key)) return 0;
        if (confident) *confident=best<3.2f && second-best>1.8f &&
            std::abs(live.d[winner].x)<key.halfWidth*.75f && live.d[winner].drop>.005f;
        return winner+1;
    }
};
} // namespace handfit
