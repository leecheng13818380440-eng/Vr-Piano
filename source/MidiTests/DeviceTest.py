"""Exercise a repeated switch input against the live foreground XR app after Fixture import."""
import socket,struct,time,secrets,sys,threading
from pathlib import Path
pair=Path(sys.argv[1]).read_bytes()
host=sys.argv[2]
session=secrets.randbits(62) or 1
held=0
stop=False
def udp():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as s:
        s.connect((host,39421))
        seq=0
        while not stop:
            seq+=1
            s.send(struct.pack('<16sQQQQB',pair,session,seq,held,0,1))
            time.sleep(.025)
def cmd(op=5):
    with socket.create_connection((host,39422),timeout=5) as s:
        s.sendall(pair+struct.pack('>BI',op,0))
        data=s.makefile('rb').readline().decode().split()
        assert data[0]=='OK' and data[1:3]==['8','8'] and data[-2:]==['1','1'],data
        return int(data[3]),int(data[4]),data[5],int(data[6])
def check(fn):
    start=time.monotonic()
    while time.monotonic()-start<9:
        a=cmd()
        if fn(a):return a
        time.sleep(.12)
    raise AssertionError(a)
def tap(n):
    global held
    held=1<<n;time.sleep(.24);held=0;time.sleep(.2)
threading.Thread(target=udp,daemon=True).start()
try:
    print("Restart",cmd(4))
    print("Play",cmd(2))
    a=check(lambda r:r[2]=='WAIT')
    print("First hold",a)
    assert a[:2]==(0,3000)
    tap(61)
    b=cmd()
    assert a==b,b
    print("Incorrect stays",b)
    for i in range(8):
        tap(60)
        if i<7:
            c=check(lambda r:r[2]=='WAIT' and r[0]==i+1)
            print("Accepted",i+1,c)
            assert c[1]==4000+i*1000
        else:
            print("End",check(lambda r:r[2]=='PAUSED' and r[1]==0))
    print("Play",cmd(2))
    time.sleep(.35)
    a=cmd(3);time.sleep(.15);b=cmd()
    assert a==b and a[2]=='PAUSED'
    print('Pause',a)
    print("Reset",cmd(4))
finally:
    stop=True
