from pathlib import Path
s=Path('XrSamples/XrPassthrough/Src')
p=s/'XrPassthrough.cpp'
t=p.read_text().replace('sc.headForward=pose.Rotation.Rotate(OVR::Vector3f(0,0,-1));','''sc.headForward=pose.Rotation.Rotate(OVR::Vector3f(0,0,-1));
                // Looking down at the piano: the horizontal right axis is better conditioned.
                if(sc.headForward.x*sc.headForward.x+sc.headForward.z*sc.headForward.z<0.12f){
                    auto right=pose.Rotation.Rotate(OVR::Vector3f(1,0,0));
                    sc.headForward=OVR::Vector3f(right.z,0,-right.x);
                }''')
p.write_text(t)
p=s/'Piarno.cpp'
t=p.read_text().replace('engine->renderText("IMPORTED MIDI",','engine->renderText(isPaused ? "PAUSED   A START" : "IMPORTED MIDI",')
p.write_text(t)
