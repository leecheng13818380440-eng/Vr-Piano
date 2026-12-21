import urllib.request as u,json,concurrent.futures as cf,pathlib,os
root=pathlib.Path(os.environ.get("PIARNO_BUILD","D:/piARnoBuild"))/"LabData"
root.mkdir(exist_ok=True,parents=True)
base="https://huggingface.co/"
files=json.load(u.urlopen(base+"api/datasets/PianoVAM/PianoVAM_v1/tree/main/Fingering_GT",timeout=15))
def fetch(name):
 p=root/name.replace("/","_")
 if p.exists():return
 for n in range(3):
  try:
   d=u.urlopen(base+"datasets/PianoVAM/PianoVAM_v1/resolve/main/"+name,timeout=16).read()
   assert b'onset' in d[:128]
   p.write_bytes(d);return
  except Exception as e:print(name,e)
with cf.ThreadPoolExecutor(4) as pool:list(pool.map(fetch,[f["path"].replace("Fingering_GT",folder) for f in files for folder in ["Fingering_GT","Fingering"]]))
