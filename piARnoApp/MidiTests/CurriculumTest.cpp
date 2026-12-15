#include "../XrSamples/XrPassthrough/Src/Duet.h"
#include "../XrSamples/XrPassthrough/Src/MoonPractice.h"
#include "../XrSamples/XrPassthrough/Src/HandInput.h"
#include "../XrSamples/XrPassthrough/Src/PianoMenu.h"
#include <cassert>
#include <iostream>
int main(){
    using namespace coordination;
    for(int flags=0;flags<8;flags++){
        auto list=study::courses(flags&1,flags&2,flags&4);
        int n=int(list.size());
        assert(total(n)==n+17 && startRow(n,2)==n+11);
        for(int i=0;i<total(n);i++){
            int id=duetAt(n,i);
            if(id>=0) assert(row(n,id)==i);
            else {
                auto ex=study::courseAt(list,i);
                assert(int(ex)<ghost::totalCourses && study::rowOf(list,ex)==i);
            }
            PianoMenu menu;
            menu.page=PianoMenu::Page::Songs;menu.row=i;
            assert(menu.update(0,true,false,total(n),0,-1,6,0,3)==PianoMenu::Action::Practice && menu.song==i);
        }
        assert(duetAt(n,total(n))==-1);
        for(int t=0;t<3;t++){
            handinput::Pointer ptr;
            ptr.x=-102.f+108*t;ptr.y=219;
            assert(ptr.locate(false,true,0,5,true)==ptr.Tier+t);
            assert(ptr.locate(false,true,0,5)==-1);
            assert(level(n,startRow(n,t))==t);
        }
    }
    for(int id=0;id<count;id++){
        auto piece=pieces[id];
        assert(piece.left.size()==piece.right.size());
        PianoLeap clip;
        build(clip,id);
        MoonPractice p;
        p.start(clip,0,id==2);
        int expected=0;
        for(size_t b=0;b<piece.left.size();b++)
            expected+=piece.left[b]!='.' || piece.right[b]!='.';
        assert(p.count()==expected && expected>0);
        for(int i=0;i<expected;++i){
            clip.cursor=p.stop();
            const auto& frame=clip.frames[p.stop()];
            std::vector<practice::Change> down,up;
            for(int k=28;k<=100;k++) if(p.target()[k]){
                int h=k>=60,f=frame.finger[k]-5*h;
                assert(f>=1 && f<=5 && (frame.mask[h]&(1<<(f-1))));
                assert(frame.hand[h][5*f].y<.006f);
                down.push_back({k,true});
                if(id!=2 || h)up.push_back({k,false});
            }
            p.update(clip,.01,true,false,down);
            assert(p.completed()==i+1);
            if(id==2 && i%2)up.push_back({i%4==1?48:55,false});
            p.update(clip,.01,true,false,up);
        }
        assert(p.done() && p.review.clean==expected);
        std::cout<<id<<" groups "<<expected<<std::endl;
    }
}
