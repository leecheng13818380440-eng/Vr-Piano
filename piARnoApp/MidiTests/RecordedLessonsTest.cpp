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
    for(int i=0;i<recorded::count;++i){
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
        assert(p.enabled && p.count()>=2);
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
