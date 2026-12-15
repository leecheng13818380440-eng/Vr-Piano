#pragma once
#include <algorithm>
#include <cmath>
#include <vector>

// Navigation is edge-triggered: one step per stick deflection, even if held.
struct HandPicker {
    int preview=-1;
    bool armed=false;
    void reset() {preview=-1;armed=false;}
    // Screen order left, both, right. Moving only previews a checkpoint.
    void move(float x,float y,int current,bool active) {
        if(!active) {reset();return;}
        if(std::max(std::abs(x),std::abs(y))<.28f) armed=true;
        if(!armed || std::max(std::abs(x),std::abs(y))<.62f) return;
        armed=false;
        if(std::abs(y)>=std::abs(x)) return;
        constexpr int order[]={1,0,2};
        int shown=preview<0?current:preview;
        int pos=shown==1?0:shown==0?1:2;
        int candidate=order[std::clamp(pos+(x>0?1:-1),0,2)];
        preview=candidate==current?-1:candidate;
    }
};

struct PianoMenu {
    enum class Page { Home, Songs, More, History, Shows };
    enum class Action { None, LiveMoon, Moon, Demo, Practice, MoonLesson, Study, Align, Toggle, Fit, Free };
    Page page=Page::Home;
    int row=0, song=0, moonRow=0, studyRow=0, fromLibrary=-1;
    // Each available recording occupies one row, then opens its own mode list.
    std::vector<int> works;
    int work=-1;
    int piece() const {return work<0?0:works[work];}
    void records(int index) {
        fromLibrary=page==Page::Songs?row:-1;
        page=Page::History;
        row=std::max(0,index);
        armed=false;
    }
    bool armed=false;
    static constexpr int moreRows=4;
    int navigate(float x,float y,bool focused) {
        return vertical(page==Page::Home && std::abs(x)>std::abs(y)?-x:y,focused);
    }
    void home() { work=-1; page=Page::Home; row=0; armed=false; }
    int vertical(float axis,bool focused) {
        if(!focused) { armed=false; return 0; }
        if(std::abs(axis)<.28f) armed=true;
        if(!armed || std::abs(axis)<.62f) return 0;
        armed=false;
        return axis>0 ? -1 : 1;
    }
    int size(int songs,int records,int advanced=0,int studies=0) const {
        switch(page) {
            case Page::Home: return 5;
            case Page::Shows:
                if(!works.empty()) return work<0?int(works.size())+2+studies:1+advanced;
                return 3+advanced+studies;
            case Page::More: return moreRows;
            case Page::Songs: return songs;
            case Page::History: return std::max(1,records);
        }
        return 0;
    }
    Action update(int step,bool accept,bool back,int songs,int records,int resume=-1,int advanced=0,int suggested=-1,int studies=0) {
        const int count=size(songs,records,advanced,studies);
        if(back) {
            if(page==Page::Shows && work>=0) {
                row=work;work=-1;armed=false;return Action::None;
            }
            if(page==Page::History) {
                page=fromLibrary<0?Page::More:Page::Songs;
                row=fromLibrary<0?1:std::min(songs-1,fromLibrary);
                fromLibrary=-1;
            }
            else if(page!=Page::Home) {row=page==Page::Songs ? 1 : page==Page::Shows?2:4;page=Page::Home;}
            return Action::None;
        }
        row=std::clamp(row+step,0,count-1);
        if(!accept || step) return Action::None;
        if(page==Page::Home) {
            if(!row) {
                if(suggested>=0 && suggested<songs) {
                    song=suggested;
                    return Action::Practice;
                }
                if(resume<0 || resume>=3 || resume>=advanced) return Action::LiveMoon;
                moonRow=resume;
                return Action::MoonLesson;
            }
            if(row==3) return Action::Free;
            page=row==1 ? Page::Songs : row==2 ? Page::Shows : Page::More;
            row=page==Page::Songs ? std::clamp(suggested>=0?suggested:song,0,songs-1) : 0;
        } else if(page==Page::Shows) {
            if(!works.empty()){
                if(work>=0){
                    if(!row) return Action::LiveMoon;
                    moonRow=row-1;
                    return Action::MoonLesson;
                }
                if(row<int(works.size())) {
                    work=row;row=0;armed=false;return Action::None;
                }
                int item=row-int(works.size());
                if(item==0) return Action::Demo;
                if(item==1) return Action::Moon;
                studyRow=item-2;
                return Action::Study;
            }
            if(row<studies) { studyRow=row;return Action::Study; }
            const int item=row-studies;
            if(item>=3) {
                moonRow=item-3;
                return Action::MoonLesson;
            }
            return !item?Action::LiveMoon:item==1?Action::Demo:Action::Moon;
        } else if(page==Page::Songs) {
            song=row;
            return Action::Practice;
        } else if(page==Page::More) {
            switch(row) {
                case 0:return Action::Align;
                case 1:this->records(0); break;
                case 2:return Action::Toggle;
                case 3:return Action::Fit;

            }
        }
        return Action::None;
    }
};
