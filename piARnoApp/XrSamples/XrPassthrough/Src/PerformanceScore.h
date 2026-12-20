#pragma once
#include "MusicSymbols.h"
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
    struct Bar {
        double start,end;
        int top,bottom;
        std::vector<double> ticks;
        double units() const {return top*16./bottom;}
        double grid(double t) const {
            if(ticks.empty())return (t-start)/(end-start)*units();
            auto it=std::upper_bound(ticks.begin(),ticks.end(),t);
            int i=std::clamp(int(it-ticks.begin())-1,0,int(ticks.size())-2);
            return i+(t-ticks[i])/(ticks[i+1]-ticks[i]);
        }
    };
    std::vector<Bar> bars;
    bool twoFlats=false;
    double length=0;
    double beat=.5,origin=0;
    double bpm() const {return 60./beat;}
    void clear() {twoFlats=false;bars.clear();notes.clear(); length=origin=0;beat=.5;}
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
    template<class Grid> void meter(const Grid& grid){
        bars.clear();
        for(size_t i=0;i+1<grid.size();){
            const auto& pulse=grid[i];
            auto end=std::min(grid.size()-1,i+size_t(pulse.numerator*16/pulse.denominator));
            if(end<=i) break;
            Bar bar{pulse.time,grid[end].time,pulse.numerator,pulse.denominator,{}};
            for(size_t j=i;j<=end;++j)bar.ticks.push_back(grid[j].time);
            bars.push_back(std::move(bar));
            i=end;
        }
        if(!bars.empty()){origin=bars.front().start;beat=4*(grid[1].time-origin);}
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
// Register anchors at successive Cs. Same pitch has the same hue in either staff.
inline Ink registerInk(int midi){
    constexpr Ink anchors[]={{105,85,202,255},{106,111,252,255},{45,165,249,255},
        {32,211,188,255},{172,218,84,255},{255,171,65,255},{255,110,83,255},{255,91,139,255}};
    int offset=std::clamp(midi-24,0,83),i=offset/12,t=offset%12;
    Ink c=anchors[i];
    for(int j=0;j<3;++j)c[j]=uint8_t((c[j]*(12-t)+anchors[i+1][j]*t+6)/12);
    return c;
}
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
    struct Attack {double ahead;std::bitset<128> keys;};
    std::array<Attack,12> upcoming{};
    size_t count=0;
    double rate=1;
    void prepare(double ahead,const std::bitset<128>& keys) {
        if(count<upcoming.size() && keys.any() && ahead>=0)
            upcoming[count++]={ahead,keys};
    }
    static constexpr float horizon=2.4f;
    template<class Practice>
    void follow(const Practice& practice,double cursor,double fps,double speed,size_t limit) {
        rate=speed;
        count=0;
        const bool waiting=practice.waiting(cursor);
        targets=waiting?practice.missing():std::bitset<128>{};
        for(size_t i=practice.completed()+waiting;i<limit && i<practice.count() && count<upcoming.size();++i){
            double ahead=(practice.onset(i)-cursor)/fps;
            if(ahead>=horizon)break;
            prepare(std::max(0.,ahead),practice.groupKeys(i));
        }
    }
    double seconds(size_t i) const {return upcoming[i].ahead/std::max(.01,rate);}
    // While an attack is waiting for MIDI, a repeat on that lane must
    // not add a second instruction to the existing press or hold signal.
    std::bitset<128> previewKeys() const {
        return count ? upcoming[0].keys & ~(targets|partial) : std::bitset<128>{};
    }
    float strength() const {
        if(!count) return 0;
        const double lead=upcoming[0].keys.count()>1?2.3:2.;
        // Fade in quickly, then hold steady even when strict mode stops the clock.
        return intensity*float(std::clamp((lead-seconds(0))/.18,0.,1.));
    }
    float secondStrength() const {
        if(count<2 || targets.any())return 0;
        const double gap=seconds(1)-seconds(0);
        if(gap<=0 || gap>.70)return 0;
        return .68f*intensity*float(std::clamp((1.45-seconds(1))/.18,0.,1.));
    }
    Ink previewInk() const {
        return upcoming[0].keys.count()>1?Ink{255,210,52,255}:Ink{34,255,218,255};
    }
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
    void glyph(int code,float x,float y,float size,Ink c=dark){
        auto g=notation::symbol(code);
        size_t start=vertices.size()/3;
        if(start+g.points>=65535)return;
        for(int i=0;i<g.points;i++)point(x+size*g.xy[2*i],y+size*g.xy[2*i+1],c);
        for(int j=0;j<g.count;j++)indices.push_back(uint16_t(start+g.tri[j]));
    }
    void digit(int value,float x,float y,float height,Ink ink=dark){
        if(value>=10)digit(value/10,x-height*.91f,y,height,ink);
        glyph(0xE080+value%10,x-height*(value%10==1?.33f:.44f),y,height/500,ink);
    }
    void clefs(){
        glyph(0xE050,-372,32,.04f);
        glyph(0xE062,-372,-22,.04f);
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
    // One system, two measures. All voices share the same beat-to-x mapping.
    void staff(const Timeline& song,double now) {
        clear();
        slate(810,350,25);
        z=1;card(0,0,790,271,16,{255,253,247,255});
        z=2;
        const Ink print{24,30,40,255}, faint{83,93,108,255};
        for(int base:{-52,22}) for(int j=0;j<5;++j) box(-2,base+10*j,750,1.05f,faint);
        box(-377,5,1.8f,114,print);
        for(int sign:{1,-1}) {
            float y=5;
            for(int j=1;j<=20;++j){
                float t=j/20.f;
                float x=-389+8*t+4*std::sin(t*6.283185f);
                float prev=t-.05f;
                line(-389+8*prev+4*std::sin(prev*6.283185f),y,x,5+sign*57*t,
                     1.4f+2.8f*std::abs(std::sin(6.283185f*t)),print);
                y=5+sign*57*t;
            }
        }
        clefs();
        const bool exact=!song.bars.empty();
        int first=0;
        if(exact){
            while(first+1<int(song.bars.size()) && now>=song.bars[first].end) ++first;
        }else first=std::max(0,int(std::floor((now-song.origin)/(4*song.beat))));
        const int system=first-first%2;
        const bool wide=exact && (song.bars[system].units()>16 ||
            (system+1<int(song.bars.size()) && song.bars[system+1].units()>16));
        if(!wide) first=system;
        if(song.twoFlats){
            for(float y:{42.f,-42.f}){
                glyph(0xE260,-341,y,.038f);
                glyph(0xE260,-331,y+15,.038f);
            }
        }
        auto signature=[&](float x,int top,int bottom){
            for(int y:{-32,42}){
                digit(top,x+(top>=10?7:0),y+10,17,print);
                digit(bottom,x,y-10,17,print);
            }
        };
        auto rest=[&](float x,float y,int units){
            glyph(units>=16?0xE4E3:units>=8?0xE4E4:units>=4?0xE4E5:units>=2?0xE4E6:0xE4E7,
                  x-5,y+(units>=16?10:0),.038f,print);
        };
        struct Chord {
            int slot,len=1,flags=0;
            float x,lo=200,hi=-200;
            std::vector<const Note*> notes;
        };
        float cursor=-270;
        for(int column=0;column<(wide?1:2);++column){
            const int index=first+column;
            if(exact && index>=int(song.bars.size())) break;
            double start=song.origin+index*4*song.beat;
            Timeline::Bar estimated{start,start+4*song.beat,4,4,{}};
            const auto& bar=exact?song.bars[index]:estimated;
            const int units=int(bar.units());
            float left=-318+column*346.f,right=wide?374:left+346;
            bool changed=column==0 || (exact && (bar.top!=song.bars[index-1].top || bar.bottom!=song.bars[index-1].bottom));
            if(changed) signature(left+12,bar.top,bar.bottom);
            float x0=left+(changed?45:18),dx=(right-x0-4)/units;
            auto xAt=[&](double unit){return x0+dx*float(unit);};
            z=2;
            box(right,5,1.6f,114,print);
            if(exact && index+1==int(song.bars.size()))box(right-5,5,3.5f,114,print);
            digit(index+1,left+20,119,11,faint);
            if(!column || now>=bar.start)cursor=xAt(std::clamp(bar.grid(now),0.,double(units)));
            for(int staffId:{0,1}){
                const float base=staffId?22:-52;
                std::vector<Chord> chords;
                auto degreeOf=[&](int midi){
                    return step(midi)+(song.twoFlats && (midi%12==3 || midi%12==10));
                };
                for(const auto& n:song.notes){
                    if(n.end<=bar.start+.02 || n.start>=bar.end-.003)continue;
                    const bool upper=n.side==0?n.midi>70:n.side==1?n.midi>=53:n.midi>=60;
                    if(upper!=bool(staffId))continue;
                    int slot=std::clamp(int(std::round(bar.grid(n.start))),0,units-1);
                    if(chords.empty() || chords.back().slot!=slot){
                        Chord chord{};chord.slot=slot;chord.x=xAt(slot);
                        chords.push_back(chord);
                    }
                    auto& chord=chords.back();
                    float y=base+5*(degreeOf(n.midi)+(staffId?-2:10));
                    chord.lo=std::min(chord.lo,y);chord.hi=std::max(chord.hi,y);
                    chord.notes.push_back(&n);
                    chord.len=std::max(chord.len,int(std::lround(bar.grid(n.end+(exact?.095:0))-slot)));
                }
                if(chords.empty()){rest((x0+right)*.5f,base+20,16);continue;}
                auto gap=[&](int a,int b){
                    while(a<b){
                        int span=b-a>=16?16:b-a>=8?8:b-a>=4?4:b-a>=2?2:1;
                        rest(xAt(a),base+20,span);
                        a+=span;
                    }
                };
                gap(0,chords.front().slot);
                for(size_t i=0;i<chords.size();++i){
                    auto& c=chords[i];
                    int next=i+1<chords.size()?chords[i+1].slot:units;
                    int span=next-c.slot;
                    int length=std::clamp(c.len,1,span);
                    if(!exact && span-length<=1 && span<=4) length=span;
                    for(int v:{16,12,8,6,4,3,2,1}) if(length>=v){c.len=v;break;}
                    c.flags=c.len==1?2:c.len<=3?1:0;
                    gap(c.slot+c.len,next);
                }
                const int pulse=bar.bottom==8 && bar.top%3==0?6:4;
                std::array<int,80> altered{};
                if(song.twoFlats)for(int k=0;k<80;++k)if(k%7==6 || k%7==2)altered[k]=-1;
                for(size_t i=0;i<chords.size();){
                    size_t end=i+1;
                    while(end<chords.size() && chords[end-1].flags && chords[end].flags &&
                          chords[end].slot/pulse==chords[i].slot/pulse &&
                          chords[end-1].slot+chords[end-1].len==chords[end].slot)++end;
                    float lo=200,hi=-200;
                    for(size_t j=i;j<end;j++){
                        lo=std::min(lo,chords[j].lo);hi=std::max(hi,chords[j].hi);
                    }
                    float dir=(lo+hi)*.5f<base+20?1.f:-1.f;
                    float beam=dir>0?hi+29:lo-29;
                    for(size_t j=i;j<end;j++){
                        auto& c=chords[j];
                        float stem=c.x+dir*5.4f;
                        z=4;
                        if(c.len<16)line(stem,dir>0?c.lo:c.hi,stem,beam,1.7f,print);
                        if(end==i+1 && c.flags)glyph(0xE240+(dir<0)+2*(c.flags-1),stem-.8f,beam,.037f,print);
                        for(int level=0;end!=i+1 && level<c.flags;++level){
                            float top=beam-dir*7*level;
                            if(j+1<end && chords[j+1].flags>level)
                                line(stem,top,chords[j+1].x+dir*5.4f,top,4.5f,print);
                            else if(j==i || chords[j-1].flags<=level)
                                line(stem,top,stem+(j==i?8:-8),top,4.5f,print);
                        }
                        int lane=0,previous=-100;
                        for(auto n:c.notes){
                            const int degree=degreeOf(n->midi);
                            int pos=degree+(staffId?-2:10);
                            float y=base+5*pos,x=c.x;
                            if(degree-previous==1)x+=dir*10;
                            previous=degree;
                            for(int k=-2;k>=pos;k-=2)box(x,base+5*k,18,1.4f,print);
                            for(int k=10;k<=pos;k+=2)box(x,base+5*k,18,1.4f,print);
                            int delta=degree!=step(n->midi)?-1:sharp(n->midi)?1:0;
                            if(altered[degree+35]!=delta){
                                glyph(0xE261+delta,x-16,y,.034f,print);
                                altered[degree+35]=delta;
                            }
                            auto tie=[&](float a,float b){
                                float last=y-dir*7;
                                for(int u=1;u<=10;++u){
                                    float t=u*.1f,v=y-dir*(7+16*t*(1-t));
                                    line(a+(b-a)*(u-1)*.1f,last,a+(b-a)*t,v,1.3f,print);
                                    last=v;
                                }
                            };
                            if(n->start<bar.start-.003)tie(x-15,x);
                            if(n->end>bar.end+.02)tie(x,right-1);
                            if(c.len==3 || c.len==6 || c.len==12)
                                oval(x+9,y+(pos%2==0?4:0),1.8f,1.8f,print);
                            bool active=n->start<=now && now<n->end;
                            z=5;
                            auto hue=registerInk(n->midi);
                            if(active)oval(x,y,9,7.4f,hue);
                            else {
                                for(int channel=0;channel<3;channel++)hue[channel]=uint8_t(hue[channel]*.53f);
                            }
                            z=6;glyph(c.len>=16?0xE0A2:c.len>=8?0xE0A3:0xE0A4,x-(c.len>=16?8.4f:5.9f),y,.04f,active?print:hue);
                            if(n->finger && lane<3 && n->start>=bar.start-.003){
                                float fy=staffId?std::max(83.f,std::max(c.hi,beam)+14):std::min(-73.f,std::min(c.lo,beam)-13);
                                digit(n->finger,c.x,std::clamp(fy+(staffId?1:-1)*lane*12,-118.f,116.f),9.6f,print);
                                ++lane;
                            }
                        }
                    }
                    i=end;
                }
            }
        }
        z=3;box(cursor,0,11,256,{154,131,255,94});
        box(cursor,0,2.2f,256,{104,65,225,210});
        float progress=float(std::clamp(now/std::max(.001,song.length),0.,1.));
        box(-383+383*progress,-133,766*progress,3,{0,150,142,255});
    }
    // White notes have a light rail. Sharps retain the hand hue around a dark core.
    void keyStripe(float x,float lo,float w,float h,bool black,float opacity) {
        if(h<5 || opacity<=0 || vertices.size()/3>65520)return;
        Ink stripe=black?Ink{4,10,23,235}:Ink{244,252,255,185};
        stripe[3]=uint8_t(stripe[3]*std::min(1.f,opacity));
        box(black?x:x-w*.34f,lo+h/2,black?w*.58f:1.65f,h-3,stripe);
    }
    static constexpr float runway=330, horizon=Cues::horizon;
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
                   const std::bitset<128>* hits=nullptr,const Cues& cues={},bool handColors=false,bool tipLabels=false,float lookAhead=Cues::horizon) {
        clear();
        const float left=keyX(28)-10,right=keyX(100)+10;
        const float mid=(left+right)/2;
        fadeStrip(mid,0,right-left,runway,{8,18,43,88},{26,42,68,0});
        z=.15f;
        auto pulse=[&](double time,bool down){
            if(time<=now || time>=now+lookAhead)return;
            float y=float(time-now)*runway/lookAhead;
            box(mid,y,right-left,down?1.6f:.9f,{220,238,255,uint8_t((down?115:62)*(1-y/runway))});
        };
        if(song.bars.empty()){
            const double beat=std::max(.1,song.beat);
            for(double t=song.origin+std::floor((now-song.origin)/beat)*beat;t<now+lookAhead;t+=beat)
                pulse(t,false);
        }else for(const auto& bar:song.bars){
            if(bar.start>=now+lookAhead)break;
            if(bar.end<=now)continue;
            const int stride=std::max(1,16/bar.bottom);
            for(size_t i=0;i+1<bar.ticks.size();i+=stride)pulse(bar.ticks[i],i==0);
        }
        for(int k=36;k<=96;k+=12)
            fadeStrip(keyX(k),0,1.2f,runway,{201,230,255,139},{201,230,255,0});
        // Link attacks behind their bars, never across successive melody notes.
        z=.34f;
        for(size_t i=0;i<cues.count;++i){
            const auto& a=cues.upcoming[i];
            if(a.keys.count()<2)continue;
            float y=float(a.ahead)*runway/lookAhead;
            if(y<3 || y>=runway)continue;
            Ink link=gold;
            link[3]=uint8_t(cues.intensity*(i?145:230)*std::min(1.f,(runway-y)/80));
            int prev=-1;
            for(int k=28;k<=100;++k)if(a.keys[k]){
                if(prev>=0){
                    auto l=handColors?rule:registerInk(prev),r=handColors?rule:registerInk(k);
                    l[3]=r[3]=link[3];
                    float center=(keyX(prev)+keyX(k))*.5f;
                    line(keyX(prev),y,center,y,i?1.6f:2.6f,l);
                    line(center,y,keyX(k),y,i?1.6f:2.6f,r);
                }
                prev=k;
            }
        }
        // An in-lane wash points to the key. Nothing travels ahead of the
        // note's actual leading edge, even on slow playback and repeated notes.
        const auto preview=cues.previewKeys();
        if(float t=cues.strength();t>0 && preview.any()) {
            const float y=float(cues.upcoming[0].ahead)*runway/lookAhead;
            Ink ink=cues.previewInk();
            ink[3]=uint8_t(82*t);
            z=.36f;
            for(int k=28;k<=100;++k) if(preview[k])
                fadeStrip(keyX(k),0,sharp(k)?5.f:7.f,y,ink,{ink[0],ink[1],ink[2],0});
        }
        z=.4f;
        box(mid,0,right-left,4,{12,22,40,177});
        z=.6f;
        box(mid,0,right-left,1.4f,{205,240,255,231});
        std::bitset<128> glow;
        if(hits) glow=*hits;
        std::bitset<128> lit,litCaption;
        std::array<Ink,128> hand{};
        for(auto& c:hand) c=gold;
        for(const auto& n:song.notes) {
            if(n.midi<28 || n.midi>100 || n.end<=now || n.start>=now+lookAhead) continue;
            float x=keyX(n.midi),lo=float(std::max(0.,n.start-now))*runway/lookAhead;
            float hi=std::min(runway,float(n.end-now)*runway/lookAhead);
            float h=hi-lo;
            if(!hits && n.start<=now) glow.set(n.midi);
            if(h<.5f) continue;
            bool black=sharp(n.midi);
            float w=black?11.f:17.f;
            Ink c=handColors?accent(n.side):registerInk(n.midi);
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
            keyStripe(x,lo,w,h,black,alpha);
            box(x,lo+std::min(h,2.f)/2,w-4,std::min(h,2.f),frost(paper));
            if(h>=11) {
                const bool two=n.finger && h>=24 && !(tipLabels&&lo<24);
                // Back the nearest labels with dark ink for bright passthrough.
                const float cy=lo+(two?17.f:std::min(h/2,9.f));
                if(lo<105 && !litCaption[n.midi]) {
                    litCaption.set(n.midi);
                    z=2.15f;
                    const float band=two?23.f:std::min(h-1,15.f);
                    box(x,lo+1+band/2,w-1,band,frost({5,14,37,192}));
                }
                label(n,x,cy,black?9.f:13.f,false);
                if(two) label(n,x,lo+6.f,10.f,true);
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
            } else if(glow[k]&&handColors) {
                bloom(x,hand[k]);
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
    // A separate horizontal plane leaves the judgement line and feedback unobscured.
    static float targetY(int midi) {return sharp(midi)?-16.f:-39.f;}
    template<class KeyX> void landing(const Cues& cues,KeyX keyX) {
        clear();
        // Pending notes survive short bars and the waiting clock. Stagger
        // sharps towards the fall line so neighbouring semitones stay distinct.
        if(cues.intensity>0 && cues.targets.any()) {
            Ink edge=cues.targets.count()>1?gold:mint;
            edge[3]=uint8_t(255*cues.intensity);
            Ink plate{5,15,34,uint8_t(250*cues.intensity)};
            for(int k=28;k<=100;++k) if(cues.targets[k]) {
                float x=keyX(k),y=targetY(k);
                z=1;
                glass(x,y,20,18,4,plate,plate,edge,1.85f);
                z=1.3f;
                line(x-5,y-10,x,y-14,2.7f,plate);
                line(x,y-14,x+5,y-10,2.7f,plate);
                z=1.5f;
                line(x-5,y-10,x,y-14,1.9f,edge);
                line(x,y-14,x+5,y-10,1.9f,edge);
            }
        }
        float t=cues.strength();
        if(t<=0)return;
        const auto keys=cues.previewKeys();
        // Only the imminent group gets a large ring. In fast passages preview
        // a second, smaller row towards the ramp, never duplicating a lane.
        if(float faint=cues.secondStrength();faint>0){
            const auto later=cues.upcoming[1].keys & ~(cues.upcoming[0].keys|cues.partial);
            for(int k=28;k<=100;++k)if(later[k]){
                const float x=keyX(k);
                z=.1f;oval(x,11,4.8f,4.8f,{5,14,31,uint8_t(250*faint)});
                z=.2f;oval(x,11,3.6f,3.6f,{201,230,255,uint8_t(225*faint)});
                z=.3f;oval(x,11,2.1f,2.1f,{5,14,31,uint8_t(255*faint)});
            }
        }
        Ink rim=cues.previewInk();
        rim[3]=uint8_t(202*t);
        Ink backing{4,12,25,uint8_t(254*t)};
        z=0;
        int prev=-1;
        for(int k=28;k<=100;++k)if(keys[k]){
            float x=keyX(k);
            if(prev>=0){
                line(keyX(prev),0,x,0,5.4f,backing);
                z=.1f;line(keyX(prev),0,x,0,2.6f,rim);z=0;
            }
            prev=k;
        }
        for(int k=28;k<=100;++k)if(keys[k]){
            const float x=keyX(k);
            // Clamp at chromatic neighbours so both dots remain readable.
            float radius=sharp(k)?6.6f:8.4f;
            for(int j:{k-1,k+1}) if(j>=28 && j<=100 && keys[j])
                radius=std::min(radius,std::max(3.6f,std::abs(keyX(j)-x)*.5f-.8f));
            const float hole=radius*.68f;
            z=.2f;oval(x,0,radius+1.45f,radius+1.45f,backing);
            z=.4f;oval(x,0,radius,radius,rim);
            z=.6f;oval(x,0,hole,hole,backing);
        }
    }
    template<class KeyX> void waterfall(const Timeline& song,double now,KeyX keyX) {
        waterfall(song,now,keyX,[](const Note&,float,float,float,bool){});
    }
};
}
