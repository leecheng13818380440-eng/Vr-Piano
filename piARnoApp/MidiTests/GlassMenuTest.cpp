#include "../XrSamples/XrPassthrough/Src/GlassMenu.h"
#include <cassert>
#include <fstream>
#include <iomanip>
using namespace scoreview;

// Optional geometry export for visual comparison outside the headset.
static void snapshot(std::ostream& out,const Drawing& d,const std::vector<Caption>& labels) {
    assert(d.vertices.size()/3==d.colors.size()/4 && d.indices.size()%3==0);
    out<<"{v:[";
    for(size_t i=0;i<d.vertices.size()/3;++i) {
        float x=d.vertices[3*i]*1000,y=d.vertices[3*i+1]*1000;
        assert(std::isfinite(x) && std::isfinite(y) && std::abs(x)<600 && std::abs(y)<400);
        out<<x<<","<<y<<",";
        for(int j=0;j<4;++j) out<<int(d.colors[4*i+j])<<",";
    }
    out<<"],i:[";
    for(auto i:d.indices) {assert(i<d.vertices.size()/3);out<<i<<",";}
    out<<"],t:[";
    for(const auto& l:labels) {
        out<<"["<<std::quoted(l.text)<<","<<l.x<<","<<l.y<<","<<l.size<<","<<l.centered;
        for(auto c:l.ink) out<<","<<int(c);
        out<<"],";
    }
    out<<"]},";
}
int main(int argc,char** argv) {
    std::ofstream out;
    if(argc>1) out.open(argv[1]);
    MenuView home{"钢琴教室","钢琴已连接",{
        {"月光","双手跟弹    第 258 / 874 组","继续",0,true,257.f/874},
        {"练习曲库","","选曲",1},
        {"演奏示范","","选择",2},
        {"自由弹奏","","进入",3},
        {"设置记录","","进入",4}},0,5,0,true,true};
    MenuView songs{"练习曲库","钢琴已连接",{
        {"月光   双手跟弹","继续第 258 组    共 874 组","开始",3,true,257.f/874},
        {"月光   左手跟弹","从第一组开始    共 564 组","开始",5,true,0},
        {"月光   右手跟弹","继续第 59 组    共 483 组","开始",6,true,58.f/483},
        {"月光   双手跟弹","从头开始","开始",3},
        {"月光   右手跟弹","从头开始","开始",6}},0,15,0,false,true};
    songs.library=true;
    songs.rows[3]={"右手 小星星","上次首次正确 32 / 42","开始",1,true,-1,2,true};
    songs.rows[4]={"右手 两只老虎","暂无练习记录","开始",1,true,-1,3};
    Drawing d;
    std::vector<Caption> labels;
    for(auto* view:{&home,&songs}) for(int row=0;row<5;++row) {
        view->selected=row;
        menuSurface(d,labels,*view);
        int buttons=0;
        for(const auto& l:labels) if(l.text.find("A   ")==0) ++buttons;
        assert(buttons==1);
        snapshot(out,d,labels);
    }
    for(int id=0;id<6;id++) {
        songs.rows[3].cover=id;
        songs.selected=3;
        menuSurface(d,labels,songs);
        assert(d.vertices.size()/3<65535);
        for(auto k:d.indices) assert(k<d.vertices.size()/3);
    }
    home.rows[0].enabled=false;
    home.selected=0;
    menuSurface(d,labels,home);
    for(const auto& l:labels) assert(l.text.find("A   ")!=0);
    Timeline t;
    for(int side:{0,1}) for(int j=0;j<12;++j) {
        constexpr int melody[]={0,4,7,9,11,9,7,4,5,4,2,0};
        t.add(.32*j,.32*j+.26,48+16*side+melody[j],side);
    }
    d.staff(t,1.34);
    d.blendSlider(40,false);
    snapshot(out,d,{{"月光   双手跟弹     257 / 874     半速",-224,153,18,paper,true},
        {"虚拟琴键",1,153,16,paper,true},{"淡",87,153,16,mint,true},
        {"浓",302,153,16,paper,true},{"40%",362,153,17,paper,true},
        {"请弹    左 1  B3     右 5  D#5",0,-153,18,mint,true}});
    auto lane=[](int k){return (step(k)+(sharp(k)?.5f:0))*23.6f;};
    t.clear();
    for(int i=0;i<4;i++) {
        double a=.31+i*.61;
        for(int k:{57,60,64}) t.add(a,a+.32,k,0,k==57?5:k==60?3:1);
        t.add(a-.25,a+.02,69,1,1);
        t.add(a+.06,a+.31,71+i%2,1,2+i%2);
    }
    labels.clear();
    std::bitset<128> hits;
    for(int k:{57,60,64}) hits.set(k);
    Cues cues;
    cues.targets.set(69);
    d.waterfall(t,0,lane,[&](const Note& n,float x,float y,float size,bool finger){
        const char* names[]={"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        labels.push_back({finger?std::to_string(n.finger):names[n.midi%12],x,y,size,paper,true});
    },&hits,cues);
    assert(labels.size()==40);
    snapshot(out,d,labels);
    d.compact(true,40,false);
    snapshot(out,d,{{"月光   双手跟弹     257 / 874     半速",-224,153,18,paper,true},
        {"虚拟琴键",1,153,16,paper,true},{"淡",87,153,16,mint,true},
        {"浓",302,153,16,paper,true},{"40%",362,153,17,paper,true},
        {"请弹    右 1  A4     X 展开谱面",0,117,18,mint,true}});
    practice::Review sample;
    sample.groups=40;sample.clean=35;sample.chords=2;
    sample.mistake(66);sample.mistake(66);sample.mistake(68);
    for(int i=0;i<4;++i) {
        layerSurface(d,labels,i,{40,65,15,85},0,false,257,874,1,false,sample);
        snapshot(out,d,labels);
    }
    for(int i=1;i<=2;++i) {
        layerSurface(d,labels,0,{40,65,15,85},i,true,i==1?0:97,i==1?564:483,i==1?0:2,true);
        snapshot(out,d,labels);
    }
    for(int side:{1,2}) {
        layerSurface(d,labels,1,{40,65,15,85},side,false,4,14,2,true,sample,"小脚印 上半段",3);
        bool hand=false, mistakes=false;
        for(const auto& l:labels) {
            assert(l.text.find("月光")==std::string::npos && l.text.find("和弦")==std::string::npos);
            hand |= l.text.find(side==1?"左手练习":"右手练习")!=std::string::npos;
            mistakes |= l.text.find("错指 3 次")!=std::string::npos;
        }
        assert(hand && mistakes);
        snapshot(out,d,labels);
    }
    home.rows[0]={"月光","德彪西    双手演奏    4 分 32 秒","观看",0,true,-1};
    home.connected=false;
    home.status="钢琴未连接";
    menuSurface(d,labels,home);
    snapshot(out,d,labels);
}
