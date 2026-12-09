from pathlib import Path
root=Path('XrSamples/XrPassthrough')
def change(f, pairs):
 t=f.read_text()
 for a,b in pairs:
  assert a in t,a
  t=t.replace(a,b)
 f.write_text(t)
change(root/'Projects/Android/AndroidManifest.xml',[('versionCode="2"','versionCode="3"'),('1.1-P121','1.2-WiFi'),('  <!-- Volume Control -->','  <uses-permission android:name="android.permission.INTERNET" />\n  <!-- Volume Control -->')])
change(root/'java/com/oculus/NativeActivity.java',[('  private MidiInput input;', '  private MidiInput input;\n  private WifiKeys wifi;'),('    input.start();','    input.start();\n    if (wifi == null) { wifi = new WifiKeys(); wifi.start(); }'),('    if (input != null) input.stop();','    if (wifi != null) { wifi.shutdown(); wifi = null; }\n    if (input != null) input.stop();')])
change(root/'Src/Piarno.h',[('bool waitEnabled = true, online = false;', 'bool waitEnabled = true, online = false, wifi = false;')])
change(root/'Src/Piarno.cpp',[('    online = frame.online;','    online = frame.online;\n    wifi = frame.wifi;'),('"NO USB MIDI"', '"NO MIDI"'),('isPaused ? "MIDI READY"','isPaused ? (wifi ? "WIFI READY" : "USB READY")'),('    updateTiles();','''    if (wifi && !frame.changes.empty()) {
        static unsigned hits=0, releases=0;
        for (const auto& e : frame.changes) { if (e.down) ++hits; else ++releases; }
        if (hits <= 10 || hits % 50 == 0)
            log("WiFi input processed down " + std::to_string(hits) + " up " + std::to_string(releases));
    }
    updateTiles();''')])
change(Path('MidiTests/Build.ps1'),[('javac -encoding','''& "$PSScriptRoot/Pair.ps1" -BuildDir $d
$src += "$d/PairId.java"
javac -encoding''')])
