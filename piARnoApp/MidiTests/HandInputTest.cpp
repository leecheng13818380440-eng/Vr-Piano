#include "../XrSamples/XrPassthrough/Src/HandInput.h"
#include <cassert>
using namespace handinput;
int main(){
    V l{-.4956f,0,0},r{.4956f,0,0},head{0,.4f,.45f};
    for(int j=0;j<4;++j){
        Pointer row;
        row.x=141;row.y=workui::rowY(4,j);
        assert(row.locate(false,true,0,4,false,true)==j);
        assert(row.locate(false,true,0,4,false,false)==j);
    }
    for(int j=0;j<3;++j){
        Pointer candidate;
        auto tap=[&](float z){return candidate.tick(V{workui::x(j)*.001f,workui::y*.001f,z},
            {},false,true,0,4,.014,head,1,false,true);};
        assert(tap(.04f)==-1 && tap(.004f)==-1 && tap(.04f)==Pointer::Work+j);
        candidate.x=workui::x(j);candidate.y=workui::y;
        assert(candidate.locate(false,true,0,4,false,false)==-1);
    }
    auto k=keyboard(l,r,head,false);
    assert(k && std::abs(k->center.z+.056f)<.0001f);
    assert(!keyboard(r,l,head,false));
    assert(!keyboard(l,{.4f,0,0},head,false));
    assert(!keyboard(l,{.4956f,.04f,0},head,false));
    assert(keyboard(l,r,head,true)->center.y==-.008f);
    assert(std::abs(k->center.y)<1e-6f);
    auto lower=r; lower.y=-.0145f;
    auto corrected=keyboard(l,lower,head,false);
    assert(corrected && std::abs(corrected->center.y+.0135f)<1e-6f);
    assert(corrected->pitch==k->pitch && corrected->center.z==k->center.z);
    auto higher=l; higher.y=.0145f;
    assert(std::abs(keyboard(higher,r,head,false)->center.y-.001f)<1e-6f);
    auto small=r;small.y=.001f;
    assert(std::abs(keyboard(l,small,head,false)->center.y-.0005f)<1e-6f);
    Tap late;
    std::optional<V> low;
    for(int i=0;i<10 && !low;i++)
        low=late.tick(i<6?higher:l,28,false,.01,i?std::vector<practice::Change>{}:std::vector<practice::Change>{{28,true}});
    assert(low && std::abs(low->y)<1e-6f);
    Tap t;
    assert(!t.tick(l,28,false,.01,{{29,true}}) && t.error==Tap::Error::Wrong);
    assert(!t.tick(l,28,false,.01,{{28,true},{29,true}}));
    assert(!t.tick({},28,false,.01,{{28,true}}) && t.error==Tap::Error::Lost);
    assert(!t.tick(l,28,false,.01,{{28,true}}));
    int hits=0;
    for(int i=0;i<30;++i) if(t.tick(l,28,false,.01,{})) ++hits;
    assert(hits==1);
    t.tick(l,28,false,.031,{{28,true}});
    t.tick(r,28,false,.031,{});
    assert(!t.tick(l,28,false,.031,{}) && t.error==Tap::Error::Moving);
    for(int i=0;i<100;++i) if(t.tick(r,100,true,.01,{})) ++hits;
    assert(hits==2);
    Window win;
    V eye{0,0,0}, ahead{0,0,-1};
    win.update(eye,ahead,false,true,{},0,0,.01f);
    Window homePanel=Window::menu();
    homePanel.update(eye,ahead,false,true,{},0,0,.01f);
    assert(std::abs(homePanel.center.z+.46f)<1e-5f);
    assert(std::abs(homePanel.center.y+.11f)<1e-5f);
    assert(Pointer::size(homePanel.distance)==Pointer::size(.54f));
    assert(Pointer::size(.43f)==Pointer::size(.54f));
    for(int i=0;i<300;i++)homePanel.update(eye,{0,0,1},false,true,{},0,0,.01f);
    assert(!homePanel.returning && std::abs(homePanel.center.z-.46f)<.005f);
    homePanel.update(eye,ahead,true,true,{},0,0,.01f);
    assert(std::abs(homePanel.center.z+.46f)<1e-5f);
    V start=win.center;
    for(int i=0;i<150;i++) win.update(eye,{.3f,0,-.954f},false,true,{},0,0,.01f);
    assert(win.center.Distance(start)<1e-6f);
    for(int i=0;i<150;i++) win.update(eye,{.4f,-.91f,0},false,false,{},0,0,.01f);
    assert(win.center.Distance(start)<1e-6f);
    for(int i=0;i<300;i++) {
        win.update(eye,{0,0,1},false,true,{},0,0,.01f);
        assert(win.center.Length()>.46f);
    }
    assert(win.center.z>.5f && !win.returning);
    win.update(eye,ahead,true,true,{},0,0,.01f);
    for(int i=0;i<30;i++) win.update(eye,ahead,false,true,V{i*.005f,0,-.4f},0,0,.01f);
    assert(win.drag && win.center.x>.15f);
    V placed=win.center;
    win.update(eye,ahead,false,true,{},0,0,.01f);
    assert(!win.drag && win.center.Distance(placed)<1e-6f);
    // Home, course library, studies and settings use the rendered dimensions.
    for(int page=0;page<4;++page) for(float zoom:{.3675f,.55f,1.f,1.45f}) {
        bool settings=page==3, library=page==1 || page==2;
        float x=library?395:347,y=library?267:settings?236:274,r=library?37:34;
        auto hit=[&](float u,float v,float z=.02f) {
            return Grip::over({u*.001f*zoom,v*.001f*zoom,z},zoom,settings,library);
        };
        for(float a:{-1.f,1.f}) for(float b:{-1.f,1.f}) {
            for(int j=0;j<=20;++j) {
                float t=j/20.f;
                assert(hit(a*(x+7),b*(y-r)*t));
                assert(hit(a*(x-r)*t,b*(y+7)));
                assert(hit(a*(x-r+(r+11)*std::cos(t*1.570796f)),
                           b*(y-r+(r+11)*std::sin(t*1.570796f))));
            }
            assert(!hit(a*x,0,.1f) && !hit(0,b*y,-.08f));
            assert(!hit(a*(x-22),0));
            assert(!hit(0,0));
        }
    }
    Grip grip;
    V left{-.12f,0,-.45f},right{.12f,0,-.45f};
    assert(Grip::over({0,-.148f,.02f},.5f,false));
    assert(!Grip::over({0,0,.02f},.5f,false));
    assert(!grip.tick(left,{},false,false,.01f));
    for(int i=0;i<40;i++)assert(!grip.tick(left,right,false,false,.01f));
    for(int i=0;i<8;i++)assert(!grip.tick(left,{},true,false,.01f));
    for(int i=0;i<4;i++)grip.tick(left,{},true,false,.01f);
    assert(grip.mode==1);
    assert(grip.tick(left,{},false,false,.01f));
    assert(!grip.tick({},{},false,false,.01f));
    for(int i=0;i<12;i++)grip.tick({},right,false,true,.01f);
    assert(grip.mode==2);
    for(int i=0;i<15;i++)grip.tick(left,right,false,false,.01f);
    assert(grip.mode==2);
    for(int i=0;i<12;i++)grip.tick(left,right,true,false,.01f);
    assert(grip.mode==3);
    for(int i=0;i<90;++i) grip.tick(left,V{.38f,0,-.45f},false,false,.01f);
    assert(grip.zoom>1.44f && grip.zoom<=1.45f);
    for(int i=0;i<90;++i) grip.tick(left,V{.02f,0,-.45f},false,false,.01f);
    assert(grip.zoom>=.75f && grip.zoom<.76f);
    assert(!grip.tick(left,{},true,false,.01f) && !grip.mode);
    for(int hz:{60,72,90,120}){
        Window tablet=Window::menu();
        tablet.update(eye,ahead,true,true,{},0,0,.01f);
        tablet.rotation={0,0,0};
        Grip hold;
        V pivot=tablet.center+V{0,.04f,0};
        auto pose=[&](OVR::Quatf q,V center) {
            V half=q.Rotate({.21f,0,0});
            hold.tick(center-half,center+half,true,true,1.f/hz);
            hold.tablet(tablet,center+q.Rotate({0,-.08f,.11f}),1.f/hz);
        };
        for(int j=0;j<hz/4;j++)pose(OVR::Quatf(),pivot);
        assert(hold.mode==3);
        auto turn=[](float t){return OVR::Quatf(OVR::Axis_Z,1.1f*t)*OVR::Quatf(OVR::Axis_Y,-1.8f*t)*OVR::Quatf(OVR::Axis_X,.95f*t);};
        V end=pivot+V{.09f,.07f,.075f};
        for(int j=0;j<=hz;j++)pose(turn(float(j)/hz),pivot+(end-pivot)*(float(j)/hz));
        for(int j=0;j<hz/2;j++)pose(turn(1),end);
        assert(std::abs(hold.zoom-1)<1e-5f);
        assert(tablet.center.Distance(end+turn(1).Rotate({0,-.04f,0}))<.001f);
        const V e=tablet.rotation;
        auto got=OVR::Quatf(OVR::Axis_Z,e.z)*OVR::Quatf(OVR::Axis_Y,e.y)*OVR::Quatf(OVR::Axis_X,e.x);
        for(V u:{V{1,0,0},V{0,1,0},V{0,0,1}})assert(got.Rotate(u).Distance(turn(1).Rotate(u))<.002f);
        for(int j=0;j<hz;j++){
            assert(!hold.tick(left,{},true,false,1.f/hz));
            tablet.update(eye,ahead,false,true,{},0,0,1.f/hz);
        }
        assert(tablet.rotation.Distance(e)<1e-6f);
    }
    for(int hz:{60,72,90,120}) {
        const float dt=1.f/hz;
        auto f=Grip::frame(false,true);
        V a{-.34f,.05f,.067f}, b{.44f,-.02f,-.054f};
        assert(Grip::pair(f,.5625f,a,b));
        assert(!Grip::pair(f,.5625f,a,a));
        assert(!Grip::pair(f,.5625f,V{0,0,0},b));
        assert(Grip::pinched(.034f,false,true) && !Grip::pinched(.034f,false,false));
        Grip g;
        for(int j=0;j<hz/6;j++)g.tick(left,{},true,false,dt);
        assert(g.mode==1);
        for(int j=0;j<hz/12;j++)g.tick(left,right,false,false,dt,true);
        assert(g.mode==3);
        Window w=Window::menu();
        w.update(eye,ahead,true,true,{},0,0,dt);
        assert(g.tablet(w,{},dt));
        V before=w.center;
        for(int j=0;j<hz/10;j++) {
            assert(g.tick(left,{},false,false,dt,false,true));
            assert(g.tablet(w,{},dt) && w.center.Distance(before)<1e-5f);
        }
        assert(g.tick(left,right+V{.05f,0,0},false,false,dt,true));
        assert(g.tablet(w,{},dt) && w.center.Distance(before)<1e-5f);
        assert(std::abs(g.zoom-1.f)<1e-5f);
        assert(!g.tick(left,{},true,false,dt));
        for(int j=0;j<hz/5;j++)assert(!g.tick(left,{},true,false,dt));
        for(int j=0;j<hz/12;j++)g.tick(left,right,false,false,dt,true);
        assert(g.mode==3);
    }
    Scroll list;
    int row=0;
    list.begin(0,0,0);
    assert(!list.tick(V{0,.003f,0},.5f,8,row,.014f));
    assert(!list.tick(V{0,.003f,.022f},.5f,8,row,.014f) && row==0);
    list.begin(0,0,0);
    assert(list.tick(V{0,.039f,0},.5f,8,row,.014f) && list.first(row,8)==1);
    assert(list.tick(V{0,.039f,.04f},.5f,8,row,.014f));
    for(int i=0;i<150;++i) list.tick({},.5f,8,row,.014f);
    assert(!list.moving && list.shift()==0 && list.first(row,8)>1);
    list.begin(1,0,7);
    assert(list.tick(V{0,.12f,0},.5f,8,row,.014f) && list.first(row,8)==8);
    assert(list.tick({},.5f,8,row,.014f) && !list.moving);
    list.begin(0,0,1);
    assert(list.tick(V{0,-.12f,0},.5f,8,row,.014f) && list.first(row,8)==0);
    list.clear();row=0;list.begin(0,0,0);
    assert(list.tick(V{0,-.04f,0},.5f,8,row,.014f) && row==0);
    list.clear();row=12;list.begin(0,0,8);
    assert(list.tick(V{0,.04f,0},.5f,8,row,.014f) && row==12);
    list.clear();list.begin(0,0,8);
    assert(list.tick(V{0,.013f,.022f},.5f,8,row,.014f));
    for(int hz:{60,72,90,120}) {
        const float dt=1.f/hz;
        row=6;
        list.begin(0,0,4);
        assert(!list.tick(V{0,.004f,0},.5f,51,row,dt));
        assert(!list.tick(V{0,.011f,0},.5f,51,row,dt));
        assert(list.tick(V{0,.013f,0},.5f,51,row,dt));
        for(int i=1;i<=hz/4;++i) {
            float prev=list.position;
            assert(list.tick(V{0,.013f+.078f*i/(hz/4),0},.5f,51,row,dt));
            assert(list.position>=prev && list.position-prev<.21f);
            assert(std::abs(list.first(row,51)+list.shift()/78-list.position)<.001f);
        }
        assert(std::abs(list.position-6)<.2f);
        assert(list.tick(V{0,.091f,.046f},.5f,51,row,dt));
        Scroll fling=list;
        int selected=row;
        for(int i=0;i<2*hz;i++) fling.tick({},.5f,51,selected,dt);
        assert(!fling.moving && fling.first(selected,51)==7);
        list.catchTouch(V{0,.04f,.04f},{},.5f);
        list.catchTouch(V{0,.04f,0},{},.5f);
        assert(list.owner==0 && list.velocity==0);
        float stopped=list.position;
        for(int i=0;i<hz/20;i++) assert(list.tick({},.5f,51,row,dt));
        assert(list.tick(V{0,.06f,0},.5f,51,row,dt) && list.position==stopped);
        assert(list.tick(V{0,.05f,0},.5f,51,row,dt) && list.position<stopped);
    }
    Pointer p;
    V side{.22f,.07f,1.25f},card{0,.073f,0};
    V ray=side+(card-side)*.35f;
    for(int i=0;i<200;i++) assert(p.tick(ray,{},true,false,0,0,.01,side,1)==-1);
    assert(!p.visible && p.target==-1); // Distant pointing cannot confirm.
    for(float scale:{.49f,1.f,1.4f}) for(int mm:{0,4,6,9,11,13,20}) {
        Pointer tap;
        Scroll scroll;
        int selected=3;
        auto frame=[&](float y,float z) {
            Point t=V{.141f*scale,(-10*scale+y)*.001f,z};
            if(scroll.tick(t,scale,14,selected,.014f)){tap.clear();return -1;}
            int hit=tap.tick(t,{},false,true,1,5,.014,side,scale);
            if(tap.pressed && scroll.owner<0)scroll.begin(tap.owner,tap.contactY,1);
            return hit;
        };
        assert(frame(0,.035f)==-1 && frame(0,.009f)==-1 && tap.pressure==1);
        assert(frame(mm,.005f)==-1);
        assert(frame(mm,.024f)==(mm<12?3:-1));
        assert(frame(mm,.04f)==-1);
    }
    for(float zoom:{.49f,Pointer::size(homePanel.distance),1.f,1.4f}) for(int hz:{60,72,90,120}) for(bool left:{false,true}) {
        Pointer edge;
        auto frame=[&](float y,float z,float x=141) {
            V t{x*.001f*zoom,y*.001f*zoom,z};
            return edge.tick(left?Point{}:t,left?t:Point{},false,true,1,5,1./hz,side,zoom);
        };
        // Short shallow tap at the top of row 3, lifting in the gutter.
        assert(frame(23,.021f)==-1 && frame(23,.014f)==-1 && edge.pressed);
        assert(frame(27,.009f)==-1 && frame(27,.024f)==3);
        assert(frame(27,.03f)==-1);
        // Releasing on a different row must never select either one.
        assert(frame(23,.04f)==-1 && frame(23,.009f)==-1);
        assert(frame(36,.04f)==-1);
        edge.clear();
        // Back button with a small outward drift.
        assert(frame(-260,.03f,309)==-1 && frame(-260,.012f,309)==-1);
        assert(frame(-265,.03f,309)==Pointer::Back);
        assert(frame(-260,.012f,309)==-1 && !edge.pressed);
    }
    V localEye{0,0,.54f};
    auto touch=[&](float z,float x=0,bool left=false) {
        V tip{x,.04f,z};
        return p.tick(left?Point{}:tip,left?tip:Point{},true,false,0,0,.014,localEye,.56f);
    };
    for(bool left:{false,true}) {
        for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z,0,left)==-1);
        assert(p.pressed);
        for(int i=0;i<100;i++) assert(touch(0,0,left)==-1);
        assert(touch(.022f,0,left)==0);
        assert(touch(.03f,0,left)==-1);
    }
    for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z)==-1);
    assert(touch(.002f,.032f)==-1 && touch(.023f,.032f)==-1);
    for(float z:{.06f,.03f,.01f,0.f}) assert(touch(z)==-1);
    assert(p.tick({},{},true,false,0,0,.014,localEye,.56f)==-1);
    assert(touch(.022f)==0); // one missing sample, then a real lift
    assert(touch(.04f)==-1 && touch(.009f)==-1 && p.pressed);
    for(int i=0;i<7;i++)assert(p.tick({},{},true,false,0,0,.014,localEye,.56f)==-1);
    assert(!p.pressed && touch(.022f)==-1);
    assert(p.tick(card,card,true,false,0,0,.014,localEye,.56f)==-1 && !p.visible);
    p.x=141;p.y=-10;assert(p.locate(false,true,4,3)==5);
    p.x=309;p.y=-238;assert(p.locate(false,true,4,3)==Pointer::Back);
    p.x=-235;p.y=-175;assert(p.locate(false,true,4,3)==Pointer::Play);
}
