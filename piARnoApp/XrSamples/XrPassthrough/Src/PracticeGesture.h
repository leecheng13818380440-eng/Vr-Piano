#pragma once
#include <algorithm>
namespace practice {
enum class Gesture {None,Accept,Back,Next,Previous};
struct Pinch {
    double open=0,hold=0;
    bool armed=false;
    int finger=0;
    int step(bool valid,float index,float middle,double dt) {
        if(!valid || dt<=0 || dt>.10) {*this={};return 0;}
        if(index>.043f && middle>.043f) {
            hold=0;finger=0;open+=dt;
            if(open>=.12) armed=true;
            return 0;
        }
        open=0;
        if(!armed) return 0;
        int now=index<.025f && middle>.036f?1:middle<.025f && index>.036f?2:0;
        if(!now || now!=finger) {hold=0;finger=now;}
        if(!now) return 0;
        hold+=dt;
        if(hold<.32) return 0;
        *this={};
        return now;
    }
};
struct Gestures {
    Pinch hand[2];
    double quiet=0;
    Gesture tick(bool active,bool midi,bool menu,double dt,const float (&distance)[2][2]) {
        if(midi) quiet=.55;
        quiet=std::max(0.,quiet-dt);
        int f[2]{};
        for(int h=0;h<2;++h)
            f[h]=hand[h].step(active && quiet<=0 && distance[h][0]>=0 && distance[h][1]>=0,
                              distance[h][0],distance[h][1],dt);
        if(!f[0] && !f[1]) return Gesture::None;
        hand[0]={};hand[1]={};quiet=.35;
        if(f[0] && f[1]) return Gesture::None;
        if(f[1]==1) return Gesture::Accept;
        if(f[0]==1 && menu) return Gesture::Back;
        if(menu && f[1]==2) return Gesture::Next;
        if(menu && f[0]==2) return Gesture::Previous;
        return Gesture::None;
    }
};
}
