"""Open GEIST training center through the existing OpenSSH profile."""
import json, os, subprocess, time, urllib.request, ctypes
from pathlib import Path

URL='http://127.0.0.1:18766/'
def connected():
    try:
        with urllib.request.urlopen(URL+'state',timeout=2) as f:
            return 'piARnoCPU' in json.loads(f.read())['best']['path']
    except (OSError,KeyError,ValueError):
        return False

def open_center():
    if not connected():
        proc=subprocess.Popen(['ssh.exe','-N','-T','-o','BatchMode=yes','-o','ExitOnForwardFailure=yes',
                               '-L','127.0.0.1:18766:127.0.0.1:18766','geist-windows'],
                              creationflags=subprocess.CREATE_NO_WINDOW,stdin=subprocess.DEVNULL)
        for _ in range(16):
            time.sleep(.5)
            if connected():break
            if proc.poll() is not None:break
        if not connected():
            if proc.poll() is None:proc.terminate()
            raise RuntimeError('无法连接 GEIST，请检查 Tailscale、SSH 及服务器上的 piARnoCPU 任务。')
    edge=Path(os.environ['ProgramFiles(x86)'])/'Microsoft/Edge/Application/msedge.exe'
    if edge.exists():subprocess.Popen([str(edge),'--app='+URL,'--start-maximized'])
    else:os.startfile(URL)

if __name__=='__main__':
    try:open_center()
    except Exception as e:ctypes.windll.user32.MessageBoxW(None,str(e),'piARno',16)
