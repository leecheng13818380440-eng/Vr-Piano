"""Build an offline Edge app from locally licensed performance data."""
import base64
from library import pack
import json
from pathlib import Path
import sys
root=Path(__file__).resolve().parent
assets=root.parent/'XrSamples/XrPassthrough/assets'
with (Path(sys.argv[1])/'assets/moon81.bin').open('rb') as src:
    clip=src.read(4+16309*400)
assert clip[:4]==b'M81A' and len(clip)==6523604
encode=lambda b:base64.b64encode(b).decode('ascii')
read=lambda p:p.read_text(encoding='utf-8-sig')
html=read(root/'index.html')
for tag,name in [('CORE','core.js'),('CHEST','chest.js'),('KEYS','keyboard.js'),('APP','app.js'),('PRACTICE','practice.js')]:
    html=html.replace('/*'+tag+'*/',read(root/name))
import re
digits=''.join(re.findall(r'"([0-5]+)"',(root.parent/'XrSamples/XrPassthrough/Src/ChopinContacts.h').read_text().split('char digits')[1]))
assert len(digits)==4760
html=html.replace('/*SKIN*/',read(root/'skin.js').replace('/*DIGITS*/',digits))
preset=Path(sys.argv[1])/'front-geometry.json'
if preset.is_file():
    geometry=json.loads(preset.read_text(encoding='utf-8'))
    html=html.replace('/*FRONT_GEOMETRY*/null',json.dumps(geometry,allow_nan=False).replace('<',r'\u003c'))
html=html.replace('/*DATA*/',encode(clip)).replace('/*PCM*/',encode((assets/'grand.pcm').read_bytes()))
import html as escape
notice='\n'.join(read(assets/name) for name in ['Piano-NOTICE.txt','FurElise-NOTICE.txt','OFL-Music.txt'])
html=html.replace('</main>','<details><summary>素材授权与署名</summary><pre style="white-space:pre-wrap">'+escape.escape(notice)+'</pre></details></main>')
html=html.replace('/*LIBRARY*/',pack(Path(sys.argv[1])/'assets'))
Path(sys.argv[2]).write_text(html,encoding='utf-8')
