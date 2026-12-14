#include "../XrSamples/XrPassthrough/Src/Duet.h"
#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/PianoMenu.h"
#include "../XrSamples/XrPassthrough/Src/RecitalSkin.h"
#include <fstream>
#include <cassert>
#include <iostream>
int main(int argc,char** argv) {
    assert(argc==2);
    std::ifstream in(argv[1],std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(in)),{});
    PianoLeap study;
    assert(!study.loadStudy(bytes.data(),400));
    assert(study.loadStudy(bytes.data(),bytes.size()));
    RecitalSkin skin;
    auto n=PianoLeap::studyHeader;
    assert(skin.load(bytes.data()+n,bytes.size()-n,PianoLeap::studyFrames));
    for(int a=0;a<3;a++) {
        int count=0;
        practice::Keys prev;
        for(int i=PianoLeap::cuts[a];i<PianoLeap::cuts[a+1];i++){
            const auto& f=study.frames[i];
            count+=int((f.keys & ~prev).count());
            prev=f.keys;
            if(i==PianoLeap::cuts[a] || i==PianoLeap::cuts[a+1]-1) assert(prev.none());
            if(i%23==0) {
                HandSurface mesh;
                for(int h=0;h<2;h++)
                    assert(skin.draw(mesh,h,i,OVR::Matrix4f(),{0,.4f,.4f},f.mask[h]));
                for(float x:mesh.vertices) assert(std::isfinite(x));
            }
        }
        assert(count==(a==0?114:a==1?50:21));
        PianoMenu menu;
        menu.page=PianoMenu::Page::Shows;menu.row=a;
        assert(menu.update(0,true,false,13,0,-1,6,0,3)==PianoMenu::Action::Study && menu.studyRow==a);
        menu.row=6+a;
        assert(menu.update(0,true,false,13,0,-1,6,0,3)==PianoMenu::Action::MoonLesson && menu.moonRow==a);
    }
    for(int lesson=0;lesson<3;lesson++){
        PianoLeap clip;
        coordination::build(clip,lesson);
        MoonPractice p;
        p.start(clip,0,lesson==2);
        assert(p.count()==(lesson==1?4:8));
        auto strike=[&](std::vector<practice::Change> notes){
            clip.cursor=p.stop();
            p.update(clip,.01,true,false,notes);
        };
        strike({{61,true},{61,false}});
        assert(!p.completed() && p.review.wrong==1);
        if(lesson==1) {
            strike({{48,true},{48,false},{60,true},{60,false}});
            assert(!p.completed());
            strike({{48,true,1},{60,true,1.121},{48,false},{60,false}});
            assert(!p.completed());
        }
        if(lesson==2){
            strike({{48,true},{60,true},{60,false}});
            assert(p.completed()==1);
            strike({{48,false},{62,true}});
            assert(p.completed()==0 && p.earlyLifts==1);
            strike({{48,true},{60,true},{60,false}});
            p.update(clip,.01,false,true,{});
            assert(!p.completed() && p.earlyLifts==1);
            strike({{48,true},{60,true},{60,false}});
            clip.paused=true;
            strike({{48,false}});
            assert(!p.completed() && p.earlyLifts==1);
            clip.paused=false;
            strike({{48,true},{60,true},{48,false},{60,false}});
            assert(!p.completed() && p.earlyLifts==2);
        }
        p.restart(clip);
        for(size_t i=0;i<p.count();i++){
            auto target=p.target();
            std::vector<practice::Change> changes;
            for(int k=28;k<=100;k++) if(target[k]){
                assert(clip.frames[p.stop()].finger[k]);
                changes.push_back({k,true});
            }
            strike(changes);
            assert(p.completed()==i+1);
            changes.clear();
            for(int k=28;k<=100;k++) if(target[k] && (lesson!=2 || k>=60)) changes.push_back({k,false});
            if(lesson==2 && i%2) changes.push_back({i%4==1?48:55,false});
            p.update(clip,.01,true,false,changes);
        }
        assert(p.done() && p.review.clean==int(p.count()));
    }
    std::cout<<"PASS 105 frames, skin, 114/50/21 attacks, menus, three duets, split chord, held bass and reconnect\n";
}
