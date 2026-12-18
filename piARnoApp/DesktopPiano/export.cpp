// Local build tool. Reuse Quest lesson sequencing, motion decoders and engraving.
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include "Duet.h"
#include "RecordedLessons.h"
#include "Repertoire.h"
#include "PerformanceScore.h"
using namespace std;
using namespace scoreview;
struct Paper {
    ostream& out;
    float z;
    void line(float x,float y,float u,float v,float w,Ink){
        out<<",[0,"<<x<<','<<y<<','<<u<<','<<v<<','<<w<<']';
    }
    void box(float x,float y,float w,float h,Ink c){line(x-w/2,y,x+w/2,y,h,c);}
    void oval(float x,float y,float w,float h,Ink){
        out<<",[1,"<<x<<','<<y<<','<<w<<','<<h<<']';
    }
    void glyph(int code,float x,float y,float size,Ink=dark){
        out<<",["<<code<<','<<x<<','<<y<<','<<size<<']';
    }
    #include "staff.inc"
};
string readFile(string name,size_t len){
    ifstream file(name,ios::binary);
    if(!file)throw runtime_error(name);
    string data(len,0);file.read(data.data(),len);data.resize(file.gcount());return data;
}
template<class T> void arrayJson(ostream& o,const T& values){
    o<<'[';bool comma=false;
    for(auto v:values){if(comma)o<<',';o<<v;comma=true;}
    o<<']';
}
void save(int id,string title,string detail,const PianoLeap& clip,int level=-1,int hands=3,vector<int> phrases={}){
    const string base=to_string(id);
    ofstream raw(base+".bin",ios::binary);
    raw.write("M81A",4);
    for(const auto& frame:clip.frames){
        for(auto& hand:frame.hand)for(auto& v:hand)for(int i=0;i<3;i++){
            int16_t t=lround(v[i]*10000);
            raw.write((const char*)&t,2);
        }
        for(int n=21;n<=108;n++)raw.put(frame.keys[n]?(frame.finger[n]?frame.finger[n]:11):0);
    }
    Timeline song;
    song.capture(clip);
    song.meter(clip.sixteenths);
    if(id==2010)song.beat=.75;
    song.twoFlats=id==-2;
    ofstream meta(base+".json");
    meta<<"["<<quoted(title)<<","<<quoted(detail)<<","<<level<<","<<hands<<","<<song.beat<<","<<song.origin<<",";
    arrayJson(meta,phrases);meta<<"]";
    ofstream score(base+".score");
    score<<setprecision(6)<<'[';
    Paper paper{score};
    int count=song.bars.empty()?max(1,int(ceil((song.length-song.origin)/(4*song.beat)))):int(song.bars.size());
    for(int i=0;i<count;++i){
        if(i)score<<',';
        double start=song.bars.empty()?song.origin+i*4*song.beat:song.bars[i].start;
        score<<'[';
        if(song.bars.empty())score<<'['<<start<<','<<start+4*song.beat<<']';
        else arrayJson(score,song.bars[i].ticks);
        paper.staff(song,start+.00001);
        score<<']';
    }
    score<<']';
}
int main(int argc,char** argv){
    string root=string(argv[1])+"/";
    PianoLeap clips[repertoire::count],study,chopin;
    auto s=readFile(root+"study105.bin",PianoLeap::studyHeader);
    if(!study.loadStudy(s.data(),s.size())||!chopin.load(readFile(argv[2],1000000)))return 2;
    for(int i=0;i<repertoire::count;i++){
        auto& clip=clips[i];const auto& w=repertoire::list[i];
        if(i==repertoire::silenceIndex)silence::build(clip);
        else {
            auto raw=readFile(root+(i==0?"moon81.bin":w.id==-2?"mariage.bin":"piece"+to_string(w.id)+".bin"),i?repertoire::header(i):PianoLeap::moonHeader);
            if(!(i?repertoire::decode(clip,i,raw.data(),raw.size()):clip.loadMoon(raw.data(),raw.size())))return 3;
        }
        if(!repertoire::study(i))save(w.id,w.title,w.detail,clip);
    }
    for(int i=0;i<recorded::count;i++){
        const auto& l=recorded::list[i];
        auto& src=l.source==recorded::Study105?study:l.source==recorded::Chopin100?chopin:clips[recorded::asset(l.source)];
        recorded::Session session;PianoLeap full;
        if(!session.build(full,src,i))return 4;
        save(1000+i,l.title,l.goal,full,recorded::tier(i),l.hands,session.frames);
    }

    for(int i=0;i<coordination::count;i++){
        PianoLeap duet;
        coordination::build(duet,i);
        auto& item=coordination::pieces[i];
        save(3000+i,item.title,item.goal,duet,4);
    }
    const string path=string(argv[2]).substr(0,string(argv[2]).find_last_of("/\\")+1);
    const char* names[]={"三指入门","五指往返","右手完整乐句","右手第一句","右手第二句","左手完整乐句","左手第一句","左手第二句","两只老虎","小星星","节奏考场","读谱级进","读谱跳进","拇指穿越","音阶往返","分解和弦"};
    using E=ghost::Exercise;
    for(int i=0;i<int(E::Count);i++){
        ghost::Lesson lesson;
        if(!lesson.loadScore(readFile(path+"footsteps.lesson",100000))||
           !lesson.loadSong(readFile(path+"star.mid",100000),E::Star)||
           !lesson.loadSong(readFile(path+"tigers.mid",100000),E::Tigers))return 5;
        lesson.start(E(i));
        int hand=lesson.leftHand()?0:1;
        PianoLeap clip;
        for(size_t j=0;j<lesson.noteCount();j++){
            const auto& n=lesson.scoreNote(j);
            const int duration=lround(lesson.scoreDuration(j)*PianoLeap::fps);
            for(int t=0;t<duration;t++){
                PianoLeap::Frame frame{};
                FingerDemo demo;
                demo.side=hand?1:2;demo.finger=n.finger;
                demo.press=std::clamp((duration*.8f-t)/6,0.f,1.f);
                auto& joints=frame.hand[hand];
                demo.pose(joints.data(),.0236f);
                float origin=step(n.midi)*.0236f-joints[n.finger*5].x;
                for(auto& v:joints)v.x+=origin;
                if(t<duration*.72){
                    frame.keys.set(n.midi);
                    frame.finger[n.midi]=hand*5+n.finger;
                }
                clip.frames.push_back(frame);
            }
        }
        if(clip.frames.empty())return 6;
        clip.frames.insert(clip.frames.begin(),lesson.pulse()?180:42,PianoLeap::Frame{});
        save(2000+i,names[i],study::goal(E(i)),clip,3,hand+1);
    }
}
