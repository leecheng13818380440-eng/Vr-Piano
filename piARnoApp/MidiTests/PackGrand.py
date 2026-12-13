"""Pack Salamander Grand Piano V3 velocity 8 FLACs as mono 24 kHz PCM.
Run from piARnoApp with numpy and miniaudio. See assets/Piano-NOTICE.txt.
"""
import numpy as np
import miniaudio
from pathlib import Path
import sys

root=Path(sys.argv[1])
dest=Path("XrSamples/XrPassthrough/assets/grand.pcm")
bank=[]
for n in range(42,91,3):
    name=['C','D#','F#','A'][n%12//3]+str(n//12-1)+'v8.flac'
    audio=miniaudio.decode_file(str(root/name),output_format=miniaudio.SampleFormat.FLOAT32,nchannels=1,sample_rate=24000)
    x=np.array(audio.samples)
    start=max(0,int(np.flatnonzero(abs(x)>.015*abs(x).max())[0])-96)
    y=x[start:start+52800].copy()
    y[-4800:]*=np.linspace(1,0,4800)
    y[:48]*=np.linspace(0,1,48)
    y*=min(.86/np.max(abs(y)),.135/np.sqrt(np.mean(y[:7200]**2)))
    print(n,start,round(float(np.max(abs(y))),3))
    bank.append(y)
np.rint(np.stack(bank)*32767).astype('<i2').tofile(dest)
