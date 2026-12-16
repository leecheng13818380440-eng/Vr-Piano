#pragma once
#include <algorithm>
#include <array>
#include <bitset>
#include <string>
#include <cmath>
#include <cstdint>
#include <vector>

// Seconds in the source performance, independent of the headset refresh rate.
namespace scoreview {
struct Note {
    double start,end;
    int midi,side; // -1 unknown, 0 left, 1 right, 2 track without hand metadata
    int finger=0;
};
struct Timeline {
    std::vector<Note> notes;
    double length=0;
    double beat=.5,origin=0;
    double bpm() const {return 60./beat;}
    void clear() {notes.clear(); length=origin=0;beat=.5;}
    // A practice pulse, not a claim about the published metre or tempo.
    void estimate() {
        if(notes.empty())return;
        std::vector<double> times;
        for(auto& n:notes)times.push_back(n.start);
        std::sort(times.begin(),times.end());
        origin=times.front();
        std::vector<double> gaps;
        double last=origin;
        for(double t:times)if(t-last>.060){
            if(t-last<2)gaps.push_back(t-last);
            last=t;
        }
        if(gaps.empty())return;
        std::sort(gaps.begin(),gaps.end());
        beat=gaps[gaps.size()/2];
        while(beat<.36)beat*=2;
        while(beat>.72)beat*=.5;
    }
    void add(double a,double b,int midi,int side,int finger=0) {
        if(midi<21 || midi>108 || !(b>a)) return;
        notes.push_back({a,b,midi,side,finger});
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
                    add(i/Clip::fps,(i+1)/Clip::fps,k,!digit?-1:digit<=5?0:1,digit?(digit-1)%5+1:0);
                    held[k]=notes.size();
                } else notes[held[k]-1].end=(i+1)/Clip::fps;
            }
        }
        length=clip.frames.size()/Clip::fps;
        estimate();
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
struct Cues {
    float intensity=1;
    std::bitset<128> targets,partial,wrong;
};
// Label only complete major/minor triads, allowing inversions and octaves.
inline std::string triad(const std::bitset<128>& keys) {
    if(keys.count()<3) return {};
    unsigned mask=0;
    for(int k=0;k<128;++k) if(keys[k]) mask|=1u<<(k%12);
    constexpr const char* roots[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    for(int k=0;k<12;++k) for(int third:{3,4})
        if(mask==((1u<<k)|(1u<<((k+third)%12))|(1u<<((k+7)%12))))
            return std::string(roots[k])+(third==3?"m":"");
    return {};
}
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
    // Non-overlapping rounded fill and optional edge. Overlapping primitives
    // would leave dark seams on the translucent passthrough layer.
    void glass(float x,float y,float w,float h,float radius,Ink top,Ink bottom,
               Ink edge={},float border=0) {
        if(w<=0 || h<=0 || vertices.size()/3>65468) return;
        radius=std::min(radius,.5f*std::min(w,h));
        border=std::min(border,radius);
        constexpr int n=28;
        const int start=int(vertices.size()/3);
        auto tint=[&](float a) {
            Ink out{};
            for(int i=0;i<4;++i) out[i]=uint8_t(top[i]*a+bottom[i]*(1-a)+.5f);
            return out;
        };
        point(x,y,tint(.5f));
        for(int ring=0;ring<=(border>0?1:0);++ring) {
            float r=ring?radius:radius-border;
            for(int q=0;q<4;++q) for(int j=0;j<=6;++j) {
                const float a=(q+j/6.f)*1.570796327f;
                const float u=(q==0||q==3?1:-1)*(w/2-radius)+r*std::cos(a);
                const float v=(q<2?1:-1)*(h/2-radius)+r*std::sin(a);
                Ink col=tint(std::clamp(.5f+.75f*v/h-.25f*u/w,0.f,1.f));
                if(ring) {
                    // Opposing highlights on the curved rim.
                    const float light=std::sin(a)-.72f*std::cos(a);
                    col=edge;
                    col[3]=uint8_t(edge[3]*(.38f+.40f*light*light));
                    if(light<0) col[0]=uint8_t(col[0]*.78f);
                }
                point(x+u,y+v,col);
            }
        }
        for(int i=0;i<n;++i) {
            int l=start+1+i,r=start+1+(i+1)%n;
            for(int k:{start,l,r}) indices.push_back(uint16_t(k));
            if(border>0) for(int k:{l,l+n,r+n,l,r+n,r}) indices.push_back(uint16_t(k));
        }
    }
    void card(float x,float y,float w,float h,float radius,Ink c) {
        glass(x,y,w,h,radius,c,c);
    }
    void slate(float w,float h,float radius) {
        glass(0,0,w,h,radius,{71,97,134,172},{12,22,44,204},{249,254,255,254},2.4f);
        z=.1f;
        glass(0,0,w-6,h-6,radius-3,{178,231,255,22},{97,86,195,10},{162,217,255,108},3.f);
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
    // Small vector numerals, independent of the headset font atlas.
    void number(int value,float x,float y,float h,Ink ink) {
        constexpr int codes[]={63,6,91,79,102,109,125,7,127,111};
        if(value>=10)number(value/10,x-h*.82f,y,h,ink);
        int bits=codes[value%10];
        float w=h*.29f;
        for(int j=0;j<3;j++)if(bits&(j==0?1:j==1?64:8))
            box(x,y+(1-j)*h*.5f,2*w+1,h*.14f,ink);
        for(int j=0;j<4;j++)if(bits&(j==0?32:j==1?2:j==2?16:4))
            box(x+(j%2?1:-1)*w,y+(j<2?1:-1)*h*.25f,h*.14f,h*.5f,ink);
    }
    void staff(const Timeline& song,double now) {
        clear();
        Window win(now);
        slate(810,350,25);
        z=1;glass(0,0,790,271,16,{253,254,255,255},{224,237,249,255},{255,255,255,255},1.4f);
        z=2;
        for(int base:{-52,22}) for(int j=0;j<5;++j) box(0,base+10*j,762,1.25f,rule);
        box(-381,5,1.8f,114,dark);
        clefs();
        const double bar=4*song.beat;
        int measure=std::max(0,int(std::floor((now-song.origin+1e-8)/bar)));
        int first=measure-measure%2;
        double begin=song.origin+first*bar;
        auto pageX=[&](double t){return -292.f+float((t-begin)/bar)*326.f;};
        for(int i=0;i<2;i++){
            float x=-302+326*i;
            box(x,5,1.8f,114,rule);
            number(first+i+1,x+18,125,9,rule);
            for(int j=1;j<4;j++) box(x+10+j*81.5f,5,1,9,{147,169,184,255});
        }
        box(365,5,1.8f,114,rule);
        float cursor=std::clamp(pageX(now),-300.f,361.f);
        box(cursor,0,14,263,{155,140,255,112});
        z=3;box(cursor,0,2.6f,263,{104,65,225,255});
        oval(cursor,129,5,5,{104,65,225,255});
        float progress=float(std::clamp(now/std::max(.001,song.length),0.,1.));
        box(0,-133,766,3,{188,208,218,255});
        box(-383+383*progress,-133,766*progress,3,{0,150,142,255});
        // At a page turn a still-sounding note stays at the cursor.
        float labelEnd[2][3]={{-400,-400,-400},{-400,-400,-400}};
        for(int pass=0;pass<2;++pass) for(const auto& n:song.notes) {
            const bool on=win.active(n);
            if(on!=bool(pass)) continue;
            if(n.start>=begin+2*bar-1e-8 || (!on && n.start<begin-1e-8))continue;
            float x=pageX(std::max(begin,n.start));
            x=std::min(x,366.f);
            if(n.finger>0 && n.finger<=5){
                int hand=n.side==0?0:1;
                for(int lane=0;lane<3;lane++)if(x-labelEnd[hand][lane]>=12){
                    number(n.finger,x,(hand?1.f:-1.f)*(86+lane*14),10,
                           hand?Ink{14,95,158,255}:Ink{164,44,94,255});
                    labelEnd[hand][lane]=x;
                    break;
                }
            }
            int d=step(n.midi);
            bool upper=n.midi>=60;
            int pos=upper?d-2:d+10;
            float base=upper?22:-52,y=base+5*pos;
            z=on?6:4;
            Ink ink=on?dark:n.end<=now?Ink{138,158,173,255}:dark;
            for(int k=-2;k>=pos;k-=2) box(x,base+5*k,20,1.5f,ink);
            for(int k=10;k<=pos;k+=2) box(x,base+5*k,20,1.5f,ink);
            float dir=pos<4?1:-1;
            const double beats=(n.end-n.start)/song.beat;
            float stem=x+dir*5,tip=y+dir*24;
            if(beats<3.5)line(stem,y,stem,tip,1.9f,ink);
            for(int f=0;f<(beats<.36?2:beats<.75?1:0);f++){
                float top=tip-dir*6*f;
                line(stem,top,stem+7,top-dir*5,2.3f,ink);
                line(stem+7,top-dir*5,stem+8,top-dir*9,1.6f,ink);
            }
            if(sharp(n.midi)) {
                for(int j:{-1,1}) {
                    box(x-14+j*2.4f,y,1.5f,17,ink);
                    line(x-19,y+j*3-1,x-9,y+j*3+1,2,ink);
                }
            }
            if(on) oval(x,y,10,8,accent(n.side));
            z+=1;
            oval(x,y,6.3f,4.6f,ink,.23f);
            if(beats>=1.5)oval(x,y,3.9f,2.2f,paper,.23f);
        }
    }
    static constexpr float runway=330, horizon=2.4f;
    void compact(bool slider,int percent,bool adjusting) {
        clear();
        glass(0,134,810,80,38,{60,89,129,183},{10,19,41,212},{250,253,255,255},2.5f);
        z=.2f;
        glass(0,134,802,72,34,{204,238,255,28},{107,105,218,10},{172,221,255,130},2);
        if(slider) blendSlider(percent,adjusting);
    }
    void fadeStrip(float x,float y,float width,float end,Ink nearInk,Ink farInk) {
        if(vertices.size()/3>65530 || end<=y) return;
        int i=int(vertices.size()/3);
        point(x-width/2,y,nearInk); point(x+width/2,y,nearInk);
        point(x+width/2,end,farInk); point(x-width/2,end,farInk);
        for(int j:{0,1,2,0,2,3}) indices.push_back(uint16_t(i+j));
    }
    void bloom(float x,Ink ink) {
        if(vertices.size()/3>65510) return;
        const int base=int(vertices.size()/3);
        point(x,0,ink);
        ink[3]=0;
        for(int j=0;j<=20;++j) {
            float a=j*.31415927f;
            point(x+19*std::cos(a),12*std::sin(a),ink);
            if(j) for(int k:{base,base+j,base+j+1}) indices.push_back(uint16_t(k));
        }
    }
    template<class KeyX,class Label>
    void waterfall(const Timeline& song,double now,KeyX keyX,Label label,
                   const std::bitset<128>* hits=nullptr,const Cues& cues={}) {
        clear();
        const float left=keyX(28)-10,right=keyX(100)+10;
        const float mid=(left+right)/2;
        fadeStrip(mid,0,right-left,runway,{8,18,43,88},{26,42,68,0});
        z=.15f;
        for(float y=float(.4-std::fmod(now,.4))*runway/horizon;y<runway;y+=runway/6)
            box(mid,y,right-left,1.1f,{220,238,255,uint8_t(84*(1-y/runway))});
        for(int k=36;k<=96;k+=12)
            fadeStrip(keyX(k),0,1.2f,runway,{201,230,255,139},{201,230,255,0});
        z=.4f;
        box(mid,0,right-left,4,{12,22,40,177});
        z=.6f;
        box(mid,0,right-left,1.4f,{205,240,255,231});
        std::bitset<128> glow;
        if(hits) glow=*hits;
        std::bitset<128> lit;
        std::array<Ink,128> hand{};
        for(auto& c:hand) c=gold;
        for(const auto& n:song.notes) {
            if(n.midi<28 || n.midi>100 || n.end<=now || n.start>=now+horizon) continue;
            float x=keyX(n.midi),lo=float(std::max(0.,n.start-now))*runway/horizon;
            float hi=std::min(runway,float(n.end-now)*runway/horizon);
            float h=hi-lo;
            if(!hits && n.start<=now) glow.set(n.midi);
            if(h<.5f) continue;
            bool black=sharp(n.midi);
            float w=black?11.f:17.f;
            Ink c=n.side==0?Ink{237,28,112,251}:n.side==1?Ink{0,130,244,251}:accent(n.side);
            if(!lit[n.midi] && lo<107) {
                lit.set(n.midi);
                hand[n.midi]=c;
                z=.76f;
                Ink wash=c;
                wash[3]=uint8_t(110*cues.intensity*(1-lo/107));
                fadeStrip(x,0,w,std::max(22.f,lo),wash,{c[0],c[1],c[2],0});
            }
            const float alpha=cues.intensity*std::clamp((runway-lo)/102.f,0.f,1.f);
            auto frost=[alpha](Ink ink) {ink[3]=uint8_t(ink[3]*alpha);return ink;};
            Ink tail=c;
            for(int i=0;i<3;++i) tail[i]=uint8_t(c[i]*.63f);
            tail[3]=222;
            z=black?1.4f:1;
            glass(x,lo+h/2,w,h,3.4f,frost(tail),frost(c),frost({244,253,255,255}),1.35f);
            z=2;
            // Catch light on the bevel without washing out the note name.
            if(h>8 && vertices.size()/3<65480) {
                box(x-w*.38f,lo+h*.52f,1.f,h-6,frost({197,237,255,118}));
                box(x+w*.38f,lo+h*.52f,.9f,h-6,frost({100,196,255,105}));
                box(x,hi-2,w-5,1.3f,frost({223,244,255,160}));
            }
            box(x,lo+std::min(h,2.f)/2,w-4,std::min(h,2.f),frost(paper));
            if(h>=11) {
                const bool two=n.finger && h>=22;
                label(n,x,lo+(two?16.f:std::min(h/2,9.f)),black?8.f:12.f,false);
                if(two) label(n,x,lo+5.7f,9.f,true);
            }
        }
        for(int k=28;k<=100;++k) {
            if(!glow[k] && !cues.targets[k] && !cues.partial[k] && !cues.wrong[k]) continue;
            const float x=keyX(k);
            z=2.4f;
            if(cues.wrong[k]) {
                bloom(x,{255,43,55,255});
                z=3;
                line(x-4,-4,x+4,4,2,paper);line(x-4,4,x+4,-4,2,paper);
            } else if(cues.partial[k]) {
                bloom(x,gold);
                z=3;
                box(x,0,10,2.5f,paper);
            } else if(glow[k]) {
                bloom(x,{16,255,103,255});
                z=3;
                line(x-5,0,x-1,-3,2,paper);line(x-1,-3,x+5,4,2,paper);
            } else {
                bloom(x,hand[k]);
                z=3;
                line(x-6,1,x,-4,2,paper);line(x,-4,x+6,1,2,paper);
            }
        }
    }
    template<class KeyX> void waterfall(const Timeline& song,double now,KeyX keyX) {
        waterfall(song,now,keyX,[](const Note&,float,float,float,bool){});
    }
};
}
