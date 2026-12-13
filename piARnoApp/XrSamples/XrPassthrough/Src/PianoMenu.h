#pragma once
#include <algorithm>
#include <cmath>

// Navigation is edge-triggered: one step per stick deflection, even if held.
struct PianoMenu {
    enum class Page { Home, Songs, More, History };
    enum class Action { None, LiveMoon, Moon, Demo, Practice, Align, Toggle, Fit, Free };
    Page page=Page::Home;
    int row=0, song=0;
    bool armed=false;
    static constexpr int moreRows=5;
    void home() { page=Page::Home; row=0; armed=false; }
    int vertical(float axis,bool focused) {
        if(!focused) { armed=false; return 0; }
        if(std::abs(axis)<.28f) armed=true;
        if(!armed || std::abs(axis)<.62f) return 0;
        armed=false;
        return axis>0 ? -1 : 1;
    }
    int size(int songs,int records) const {
        switch(page) {
            case Page::Home: return 5;
            case Page::More: return moreRows;
            case Page::Songs: return songs;
            case Page::History: return std::max(1,records);
        }
        return 0;
    }
    Action update(int step,bool accept,bool back,int songs,int records) {
        const int count=size(songs,records);
        if(back) {
            if(page==Page::History) {page=Page::More; row=1;}
            else if(page!=Page::Home) {row=page==Page::Songs ? 3 : 4;page=Page::Home;}
            return Action::None;
        }
        row=std::clamp(row+step,0,count-1);
        if(!accept || step) return Action::None;
        if(page==Page::Home) {
            if(!row) return Action::LiveMoon;
            if(row==2) return Action::Moon;
            if(row==1) return Action::Demo;
            page=row==3 ? Page::Songs : Page::More;
            row=page==Page::Songs ? std::min(song,songs-1) : 0;
        } else if(page==Page::Songs) {
            song=row;
            return Action::Practice;
        } else if(page==Page::More) {
            switch(row) {
                case 0:return Action::Align;
                case 1:page=Page::History; row=0; break;
                case 2:return Action::Toggle;
                case 3:return Action::Fit;
                case 4:return Action::Free;
            }
        }
        return Action::None;
    }
};
