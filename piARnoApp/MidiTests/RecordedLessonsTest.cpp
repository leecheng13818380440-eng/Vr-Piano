#include "../XrSamples/XrPassthrough/Src/RecordedLessons.h"
#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/HandInput.h"
#include <cassert>
#include <iostream>
#include <fstream>
std::string read(const char* name,size_t bytes){
    std::ifstream file(name,std::ios::binary);
    std::string s(bytes,0);
    file.read(s.data(),bytes);
    s.resize(size_t(file.gcount()));
    return s;
}
int main(int argc,char** argv){
    assert(argc==4);
    PianoLeap study,moon,chopin;
    auto a=read(argv[1],PianoLeap::studyHeader),b=read(argv[2],PianoLeap::moonHeader);
    assert(study.loadStudy(a.data(),a.size()) && moon.loadMoon(b.data(),b.size()));
    assert(chopin.load(read(argv[3],1000000)));
    handinput::Pointer ptr;
    ptr.x=-235;ptr.y=-238;
    assert(ptr.locate(false,true,0,5,true)==ptr.Shelf);
    assert(ptr.locate(false,true,0,5,false)==-1);
    using namespace recorded;
    static_assert(recorded::count==24);
    constexpr int groups[]={3,3,3,3,3,3,4,4,6,8,7,10,2,2,6,6,6,11,7,4,12,7,12,16};
    std::array<int,2*recorded::count+3> scores;
    scores.fill(-1);
    assert(suggest(scores,3)==0);
    assert(slot(4)==0 && slot(1)==1 && slot(23)==17);
    std::bitset<2*recorded::count> slots;
    for(int i=0;i<recorded::count;++i){
        assert(!slots.test(slot(i)) && !slots.test(slot(i,true)));
        slots.set(slot(i)); slots.set(slot(i,true));
        scores[3+slot(i)]=100;
        if(i==3){
            assert(suggest(scores,3)==0);
            for(int j=0;j<4;j++) scores[3+slot(j,true)]=80;
            scores[3+slot(2,true)]=79;
            assert(suggest(scores,3)==2);
            scores[3+slot(2,true)]=80;
            assert(suggest(scores,3)==4);
        }
        auto l=list[i];
        assert(firstRow(tier(i))<=i && i<firstRow(tier(i)+1));
        auto& src=l.source==Study105?study:l.source==Moon81?moon:chopin;
        PianoLeap clip;
        assert(extract(clip,src,l));
        int seen=0,notes=0;
        for(int j=0;j<int(clip.frames.size());j++){
            auto& f=clip.frames[j];
            auto& orig=src.frames[j+offset(l)];
            assert(std::memcmp(&orig.hand,&f.hand,sizeof(f.hand))==0);
            for(int k=21;k<=108;k++)if(f.keys[k]){
                int d=f.finger[k];
                assert(k>=28 && k<=100 && orig.keys[k] && d && d==orig.finger[k]);
                int h=(d-1)/5;
                assert(f.mask[h]&(1<<((d-1)%5)));
                seen|=1<<h;
                if(!j || !clip.frames[j-1].keys[k]){
                    ++notes;
                    assert(j+offset(l)>=l.first && j+offset(l)<=l.last);
                    assert(!src.frames[j+offset(l)-1].keys[k]);
                }
            }
        }
        assert(seen==l.hands);
        MoonPractice p;
        p.start(clip);
        std::cout<<i+1<<" notes="<<notes<<" groups="<<p.count()<<std::endl;
        assert(p.enabled && p.count()==size_t(groups[i]));
        if(i<3){
            for(int j=0;j<3;j++){
                assert(p.target().count()==size_t(i==2?2:1));
                int delta=j*2;
                if(i!=1) assert(p.target()[48+delta]);
                if(i!=0) assert(p.target()[36+delta]);
                clip.cursor=p.stop();
                std::vector<practice::Change> keys;
                for(int k=28;k<=100;k++) if(p.target()[k]) keys.push_back({k,true});
                p.update(clip,.01,true,false,keys);
                for(auto& key:keys) key={key.note,false};
                p.update(clip,.01,true,false,keys);
            }
            assert(p.done());
            p.restart(clip);
            assert(p.completed()==0 && p.review.clean==0);
        }
        for(size_t g=0;g<p.count();g++){
            clip.cursor=p.stop();
            std::vector<practice::Change> down,up;
            for(int k=28;k<=100;k++) if(p.target()[k]){
                assert(clip.frames[p.stop()].finger[k]);
                down.push_back({k,true});
                up.push_back({k,false});
            }
            p.update(clip,.01,true,false,down);
            assert(p.completed()==g+1);
            p.update(clip,.01,true,false,up);
        }
        assert(p.done() && p.review.clean==p.count());
    }
}
