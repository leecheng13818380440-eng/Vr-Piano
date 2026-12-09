"""Local Wi-Fi link check. Sends one isolated key press, then waits for disconnect."""
from pathlib import Path
import socket,struct,time,secrets,sys
pair = Path(sys.argv[1]).read_bytes()
target=(sys.argv[2],39421)
s=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
s.connect(target)
s.settimeout(.18)
session=secrets.randbits(62) or 1
acks=[]
times=[]
for i in range(1,45):
 state=1<<60 if 15<=i<=22 else 0
 msg=struct.pack('<16sQQQQB',pair,session,i,state,0,1)
 t=time.perf_counter()
 s.send(msg)
 try:
  data=s.recv(64)
  if len(data)==40 and data[:32]==msg[:32]:
   acks.append(struct.unpack('<II',data[32:]))
   times.append((time.perf_counter()-t)*1000)
 except (socket.timeout,ConnectionResetError): pass
 if i==12 and not acks: break
 time.sleep(.04)
print('local',s.getsockname(),'acks',len(acks),'counters',sorted(set(acks)),'median ms',sorted(times)[len(times)//2] if times else None)
if not acks or any(x<1 for x in acks[-1]): sys.exit(1)
