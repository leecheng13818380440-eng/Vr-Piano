from pathlib import Path
p=Path('XrSamples/XrPassthrough/Src')
def edit(f,a,b):
 t=f.read_text()
 assert a in t
 f.write_text(t.replace(a,b))
edit(p/'Piarno.h','int numKeys = 88, offset = 21;', '''// Yamaha P-121: E1 through E7, 43 white keys.
    static constexpr int offset = 28, numKeys = 73;
    static_assert(offset + numKeys - 1 == 100);
    static_assert(60 - offset == 32); // middle C is physical key 33''')
f=p/'Piarno.cpp'
edit(f,'pianoOutline.pos = vec3{-widthWhite/2, 0, 0};','pianoOutline.pos = vec3{0, 0, 0};')
edit(f,'float width = x;', 'float width = x - widthWhite; // span between first and last white-key centres')
edit(f,'    buildPiano();','''    buildPiano();
    log("P121 keys " + std::to_string(pianoKeys.size()) + " first " +
        std::to_string(offset) + " last " + std::to_string(offset + numKeys - 1));''')
edit(f,'    engine->renderText("PIARNO",','''    std::string readout = "P121  73 KEYS";
    const auto down = gate.pressed();
    if (online && down.any()) {
        readout = "MIDI";
        int shown = 0;
        for (int note = 0; note < 128 && shown < 5; ++note) {
            if (!down[note]) continue;
            readout += " " + std::to_string(note);
            ++shown;
        }
    }
    engine->renderText(readout,''')
edit(f,'vec3{0.5, 0.5, 0.3}', 'vec3{0.095, 0.11, 0.11}')
edit(f,'color{50, 50, 50, 255});','color{215, 230, 255, 255});')
edit(p.parent/'Projects/Android/AndroidManifest.xml','android:versionCode="1"','android:versionCode="2"')
edit(p.parent/'Projects/Android/AndroidManifest.xml','android:versionName="1.0"','android:versionName="1.1-P121"')
