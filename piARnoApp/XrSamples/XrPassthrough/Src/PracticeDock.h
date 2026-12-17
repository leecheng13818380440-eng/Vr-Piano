#pragma once
#include "TouchDepth.h"
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>
#include <fstream>
#include <string>
#include "OVR_Math.h"

namespace practice {
struct Dock {
    using Tip=std::optional<OVR::Vector3f>;
    enum Action {None,Track,Speed,Resume,Mode,Errors,Previous,Start,End,Clear,Next};
    bool flow=false, freestyle=false;
    std::vector<int> errors;
    size_t selected=0;
    std::string path;
    int total=0;
    // Keep last run's positions available until this run produces a new list.
    std::vector<int> saved;
    const std::vector<int>& marks() const {return errors.empty()?saved:errors;}
    void bind(const std::string& file,int count) {
        if(file.empty() || count<=0 || !path.empty())return;
        path=file;total=count;
        std::ifstream in(path);
        int size,group;
        if(!(in>>size) || count!=size)return;
        while(in>>group && saved.size()<size_t(count))
            if(group>=0 && group<count)saved.push_back(group);
        std::sort(saved.begin(),saved.end());
        saved.erase(std::unique(saved.begin(),saved.end()),saved.end());
    }
    void record(int group) {
        if(group<0 || (total && group>=total) || looping())return;
        auto it=std::lower_bound(errors.begin(),errors.end(),group);
        if(it!=errors.end() && *it==group)return;
        if(!path.empty()){
            std::ofstream out(path,errors.empty()?std::ios::trunc:std::ios::app);
            if(errors.empty())out<<total<<" ";
            out<<group<<" ";
        }
        errors.insert(it,group);
    }
    int drill(int count) {
        if(marks().empty() || count<=0) return -1;
        int index=marks()[selected++%marks().size()];
        a=std::max(0,index-2);b=std::min(count-1,index+2);
        rounds=0;segment=true;
        return a;
    }
    int a=-1,b=-1,hover=None,held=None,owner=-1;
    bool segment=false,armed=false;
    float x=0,y=0;
    int rounds=0;
    bool looping() const {return a>=0 && b>=a;}
    void release() {hover=held=None;armed=false;owner=-1;}
    void clearLoop() {a=b=-1;rounds=0;}
    int mark(Action action,int index) {
        if(action==Start) {a=index;b=-1;rounds=0;}
        if(action==End && a>=0 && index>=a) {b=index;rounds=0;return a;}
        if(action==Clear) clearLoop();
        return -1;
    }
    int seekIndex(int index,int count) {
        index=std::clamp(index,0,count-1);
        if(looping() && (index<a || index>b)) clearLoop();
        segment=true;
        return index;
    }
    static constexpr float rail=150, speedY=43, progressY=1, buttonsY=-41;
    static float column(int i) {return (i-Start)*67.f;}
    static float pos(int index,int count) {return -rail+2*rail*index/std::max(1,count-1);}
    int selection(int count) const {
        return int(std::round(std::clamp((x+rail)/(2*rail),0.f,1.f)*(count-1)));
    }
    int percent() const {return 20+selection(81);}
    bool sliding() const {return held==Track || held==Speed;}
    static constexpr float pauseX=.247f;
    bool pauseTouch(Tip left,Tip right) {
        auto over=[](Tip t) {return t && std::hypot(t->x-pauseX,t->y)<.029f &&
            t->z>-.055f && t->z<.085f;};
        bool l=over(left),r=over(right);
        if(l==r) {release();return false;}
        if(owner!=int(l) || hover!=Resume) release();
        owner=int(l);hover=Resume;
        float z=(l?left:right)->z;
        if(z>practice::TouchDepth::approach) armed=true;
        if(armed && z<practice::TouchDepth::press) held=Resume;
        if(held && z>practice::TouchDepth::lift) {release();return true;}
        return false;
    }
    Action tick(Tip left,Tip right,bool trackOnly=false,bool tempo=false,bool follow=false) {
        auto inside=[](Tip t){return t && std::abs(t->x)<.249f && std::abs(t->y)<.078f &&
            t->z>-.072f && t->z<.10f;};
        bool l=inside(left),r=inside(right);
        if(l==r) {release();return None;}
        if(owner!=int(l)) release();
        owner=int(l);
        auto p=l?*left:*right;
        x=p.x*1000;y=p.y*1000;
        int hit=None;
        if(std::abs(x)<=rail+16){
            if(std::abs(y-progressY)<19) hit=Track;
            if(tempo && std::abs(y-speedY)<19) hit=Speed;
        }
        if(!trackOnly && std::abs(y-buttonsY)<20) for(int i=Mode;i<=Next;i++){
            if((i==Mode && !follow) || (i==Errors && (!follow || marks().empty())))continue;
            if(std::abs(x-column(i))<32)hit=i;
        }
        // Capture the touched rail, allowing an imprecise horizontal sweep.
        if(sliding() && std::abs(y-(held==Track?progressY:speedY))<36)hit=held;
        if(held && held!=hit) {release();return None;}
        if(hover!=hit) armed=false;
        hover=hit;
        if(!hit) return None;
        if(p.z>practice::TouchDepth::approach) armed=true;
        if(!held && armed && p.z<=practice::TouchDepth::press) held=hit;
        if(!held) return None;
        if(p.z>practice::TouchDepth::lift) {release();return Action(hit);}
        return sliding()?Action(held):None;
    }
};
}
