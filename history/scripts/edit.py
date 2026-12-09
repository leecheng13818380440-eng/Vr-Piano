from pathlib import Path
root=Path('XrSamples/XrPassthrough')
def update(name, pairs):
 p=root/name
 t=p.read_text()
 for a,b in pairs:
  assert a in t,a
  t=t.replace(a,b)
 p.write_text(t)
update('java/com/oculus/NativeActivity.java',[('  static {','''  private MidiInput input;
  @Override protected void onResume() {
    super.onResume();
    if (input == null) input = new MidiInput(this);
    input.start();
  }
  @Override protected void onPause() {
    if (input != null) input.stop();
    super.onPause();
  }
  static {''')])
update('Projects/Android/AndroidManifest.xml',[('  <!-- Volume Control -->','''  <uses-feature android:name="android.software.midi" android:required="false" />
  <uses-feature android:name="android.hardware.usb.host" android:required="false" />
  <!-- Volume Control -->'''),('android:label="xrpassthrough"','android:label="piARno MIDI"'),('android:theme=', 'android:exported="true"\n        android:theme=')])
update('Src/Piarno.h',[('#include <unordered_map>','''#include <unordered_map>
#include <chrono>
#include "WaitGate.h"'''),('    "Canon",','''#ifdef PIARNO_INPUT_TEST
    "ONE KEY", "TWO KEYS"
#else
    "Canon",'''),('    "Harry Potter"','    "Harry Potter"\n#endif'),('offset = 12-3','offset = 21'),('    Button pauseButton;', '''    Button pauseButton, waitButton;
    practice::Gate gate;
    bool waitEnabled = true, online = false;
    std::chrono::steady_clock::time_point lastFrame{};''')])
update('Src/Piarno.cpp', [('#include "Piarno.h"','''#include "Piarno.h"
#include "MidiBridge.h"
#include <iomanip>'''),('    pianoScene.attach(pauseButton);','''    pianoScene.attach(pauseButton);
    waitButton.geometry = engine->getGeometry(Mesh::cube);
    waitButton.pos = pauseButton.pos + vec3{0, 0, 0.11f};
    waitButton.scl = pauseButton.scl;
    waitButton.label = "WAIT ON";
    pianoScene.attach(waitButton);'''),('    pauseButton.update(controllers);','''    auto frame = practice::poll();
    online = frame.online;
    if (frame.reset) gate.resetInput();
    auto now = std::chrono::steady_clock::now();
    double dt = std::min(0.05, std::chrono::duration<double>(now - lastFrame).count());
    lastFrame = now;
    waitButton.update(controllers);
    if (waitButton.isPressed()) {
        waitEnabled = !waitEnabled;
        if (waitEnabled) gate.seek(currentTime);
    }
    waitButton.label = waitEnabled ? "WAIT ON" : "WAIT OFF";
    waitButton.col = waitEnabled ? color{0,165,125,255} : color{110,110,110,255};
    pauseButton.update(controllers);'''),('        currentTime = timeline.get();','        currentTime = timeline.get();\n        gate.seek(currentTime);'),('    //update time and tiles\n    if(!isPaused)\n        currentTime = std::min(currentTime + 1.0 / 72.0 * playbackSpeed.get(),\n                               midi.getFileDurationInSeconds() + waitTimeBegin);','''    const double limit = midi.getFileDurationInSeconds() + waitTimeBegin;
    const double advance = isPaused ? 0.0 : dt * playbackSpeed.get();
    currentTime = std::min(limit, gate.step(currentTime, advance,
        !isPaused && waitEnabled, frame.changes));
    if (currentTime >= limit && !isPaused) {
        isPaused = true;
        currentTime = 0;
        gate.seek(0);
    }'''),('engine->renderText("WELCOME TO",','''engine->renderText(!online ? "NO USB MIDI" :
        (isPaused ? "MIDI READY" : (waitEnabled && gate.waiting(currentTime) ? "PLAY KEYS" : "MIDI ON")),'''),
('vec3{0.27, 0.3, 0.3}', 'vec3{0.14, 0.16, 0.16}'),
('color{200, 200, 200, 255}', 'online ? color{80,255,190,255} : color{255,170,70,255}'),
('    int keyPressNum = 0;', '    gate.clear();\n    int keyPressNum = 0;'),
('        int command = midi[0][i][0];','        if (midi[0][i].size() < 3) continue;\n        int command = midi[0][i][0] & 0xf0;'),
('            allTiles[k].key = key;','            allTiles[k].key = key;\n            gate.add(allTiles[k].startTime, key + offset);'),
('        float startDist =', '        if (!tile.geometry) continue;\n        float startDist ='),
('        c.setAll(R, color_t(rgb.x));','''        const int note = k + offset;
        const bool waiting = waitEnabled && !isPaused && gate.waiting(currentTime);
        const bool target = waiting && gate.expected()[note];
        if (target) rgb = vec3{255,190,35};
        if (gate.pressed()[note]) {
            rgb = waiting && !target ? vec3{255,35,50} : vec3{30,255,130};
            h = 1;
        }
        c.setAll(R, color_t(rgb.x));'''),
('    std::stringstream file;', '''#ifdef PIARNO_INPUT_TEST
    // Stationary input checks only. No song assets in the diagnostic APK.
    midi.clear();
    midi.setTicksPerQuarterNote(120);
    for (int trial = 0; trial < 4; ++trial) {
        const int tick = trial * 360;
        midi.addNoteOn(0, tick, 0, 60, 80);
        if (i == 1) midi.addNoteOn(0, tick, 0, 72, 80);
        midi.addNoteOff(0, tick + 120, 0, 60);
        if (i == 1) midi.addNoteOff(0, tick + 120, 0, 72);
    }
#else
    std::stringstream file;'''),('    midi = smf::MidiFile(file);','    midi = smf::MidiFile(file);\n#endif')])
