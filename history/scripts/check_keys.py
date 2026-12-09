import ctypes as c,time,datetime
from ctypes import wintypes as wt
w=c.WinDLL("winmm")
u=c.c_size_t
h=c.c_void_p()
cbtype=c.WINFUNCTYPE(None,c.c_void_p,c.c_uint,u,u,u)
counts=[0,0]
@cbtype
def cb(dev,msg,user,data,ms):
 if msg not in (963,972): return
 kind=data&240
 if kind not in (128,144): return
 idx=int(kind==128 or (data>>16)&127==0)
 counts[idx]+=1
 if counts[idx]<=5: print(datetime.datetime.now().strftime('%H:%M:%S'),['DOWN','UP'][idx],counts,flush=True)
for i in range(w.midiInGetNumDevs()):
 b=c.create_string_buffer(76)
 if w.midiInGetDevCapsW(i,b,76)==0 and 'Digital Piano' in b.raw[8:72].decode('utf-16le'):
  break
else: raise SystemExit('No Digital Piano')
r=w.midiInOpen(c.byref(h),i,cb,u(0),0x30000)
if r: raise SystemExit('Open error '+str(r))
try:
 r=w.midiInStart(h)
 if r: raise SystemExit('Start error '+str(r))
 print('Listening on Digital Piano',datetime.datetime.now().strftime('%H:%M:%S'),flush=True)
 start=time.monotonic()
 while time.monotonic()-start<75:
  if counts[1]>=3 and counts[0]==counts[1]: time.sleep(1.5);break
  time.sleep(.1)
finally:
 w.midiInStop(h);w.midiInReset(h);w.midiInClose(h)
 print('Totals DOWN UP',counts,flush=True)
