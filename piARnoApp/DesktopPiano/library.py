"""Export local Quest assets into a self-contained, lazy-decompressed library."""
import base64
import gzip
import json
from pathlib import Path
import re
import subprocess
import tempfile

root=Path(__file__).resolve().parent
src=root.parent/'XrSamples/XrPassthrough/Src'

def export(folder,assets):
    # Use the exact VR staff method with a command recorder instead of GL.
    header=(src/'PerformanceScore.h').read_text(encoding='utf8')
    def between(a,b):
        return header[header.index(a):header.index(b,header.index(a))]
    staff=between('void digit(','void blendSlider(')+between('void staff(','        z=3;box(cursor')
    staff=staff[:staff.index('        clear();')]+staff[staff.index('        const Ink print'):]
    staff=staff.replace('if(active)oval(x,y,9,7.4f,accent(n->side));',
        """out<<",[2,"<<x<<','<<y<<','<<n->midi<<','<<n->start<<','<<n->end<<']';""")
    staff=staff.replace('float cursor=-270;', '''out<<",[3,"<<(wide?1:2)<<','<<first<<']';float cursor=-270;''')
    (folder/'staff.inc').write_text(staff+'}\n',encoding='utf8')
    exe=folder/'export.exe'
    subprocess.run(['g++','-std=c++17','-O1','-I',str(src),'-I',str(root.parent/'1stParty/OVR/Include'),
                    '-I',str(folder),str(root/'export.cpp'),*map(str,(src/'midi').rglob('*.cpp')),'-o',str(exe)],check=True)
    subprocess.run([str(exe),str(assets.resolve()),str(src.parent/'assets/chopin.leap')],cwd=folder,check=True)

def pack(assets):
    with tempfile.TemporaryDirectory() as tmp:
        folder=Path(tmp)
        export(folder,assets)
        library={}
        for f in sorted(folder.glob('*.json')):
            entry=json.loads(f.read_text(encoding='utf8'))
            for ext in ['.bin','.score']:
                data=f.with_suffix(ext).read_bytes()
                if ext=='.score':
                    json.loads(data)
                elif f.stem=='81':
                    entry.append('')
                    continue
                entry.append(base64.b64encode(gzip.compress(data,compresslevel=2,mtime=0)).decode())
            library[f.stem]=entry
        symbols=(src/'MusicSymbols.h').read_text(encoding='utf8')
        glyphs={int(k,16):[json.loads('['+v.rstrip(',')+']') for v in (xy,tri)]
            for k,xy,tri in re.findall(r'case (0x\w+): \{\s*static constexpr short xy\[\]=\{([^}]+)\};\s*static constexpr unsigned short tri\[\]=\{([^}]+)\}',symbols)}
        assert len(library)==99 and len(glyphs)==29
        return json.dumps([library,glyphs],separators=(',',':')).replace('<',r'\u003c')
