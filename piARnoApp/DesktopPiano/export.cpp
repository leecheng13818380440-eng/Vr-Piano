// Local build tool. Reuse Quest lesson sequencing, motion decoders and engraving.
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include "Duet.h"
#include "BasicClip.h"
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
    for(int i=0;i<int(desktop::E::Count);i++){
        int part=0;
        auto clip=desktop::basic(i,[&](string name){return readFile(path+name,100000);},&part);
        save(2000+i,desktop::basics[i],study::goal(desktop::E(i)),clip,3,part);
    }
}
