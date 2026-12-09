from pathlib import Path
root=Path('XrSamples/XrPassthrough')
def edit(name,changes):
 p=root/name
 t=p.read_text()
 for a,b in changes:
  assert a in t,a
  t=t.replace(a,b)
 p.write_text(t)
edit('Projects/Android/AndroidManifest.xml',[('versionCode="3"','versionCode="4"'),('1.2-WiFi','1.3-Import')])
edit('java/com/oculus/NativeActivity.java',[('  private WifiKeys wifi;', '  private WifiKeys wifi;\n  private PracticeServer practice;'),('    input.start();','    input.start();\n    if (practice == null) { practice = new PracticeServer(); practice.start(); }'),('    if (wifi != null)', '    if (practice != null) { practice.shutdown(); practice = null; }\n    if (wifi != null)')])
edit('Src/WaitGate.h',[('    Keys expected()', '    size_t completed() const { return next; }\n    size_t count() const { return targets.size(); }\n    Keys expected()')])
edit('Src/Piarno.h',[('    void createTiles();','''    void createTiles();
    void importTiles(const std::vector<int>& data);
    bool imported=false;
    double importEnd=0;
    int visibleCount=0;''')])
edit('Src/Piarno.cpp',[('#include "MidiBridge.h"','#include "MidiBridge.h"\n#include "PracticeBridge.h"'),('    const double limit = midi.getFileDurationInSeconds() + waitTimeBegin;', '''    auto request=transfer::take();
    if(request) {
        switch(request->op) {
          case 1:
            importTiles(request->data);
            waitEnabled=true;
            timeline.maxVal=importEnd;
            // fall through
          case 4:
            isPaused=true; currentTime=0; gate.seek(0); timeline.set(0); break;
          case 2: isPaused=false; break;
          case 3: isPaused=true; break;
        }
    }
    const double limit = imported ? importEnd : midi.getFileDurationInSeconds() + waitTimeBegin;'''),
('    updateTiles();','''    updateTiles();
    if(request){
        std::ostringstream out;
        out<<"OK "<<allTiles.size()<<" "<<gate.count()<<" "<<gate.completed()<<" "
           <<int(currentTime*1000)<<" "<<(isPaused?"PAUSED":(waitEnabled && gate.waiting(currentTime)?"WAIT":"RUN"))
           <<" "<<visibleCount<<" "<<(imported?1:0)<<" "<<(waitEnabled?1:0);
        transfer::finish(request,out.str());
    }'''),
('    std::string readout = "P121  73 KEYS";','''    std::string readout = imported ? "MIDI  " + std::to_string(gate.completed()) + " OF " + std::to_string(gate.count()) : "P121  73 KEYS";'''),
('    //render song list','''    if(imported) {
        engine->renderText("IMPORTED MIDI",mid.globalPos(mid.pos+vec3{0,0.78f,-2}),
            vec3{0.07,0.08,0.08},pianoScene.rot,color{100,220,255,255});
    }
    //render song list'''),('color c = i == round(songListScroll.get()) ?', 'color c = !imported && i == round(songListScroll.get()) ?'),
('void Piarno::createTiles() {','''void Piarno::importTiles(const std::vector<int>& data) {
    for(auto& t:allTiles) pianoScene.detach(&t.tile);
    allTiles.clear();
    allTiles.resize(data.size()/4);
    gate.clear(); imported=true; importEnd=0;
    for(size_t i=0;i<allTiles.size();i++){
        auto& t=allTiles[i];
        const int key=data[i*4+2]-offset;
        t.key=key;
        t.startTime=waitTimeBegin+data[i*4]/1000.0;
        t.endTime=waitTimeBegin+data[i*4+1]/1000.0;
        importEnd=std::max(importEnd,t.endTime+0.25);
        gate.add(t.startTime,key+offset);
        auto& o=t.tile;
        o.geometry=engine->getGeometry(Mesh::rect);
        o.pos=pianoKeys[key].pos;
        o.pos.y=(isBlack(key)?blackHover:0)-keyPressDepth;
        o.rot=vec3{M_PI/2,0,0};
        o.scl=vec3{(isBlack(key)?widthBlack:widthWhite)-gap,1,1};
        o.col=tileColor[(data[i*4+3]%(tileColor.size()/2))*2+(isBlack(key)?1:0)];
        pianoScene.attach(o);
    }
    log("Imported tiles " + std::to_string(allTiles.size()));
}

void Piarno::createTiles() {
    imported=false;'''),
('    keyHighlight.assign(numKeys, 0.0f);','    visibleCount=0;\n    keyHighlight.assign(numKeys, 0.0f);'),('tile.show = endDist > 0;', 'tile.show = endDist > 0 && startDist < 5.0f;'),('        tile.scl.y = std::max','        ++visibleCount;\n        tile.scl.y = std::max')])

