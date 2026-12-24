"""Export only the original 30 Hz reference network for local shadow inference."""
import json, math, sys, hashlib
from pathlib import Path
root = Path(sys.argv[1] if len(sys.argv)>1 else "D:/piARnoBuild")
data = json.loads((root/"LabData/reference.json").read_bytes())
ai = data["ai"]
values = [ai["cut"], *ai["weights"]]
if (data["params"] != [30,30,2,0,0] or len(values)!=594 or
    not 0 < values[0] < 1 or not all(math.isfinite(v) and abs(v)<1000 for v in values)):
    raise ValueError("Unexpected TapNet reference")
body = " ".join(map(str, values)).encode()
tag = hashlib.sha256(body).hexdigest()[:16]
dest = root/"DeskHands/tapnet-v1.txt"
dest.parent.mkdir(parents=True,exist_ok=True)
temp = dest.with_suffix(".tmp")
temp.write_bytes(b"TAP30 "+tag.encode()+b" "+body+b"\n")
temp.replace(dest)
print(tag, ai["samples"], ai["cut"])
