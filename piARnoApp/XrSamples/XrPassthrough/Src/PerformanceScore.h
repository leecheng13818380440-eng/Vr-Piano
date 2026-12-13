#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

// Seconds in the source performance, independent of the headset refresh rate.
namespace scoreview {
struct Note {
    double start,end;
    int midi,side; // -1 unknown, 0 left, 1 right, 2 track without hand metadata
};
struct Timeline {
    std::vector<Note> notes;
    double length=0;
    void clear() {notes.clear(); length=0;}
    void add(double a,double b,int midi,int side) {
        if(midi<21 || midi>108 || !(b>a)) return;
        notes.push_back({a,b,midi,side});
        length=std::max(length,b);
    }
    template<class Clip> void capture(const Clip& clip) {
        clear();
        std::array<size_t,128> held{};
        for(size_t i=0;i<clip.frames.size();++i) {
            const auto& f=clip.frames[i];
            for(int k=21;k<=108;++k) {
                if(!f.keys[k]) { held[k]=0; continue; }
                if(!held[k]) {
                    int digit=f.finger[k];
                    add(i/Clip::fps,(i+1)/Clip::fps,k,!digit?-1:digit<=5?0:1);
                    held[k]=notes.size();
                } else notes[held[k]-1].end=(i+1)/Clip::fps;
            }
        }
        length=clip.frames.size()/Clip::fps;
    }
};
using Ink=std::array<uint8_t,4>;
constexpr Ink dark{17,34,56,255}, paper{243,248,248,255}, rule{105,131,149,255},
    mint{87,236,206,255}, rose{255,96,158,255}, sky{63,206,255,255}, gold{255,202,91,255};
inline Ink accent(int side) {return side==0?rose:side==1?sky:side==2?mint:gold;}
inline int step(int midi) {
    constexpr int degree[]={0,0,1,1,2,3,3,4,4,5,5,6};
    return midi/12*7+degree[midi%12]-35; // C4 = 0
}
inline bool sharp(int midi) {return step(midi)==step(midi-1);}
struct Window {
    double start,now;
    explicit Window(double t):start(std::floor(t/3.2)*3.2-.28),now(t) {}
    float x(double t) const {return -313.f+float(t-start)*155.f;}
    bool active(const Note& n) const {return n.start<=now && now<n.end;}
};

// One dynamic indexed batch. Coordinates in millimetres on each panel.
struct Drawing {
    std::vector<float> vertices;
    std::vector<uint8_t> colors;
    std::vector<uint16_t> indices;
    float z=0;
    void clear() {vertices.clear();colors.clear();indices.clear();z=0;}
    void point(float x,float y,Ink c) {
        vertices.insert(vertices.end(),{.001f*x,.001f*y,.001f*z});
        colors.insert(colors.end(),c.begin(),c.end());
    }
    void line(float x,float y,float u,float v,float w,Ink c) {
        if(vertices.size()/3>65530) return;
        float dx=u-x,dy=v-y,len=std::hypot(dx,dy);
        if(len<.001f) return;
        float a=-dy*w/(2*len),b=dx*w/(2*len);
        int base=int(vertices.size()/3);
        point(x-a,y-b,c);point(u-a,v-b,c);point(u+a,v+b,c);point(x+a,y+b,c);
        for(int i:{0,1,2,0,2,3}) indices.push_back(uint16_t(base+i));
    }
    void box(float x,float y,float w,float h,Ink c) {line(x-w/2,y,x+w/2,y,h,c);}
    void oval(float x,float y,float w,float h,Ink c,float slant=0) {
        if(vertices.size()/3>65515) return;
        int base=int(vertices.size()/3);
        for(int i=0;i<16;++i) {
            const float t=i*.392699082f,a=w*std::cos(t);
            point(x+a,y+h*std::sin(t)+slant*a,c);
            if(i>=2) for(int k:{0,i-1,i}) indices.push_back(uint16_t(base+k));
        }
    }
    void card(float x,float y,float w,float h,float radius,Ink c) {
        box(x,y,w-2*radius,h,c);box(x,y,w,h-2*radius,c);
        for(int i:{-1,1}) for(int j:{-1,1})
            oval(x+i*(w/2-radius),y+j*(h/2-radius),radius,radius,c);
    }
    void path(float x,float y,const std::vector<std::array<float,2>>& p,float w) {
        for(size_t i=1;i<p.size();++i)
            line(x+p[i-1][0],y+p[i-1][1],x+p[i][0],y+p[i][1],w,dark);
    }
    void clefs() {
        path(-353,32,{{-4,-8},{-8,-3},{-7,3},{-2,7},{5,6},{10,1},{10,-6},{5,-12},
            {-3,-14},{-12,-10},{-15,-3},{-14,6},{-8,14},{4,24},{8,32},{7,39},{4,42},
            {0,37},{-2,30},{-1,20},{6,-21},{5,-26},{1,-29},{-5,-28},{-7,-25}},3.3f);
        oval(-359,8,3.6f,3.6f,dark);
        path(-354,-22,{{-10,0},{-8,6},{-3,10},{4,10},{9,6},{10,0},{8,-8},{3,-15},{-4,-20},{-12,-24}},3.8f);
        oval(-363,-23,4.7f,4.7f,dark);
        for(int i:{-1,1}) oval(-337,-22+i*5,2,2,dark);
    }
    void blendSlider(int percent,bool active) {
        const float x=116+1.56f*std::clamp(percent,0,100);
        z=1;
        box(194,153,156,5,{96,100,154,255});
        z=2;
        box((116+x)/2,153,x-116,5,mint);
        box(178.4f,153,1.6f,10,{169,191,214,255});
        z=3;
        oval(x,153,active?10:8,active?10:8,active?mint:paper);
        z=4;
        oval(x,153,3.5f,3.5f,dark);
    }
    void staff(const Timeline& song,double now) {
        clear();
        Window win(now);
        card(0,0,806,344,19,dark);
        z=1;card(0,0,790,271,12,paper);
        z=2;
        for(int base:{-52,22}) for(int j=0;j<5;++j) box(0,base+10*j,762,1.25f,rule);
        box(-381,5,1.8f,114,dark);
        clefs();
        float cursor=win.x(now);
        box(cursor,0,13,263,{217,206,255,255});
        z=3;box(cursor,0,2.6f,263,{104,65,225,255});
        oval(cursor,129,5,5,{104,65,225,255});
        float progress=float(std::clamp(now/std::max(.001,song.length),0.,1.));
        box(0,-133,766,3,{188,208,218,255});
        box(-383+383*progress,-133,766*progress,3,mint);
        // At a page turn a still-sounding note stays at the cursor.
        for(int pass=0;pass<2;++pass) for(const auto& n:song.notes) {
            const bool on=win.active(n);
            if(on!=bool(pass)) continue;
            float x=win.x(n.start);
            if(on && x< -313) x=cursor;
            if(x< -313 || x>370) continue;
            int d=step(n.midi);
            bool upper=n.midi>=60;
            int pos=upper?d-2:d+10;
            float base=upper?22:-52,y=base+5*pos;
            z=on?6:4;
            Ink ink=on?dark:n.end<=now?Ink{138,158,173,255}:dark;
            for(int k=-2;k>=pos;k-=2) box(x,base+5*k,20,1.5f,ink);
            for(int k=10;k<=pos;k+=2) box(x,base+5*k,20,1.5f,ink);
            float dir=pos<4?1:-1;
            line(x+dir*5,y,x+dir*5,y+dir*24,1.9f,ink);
            if(sharp(n.midi)) {
                for(int j:{-1,1}) {
                    box(x-14+j*2.4f,y,1.5f,17,ink);
                    line(x-19,y+j*3-1,x-9,y+j*3+1,2,ink);
                }
            }
            if(on) oval(x,y,10,8,accent(n.side));
            z+=1;
            oval(x,y,6.3f,4.6f,ink,.23f);
        }
    }
    static constexpr float runway=330, horizon=2.4f;
    template<class KeyX> void waterfall(const Timeline& song,double now,KeyX keyX) {
        clear();
        box(0,0,1010,3,mint);
        for(auto& n:song.notes) {
            if(n.midi<28 || n.midi>100 || n.end<=now || n.start>=now+horizon) continue;
            float x=keyX(n.midi),lo=float(std::max(0.,n.start-now))*runway/horizon;
            float hi=std::min(runway,float(n.end-now)*runway/horizon);
            float h=hi-lo;
            if(h<.5f) continue;
            float w=sharp(n.midi)?10:14;
            Ink c=accent(n.side);
            z=1;box(x,lo+h/2,w+1,h,dark);
            z=2;box(x,lo+h/2,w-1,h,c);
            z=3;box(x,lo+std::min(h,3.f)/2,w,std::min(h,3.f),n.start<=now?mint:paper);
        }
    }
};
}
