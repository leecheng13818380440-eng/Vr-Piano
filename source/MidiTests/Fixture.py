"""Non-musical input test: eight identical isolated switch checks, no repertoire."""
import struct,sys
from pathlib import Path
out=Path(sys.argv[1])
def smf(*tracks):
    return b'MThd'+struct.pack('>IHHH',6,len(tracks)-1,len(tracks),96)+b''.join(b'MTrk'+struct.pack('>I',len(t)+4)+t+bytes.fromhex('00 ff 2f 00') for t in tracks)
fixture=smf(bytes.fromhex('00 90 3c 40 60 80 3c 00')+bytes.fromhex('60 90 3c 40 60 80 3c 00')*7)
(out/'P121-KeyCheck.mid').write_bytes(fixture)
(out/'smf-test.mid').write_bytes(smf(bytes.fromhex('00 ff 51 03 07 a1 20 60 ff 51 03 0f 42 40'),bytes.fromhex('00 99 3c 40 00 90 01 40 00 3c 40 60 3c 00 00 3c 40 60 3c 00')))
(out/'truncated.mid').write_bytes(fixture[:-3])
