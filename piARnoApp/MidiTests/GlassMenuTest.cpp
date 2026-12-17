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
    Drawing preview;
    cornerDiagram(preview,3,true);
    const auto idle=preview.vertices.size();
    for(int white=0;white<43;++white) {
        preview.clear();
        cornerDiagram(preview,3,true,white);
        assert(preview.vertices.size()>idle);
        float sum=0;
        for(size_t i=idle;i<preview.vertices.size();i+=3) sum+=preview.vertices[i]*1000;
        float center=sum*3/(preview.vertices.size()-idle);
        assert(std::abs(center-(79+(white+.5f)*5))<1);
    }
    std::ofstream out;
    if(argc>1) out.open(argv[1]);
    MenuView home{"钢琴教室","钢琴已连接",{
        {"右手 三指热身","找中央 C    拇指起步","对齐",0},
        {"基础课程","","选课",1},
        {"名曲研习","","选择",2},
        {"自由弹奏","","进入",3},
        {"设置记录","","进入",4}},0,5,0,true,true};
    home.lessonTag="基础课程    第 1 / 10 课";
    MenuView songs{"基础课程","钢琴已连接",{
        {"01  右手 三指热身","找中央 C    拇指起步","推荐    对齐",1,true,-1,4},
        {"02  右手 五指跟练","五指依次弹到小指再返回","对齐",1,true,-1,4},
        {"03  右手 小脚印 上半段","右手跳过一个白键","对齐",1,true,-1,5},
        {"04  右手 小脚印 下半段","右手听清长音再换指","对齐",1,true,-1,5},
        {"05  右手 小脚印 整曲","连起两句    中间不停","对齐",1,true,-1,5}},0,10,0,false,true};
    songs.library=true;
    MenuCache cache;
    Drawing scratch;
    assert(cache.update(home,scratch) && !scratch.indices.empty());
    scratch.clear();
    for(int frame=0;frame<720;++frame) assert(!cache.update(home,scratch));
    assert(scratch.indices.empty() && !cache.labels.empty());
    auto changed=home;
    changed.connected=!changed.connected;
    assert(cache.update(changed,scratch));
    changed.status="断开";
    assert(cache.update(changed,scratch));
    assert(cache.update(songs,scratch));
    const auto still=scratch.indices.size();
    changed=songs;
    changed.scrolling=true;
    assert(cache.update(changed,scratch) && scratch.indices.size()<still);
    assert(!cache.update(changed,scratch));
    assert(cache.update(songs,scratch) && scratch.indices.size()==still);
    changed=songs;
    changed.rows.front().progress=.33f;
    assert(cache.update(changed,scratch));
    changed.rows.back().enabled=false;
    assert(cache.update(changed,scratch));
    changed.selected=1;
    assert(cache.update(changed,scratch));
    changed.shift=11;
    assert(cache.update(changed,scratch));
    assert(!cache.update(changed,scratch));
    assert(cache.update(songs,scratch));
    Drawing d;
    std::vector<Caption> labels;
    auto work=songs;
    work.rows.resize(4);work.count=4;work.selected=3;
    work.rows[3].progress=.80f;
    for(int errors:{0,5}){
        work.errorCount=errors;
        assert(cache.update(work,scratch));
        menuSurface(d,labels,work);
        int actions=0;
        for(auto& l:labels)if(l.y==workui::y){
            assert(l.x==workui::x(actions));
            assert(l.text.find("重练")==std::string::npos);
            ++actions;
        }
        assert(actions==3);
        assert(workui::enabled(workui::Review,true,errors)==bool(errors));
    }
    assert(!workui::enabled(workui::Continue,false,0));
    assert(workui::enabled(workui::Restart,false,0));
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
    for(int step=1;step<=3;++step) {
        d.clear();
        d.slate(650,198,25);
        d.z=1;
        d.box(0,42,594,1.2f,{174,216,250,134});
        cornerDiagram(d,step);
        for(auto index:d.indices) assert(index<d.vertices.size()/3);
        const Ink white{240,248,255,255};
        snapshot(out,d,{
            {step==1?"1 / 3    找最左边的白键":step==2?"2 / 3    找最右边的白键":"3 / 3    尺寸已锁定    核对蓝线",-299,58,27,{112,234,255,255},false},
            {step==1?"黄十字放在白键左前角":step==2?"黄十字放在白键右前角":"食指试弹左边白键，看黄光",-299,19,20,white,false},
            {step==3?"左摇杆移动    右摇杆转向升降":"贴着白键，选靠自己的一角",-299,-15,20,white,false},
            {step==3?"对齐后按 A 开始":"扣一下右手柄食指扳机",-299,-49,20,white,false},
            {step==3?"轻推一次移 1 毫米    X 重来    Y 黑键对齐    B 返回":"P-121    X 重来    Y 黑键对齐    B 返回",-299,-82,16,{185,217,243,255},false}});
    }
    home.rows[0]={"月光","德彪西    双手演奏    4 分 32 秒","观看",0,true,-1};
    home.lessonTag.clear();
    home.connected=false;
    home.status="钢琴未连接";
    menuSurface(d,labels,home);
    snapshot(out,d,labels);
}
