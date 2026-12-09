from pathlib import Path
root=Path('XrSamples/XrPassthrough')
def edit(name,changes):
 p=root/name
 t=p.read_text()
 for a,b in changes:
  assert a in t,a
  t=t.replace(a,b)
 p.write_text(t)
edit('Projects/Android/AndroidManifest.xml',[('versionCode="4"','versionCode="5"'),('1.3-Import','1.4-Align')])
edit('Src/XrPassthroughGl.h',[('    TrackedController trackedController[4];','''    bool headValid=false;
    OVR::Vector3f headPosition{0,0,0}, headForward{0,0,-1};
    TrackedController trackedController[4];''')])
edit('Src/XrPassthrough.cpp',[('            xfLocalFromHead = loc.pose;', '''            xfLocalFromHead = loc.pose;
            auto& sc=app.appRenderer.scene;
            const auto valid=XR_SPACE_LOCATION_POSITION_VALID_BIT | XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            sc.headValid=(loc.locationFlags & valid)==valid;
            if(sc.headValid){
                const auto pose=OvrFromXr(loc.pose);
                sc.headPosition=pose.Translation;
                sc.headForward=pose.Rotation.Rotate(OVR::Vector3f(0,0,-1));
            }''')])
edit('Src/Piarno.h',[('    bool isPaused = true;', '''    bool isPaused = true;
    bool placed=false, prevA=false, prevB=false, prevX=false;
    int lastKey=-1;
    double feedback=0;
    bool lastWrong=false;''')])
edit('Src/Engine.cpp',[('        if(c.active) {','''        controllers[i].show=c.active;
        if(c.active) {''')])
edit('Src/Object.cpp',[('        vec3 p2 = c.globalPos();','        if (!c.show) continue;\n        vec3 p2 = c.globalPos();')])
edit('java/com/oculus/PracticeServer.java',[('op>5','op>6')])
f=root/'Src/Piarno.cpp'
t=f.read_text().replace('#include "PracticeBridge.h"','#include "PracticeBridge.h"\n#include "Alignment.h"')
a=t.index('    //set piano position with controller')
b=t.index('    auto request=transfer::take();',a)
t=t[:a]+t[b:]
t=t.replace('    waitButton.update(controllers);','''    const bool a=engine->isButtonPressed(IO::aButton);
    const bool b=engine->isButtonPressed(IO::bButton);
    const bool x=engine->isButtonPressed(IO::xButton);
    const bool playEdge=a && !prevA, flipEdge=b && !prevB, centerEdge=x && !prevX;
    prevA=a; prevB=b; prevX=x;
    const auto& head=scene->headPosition;
    const auto& forward=scene->headForward;
    const bool aligning=engine->isButtonPressed(IO::rightTrigger) && engine->isButtonPressed(IO::leftTrigger);
    if(scene->headValid && (!placed || centerEdge) &&
        alignkeys::view(forward.x,forward.z,pianoScene.rot.y)){
        const float yaw=pianoScene.rot.y;
        pianoScene.pos=head-vec3{0.48f*std::sin(yaw),0.42f,0.48f*std::cos(yaw)};
        placed=true;
        log("Keyboard centered from headset");
    }
    if(aligning && scene->headValid && controllers[0].show && controllers[1].show){
        auto l=controllers[0].pos, r=controllers[1].pos;
        auto center=(l+r)/2;
        if(alignkeys::fit(r.x-l.x,r.z-l.z,head.x-center.x,head.z-center.z,pianoScene.rot.y)){
            pianoScene.pos=center;
            pianoScene.pos.y-=0.05f;
            placed=true;
        }
    }else if(flipEdge){
        pianoScene.rot.y=std::remainder(pianoScene.rot.y+float(M_PI),float(2*M_PI));
        log("Keyboard manually flipped");
    }
    if(frame.reset){lastKey=-1;feedback=0;}
    feedback=std::max(0.0,feedback-dt);
    for(const auto& change:frame.changes)if(change.down){
        lastKey=change.note;feedback=1.25;
        lastWrong=waitEnabled && !isPaused && gate.waiting(currentTime) && !gate.expected()[lastKey];
    }
    waitButton.update(controllers);''')
t=t.replace('if (pauseButton.isPressed())','if (!aligning && (pauseButton.isPressed() || playEdge))').replace('if (waitButton.isPressed())','if (!aligning && waitButton.isPressed())').replace('if (timeline.isBeingPressed())','if (!aligning && timeline.isBeingPressed() && !playEdge)').replace('if(songListScroll.isReleased())','if(!aligning && songListScroll.isReleased())')
t=t.replace('        transfer::finish(request,out.str());','''        if(request->op==6){
            out<<" placed="<<placed<<" yaw="<<pianoScene.rot.y
               <<" head="<<scene->headValid<<" last="<<lastKey<<" held="<<gate.pressed().count()<<" goal=";
            for(int n=0;n<128;n++)if(gate.expected()[n])out<<n<<",";
        }
        transfer::finish(request,out.str());''')
t=t.replace('    engine->renderText(!online ? "NO MIDI" :','''    const bool waiting=!isPaused && waitEnabled && gate.waiting(currentTime);
    auto noteName=[](int n){
        static const char* names[]={"C","DB","D","EB","E","F","GB","G","AB","A","BB","B"};
        return std::string(names[n%12])+std::to_string(n/12-1);
    };
    std::string cue="PLAY";
    if(waiting){
        int count=0;
        for(int i=0;i<128 && count<4;i++)if(gate.expected()[i]){
            cue+=" "+noteName(i);++count;
        }
    }
    engine->renderText(!online ? "NO MIDI" :''').replace('waitEnabled && gate.waiting(currentTime) ? "PLAY KEYS" : "MIDI ON"', 'waiting ? cue : "MIDI ON"')
t=t.replace('    engine->renderText(readout,','''    if(online && feedback>0 && lastKey>=0)
        readout="YOU "+noteName(lastKey)+"  MIDI "+std::to_string(lastKey);
    engine->renderText(readout,''').replace('color{215, 230, 255, 255});','''feedback>0 ? (lastWrong ? color{255,115,100,255}:color{90,255,175,255}) : color{215, 230, 255, 255});
    engine->renderText("A PLAY PAUSE   B FLIP   X CENTER",
        mid.globalPos(mid.pos+vec3{0,0.60f,-2}),vec3{0.045f,0.055f,0.05f},
        pianoScene.rot,color{230,240,255,240});''')
t=t.replace('        if (gate.pressed()[note]) {','''        if (note==lastKey && feedback>1.0 && !target) {
            rgb=lastWrong ? vec3{255,35,50} : vec3{30,255,130};
        }
        if (gate.pressed()[note]) {''')
f.write_text(t)
