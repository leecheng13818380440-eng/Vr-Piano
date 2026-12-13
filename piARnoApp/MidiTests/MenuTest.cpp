#include "../XrSamples/XrPassthrough/Src/PianoMenu.h"
#include <cassert>
#include <cstdio>
int main() {
    PianoMenu m;
    using A=PianoMenu::Action;
    using P=PianoMenu::Page;
    auto move=[&](int step=0,bool ok=false,bool back=false,int records=0){
        return m.update(step,ok,back,10,records);
    };
    auto select=[&](){return move(0,true);};
    auto back=[&](){return move(0,false,true);};
    assert(select()==A::LiveMoon);
    assert(back()==A::None && m.page==P::Home);
    assert(!m.vertical(-1,true));
    assert(!m.vertical(0,true) && m.vertical(-1,true)==1 && !m.vertical(-1,true));
    assert(!m.vertical(0,false) && !m.vertical(1,true));
    assert(!m.vertical(0,true) && m.vertical(1,true)==-1);
    assert(m.navigate(0,0,true)==0 && m.navigate(1,.3f,true)==1);
    assert(!m.navigate(1,0,true));
    move(1);select();
    assert(m.page==P::Songs);
    for(int i=0;i<11;i++) move(1);
    assert(m.row==9 && m.song==0);
    back();select();
    assert(m.row==0);
    move(1);
    assert(select()==A::Practice && m.song==1);
    m.home();move(1);select();assert(m.row==1);
    back();move(1);select();
    assert(m.page==P::Shows && select()==A::LiveMoon);
    move(1);assert(select()==A::Demo);
    assert(move(1,true)==A::None && select()==A::Moon);
    back();assert(m.row==2);
    move(1);assert(select()==A::Free);
    move(1);select();
    assert(m.page==P::More && select()==A::Align);
    move(1);select();move(1);
    assert(m.page==P::History && m.row==0);
    move(1,false,false,3);assert(m.row==1);
    back();assert(m.page==P::More && m.row==1);
    move(1);assert(select()==A::Toggle);
    move(1);assert(select()==A::Fit);
    back();assert(m.page==P::Home && m.row==4);
    m.home();assert(select()==A::LiveMoon);
    for(int p=0;p<3;++p) assert(m.update(0,true,false,10,0,p)==A::Practice && m.song==p);
    assert(m.update(0,true,false,10,0,3)==A::LiveMoon);
    HandPicker p;
    p.move(1,0,0,true);
    assert(p.preview==-1);
    p.move(0,0,0,true);
    p.move(1,0,0,true);
    assert(p.preview==2);
    p.move(-1,0,0,true);
    assert(p.preview==2);
    p.move(0,0,0,true);
    p.move(-1,0,0,true);
    assert(p.preview==-1);
    p.move(0,0,0,true);
    p.move(-1,.1f,0,true);
    assert(p.preview==1);
    p.move(0,0,0,false);
    assert(p.preview==-1);
    puts("Menu and hand preview tests passed");
}
