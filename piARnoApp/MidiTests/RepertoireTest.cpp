#include "../XrSamples/XrPassthrough/Src/Repertoire.h"
#include "../XrSamples/XrPassthrough/Src/PianoMenu.h"
#include <cassert>
#include <fstream>
#include <iostream>
#include <set>

int main(int argc,char** argv) {
    assert(argc==2);
    PianoMenu menu;
    menu.works.assign(std::begin(repertoire::shelf),std::end(repertoire::shelf));
    const int works=int(menu.works.size());
    assert(works==16 && menu.works.front()==repertoire::weddingIndex);
    std::set<int> ids;
    for(int i:repertoire::shelf){
        assert(i>=0 && i<repertoire::count && ids.insert(repertoire::list[i].id).second);
        assert(repertoire::cover(i)>=0 && repertoire::cover(i)<6);
    }
    for(int id:{15,33,91,94,115}) assert(ids.count(id));
    menu.page=PianoMenu::Page::Shows;
    auto press=[&](bool back=false){return menu.update(0,!back,back,24,0,-1,6,0,3);};
    using A=PianoMenu::Action;
    assert(menu.size(24,0,6,3)==works+5);
    std::set<std::string> paths;
    for(int row=0;row<works;row++){
        menu.row=row;
        assert(press()==A::None && menu.work==row && menu.row==0);
        assert(press()==A::LiveMoon && menu.size(24,0,6,3)==4);
        for(int mode=0;mode<3;mode++) {
            menu.row=mode+1;
            assert(press()==A::MoonLesson && menu.moonRow==mode);
        }
        assert(press(true)==A::None && menu.work==-1 && menu.row==row);
    }
    menu.row=works;assert(press()==A::Demo);
    menu.row=works+1;assert(press()==A::Moon);
    for(int i=0;i<3;i++){menu.row=works+2+i;assert(press()==A::Study && menu.studyRow==i);}
    for(int i:repertoire::shelf){
        assert(!repertoire::study(i));
        for(auto p:{MoonParts::Both,MoonParts::Left,MoonParts::Right})
            assert(paths.insert(repertoire::suffix(i,p)).second);
        if(!i) continue;
        const auto& work=repertoire::list[i];
        PianoLeap clip,solo;
        if(repertoire::simulated(i)) {
            if(i==repertoire::silenceIndex) silence::build(clip);
            else {
                std::ifstream file(std::string(argv[1])+"/mariage.bin",std::ios::binary);
                std::string bytes((std::istreambuf_iterator<char>(file)),{});
                assert(!repertoire::decode(clip,i,bytes.data(),bytes.size()-1));
                assert(repertoire::decode(clip,i,bytes.data(),bytes.size()));
            }
            if(i==repertoire::weddingIndex){
                assert(clip.sixteenths.size()==1021);
                assert(clip.sixteenths[32].numerator==3);
                assert(clip.sixteenths[44].denominator==8);
            }
            assert(int(clip.frames.size())==work.frames);
            assert(clip.frames.front().keys.none() && clip.frames.back().keys.none());
            int attacks=0;
            practice::Keys previous;
            for(const auto& frame:clip.frames) {
                attacks+=int((frame.keys & ~previous).count());
                previous=frame.keys;
                for(int k=0;k<128;k++) if(frame.keys[k]) {
                    int digit=frame.finger[k]-1;
                    assert(k>=28 && k<=100 && digit>=0 && digit<10);
                    assert(frame.mask[digit/5] & (1u<<(digit%5)));
                    auto tip=frame.hand[digit/5][5+5*(digit%5)];
                    assert(std::abs(tip.x*1000-moon::x(k))<.1f);
                }
            }
            assert(attacks==work.attacks);
        } else {
            std::ifstream f(std::string(argv[1])+"/piece"+std::to_string(work.id)+".bin",std::ios::binary);
            std::string bytes(repertoire::header(i),0);
            assert(f.read(bytes.data(),bytes.size()));
            assert(!repertoire::decode(clip,i,bytes.data(),bytes.size()-1));
            assert(repertoire::decode(clip,i,bytes.data(),bytes.size()));
            f.seekg(0,std::ios::end);
            assert(size_t(f.tellg())==bytes.size()+4*(4742*3+repertoire::samples(i)*2380*3));
        }
        std::cout<<work.id;
        int balance=0;
        for(auto mode:{MoonParts::Both,MoonParts::Left,MoonParts::Right}){
            if(mode!=MoonParts::Both) MoonParts::select(solo,clip,mode);
            auto& part=mode==MoonParts::Both?clip:solo;
            MoonPractice p;
            p.start(part);
            assert(p.count());
            if(i==repertoire::weddingIndex)
                assert(p.count()==(mode==MoonParts::Both?791:mode==MoonParts::Left?510:650));
            std::cout<<" "<<p.count();
            for(size_t g=0;g<p.count();g++){
                part.cursor=p.stop();
                std::vector<practice::Change> keys;
                for(int k=28;k<=100;k++) if(p.target()[k]) keys.push_back({k,true});
                assert(keys.size()==p.target().count());
                balance+=(mode==MoonParts::Both?1:-1)*int(keys.size());
                p.update(part,.01,true,false,keys);
                assert(p.completed()==g+1);
                for(auto& key:keys) key.down=false;
                p.update(part,.01,true,false,keys);
            }
            assert(p.done() && p.review.clean==p.count());
        }
        assert(balance==0);
        std::cout<<std::endl;
    }
}
