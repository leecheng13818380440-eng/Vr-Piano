#include "../XrSamples/XrPassthrough/Src/RecordedLessons.h"
#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/HandInput.h"
#include "../XrSamples/XrPassthrough/Src/Repertoire.h"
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
    assert(argc==5);
    PianoLeap studies[repertoire::count];
    for(int i=repertoire::firstStudy;i<repertoire::firstJazz;i++){
        auto path=std::string(argv[4])+"/piece"+std::to_string(repertoire::list[i].id)+".bin";
        auto data=read(path.c_str(),repertoire::header(i));
        assert(repertoire::decode(studies[i],i,data.data(),data.size()));
        std::ifstream f(path,std::ios::ate|std::ios::binary);
        assert(size_t(f.tellg())==data.size()+4*(4742*3+repertoire::samples(i)*2380*3));
    }
    PianoLeap study,moon,chopin;
    auto a=read(argv[1],PianoLeap::studyHeader),b=read(argv[2],PianoLeap::moonHeader);
    assert(study.loadStudy(a.data(),a.size()) && moon.loadMoon(b.data(),b.size()));
    assert(chopin.load(read(argv[3],1000000)));
    handinput::Pointer ptr;
    ptr.x=-235;ptr.y=-238;
    assert(ptr.locate(false,true,0,5,true)==ptr.Shelf);
    assert(ptr.locate(false,true,0,5,false)==-1);
    using namespace recorded;
    static_assert(recorded::count==56);
    constexpr int groups[]={3,3,3,3,5,5,5,9,3,3,4,4,6,8,7,10,5,5,5,5,5,5,5,8,5,5,5,9,4,7,7,7,4,2,4,4,4,8,8,4,4,7,12,5,7,7,10,6,2,6,11,4,12,7,12,16};
    std::array<int,recorded::scoreCount+3> scores;
    scores.fill(-1);
    assert(suggest(scores,3)==0);
    assert(slot(8)==0 && slot(1)==1 && slot(55)==17 && slot(55,true)==41);
    static_assert(std::size(groups)==recorded::count);
    // A weak recall score should hold the suggestion inside this unit,
    // without borrowing an unplayed lesson from the next work.
    auto old=scores;
    std::fill_n(old.begin()+3,112,100);
    assert(suggest(old,3)==20);
    for(int i=20;i<28;++i){
        assert(slot(i)==112+2*(i-20) && slot(i,true)==slot(i)+1);
        assert(list[i].source==(i<24?Scale:Hanon));
    }
    auto review=scores;
    for(int i=0;i<recorded::count;){
        const int end=unitEnd(i);
        assert(i<end && end<=recorded::count);
        for(int j=i;j<end;++j){
            assert(unitEnd(j)==end && suggest(review,3)==j);
            review[3+slot(j)]=100;
            review[3+slot(j,true)]=90;
        }
        review[3+slot(end-1,true)]=79;
        assert(suggest(review,3)==end-1);
        review[3+slot(end-1,true)]=80;
        i=end;
    }
    assert(suggest(review,3)==0);
    for(int i=39;i<51;i++){
        assert(slot(i)==88+(i-39)*2);
        if(bridge(i)>=0) assert(list[bridge(i)].source==list[i].source);
    }
    assert(slot(51)==70 && slot(52)==15 && slot(53)==23 && slot(54)==16);
    std::bitset<recorded::scoreCount> slots;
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
        assert(bridge(i)<i);
        if(l.slot<24) assert(slot(i)==l.slot && slot(i,true)==24+l.slot);
        else assert(slot(i)>=48 && slot(i,true)>=48);
        auto& src=asset(l.source)?studies[asset(l.source)]:l.source==Study105?study:l.source==Moon81?moon:chopin;
        PianoLeap clip;
        assert(extract(clip,src,l));
        Session session;
        PianoLeap full;
        assert(session.build(full,src,i));
        MoonPractice run;
        run.start(full);
        std::cout<<"lesson "<<i+1<<" full="<<run.count()<<" phrases="<<session.groups.size()<<std::endl;
        assert(run.count()>=18 && session.groups.size()>=2);
        assert(session.sourceFrames.size()==full.frames.size());
        for(int j=0;j<int(full.frames.size());++j){
            auto& f=full.frames[j];
            auto& origin=src.frames[int(session.sourceTime(j))];
            assert((f.keys & ~origin.keys).none());
            for(int k=21;k<=108;k++)if(f.keys[k])assert(f.finger[k]==origin.finger[k]);
        }
        for(int j=0;j<int(session.groups.size());j++){
            int start=session.groups[j];
            assert(session.jump(start,false,-1)==session.groups[std::max(0,j-1)]);
            run.seekPractice(full,start);
            assert(session.phrase(run.stop(),true)==j);
        }
        run.restart(full);
        for(size_t j=0;j<run.count();j++){
            full.cursor=run.stop();
            std::vector<practice::Change> down,up;
            for(int k=28;k<=100;k++) if(run.target()[k]){
                int digit=full.frames[run.stop()].finger[k];
                assert(digit && (l.hands & (digit<=5?1:2)));
                down.push_back({k,true});up.push_back({k,false});
            }
            run.update(full,.01,true,false,down);
            run.update(full,.01,true,false,up);
            assert(run.completed()==j+1);
        }
        assert(run.done() && run.review.clean==run.count());
        // The warm-ups must reconstruct the actual combined phrase without
        // changing even one note, including the offset between the hands.
        for(auto pair: {std::array<int,3>{0,1,2},{4,5,6},{16,17,18},{20,21,22},
                        {24,25,26},{29,30,31},{32,34,35},{39,40,41},{43,44,45},{47,48,49}}){
            if(i!=pair[2]) continue;
            PianoLeap hands[2];
            for(int h=0;h<2;h++) assert(extract(hands[h],src,list[pair[h]]));
            for(int frame=l.first;frame<=l.last;frame++){
                std::bitset<128> combined;
                for(int h=0;h<2;h++){
                    auto& one=list[pair[h]];
                    int index=frame-offset(one);
                    if(index>=0 && index<int(hands[h].frames.size()))
                        combined|=hands[h].frames[index].keys;
                }
                assert(combined==clip.frames[frame-offset(l)].keys);
            }
        }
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
