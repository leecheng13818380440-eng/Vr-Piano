from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import re
import struct
import time
import urllib.request

host = "127.0.0.1"
port = 18473
url = f"http://{host}:{port}"
html = Path(__file__).with_name("PianoChest.html")
edge = Path("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe")



def skin(song, chunk):
    # Same little-endian topology and frame layout as RecitalSkin::load.
    if song not in (81,57,51,90,82,10,11,7,8,15,33,91,94,115):
        return None
    path = html.parent/'assets'/('moon81.bin' if song == 81 else f'piece{song}.bin')
    if not path.is_file():
        return None
    with path.open('rb') as f:
        tag, frames = struct.unpack('<4sI', f.read(8))
        if song == 81:
            if tag != b'M81A':
                return None
            frames = 16309
        elif tag != b'REP1':
            return None
        stride = 1 if song == 81 else 3
        samples = (frames+stride-1)//stride
        offset = (4 if song == 81 else 12)+400*frames
        size = 28452+14280*samples
        first = chunk*60
        if first >= samples or path.stat().st_size != offset+2*size:
            return None
        data = bytearray()
        for side in range(2):
            f.seek(offset+side*size)
            data.extend(f.read(28452))
            f.seek(first*14280, 1)
            data.extend(f.read(min(61,samples-first)*14280))
        return data

class Preview(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.headers.get("Host") != f"{host}:{port}":
            return self.send_error(403)
        match = re.fullmatch(r'/skin/([0-9]{1,3})/([0-9]{1,4})', self.path)
        if match:
            data = skin(*map(int, match.groups()))
            if data is None:
                return self.send_error(404)
        elif self.path == "/alive":
            data = b"piARno-preview"
        elif self.path == "/":
            data = html.read_bytes().replace('piARno · 外接摄像头'.encode(), 'piARno · USB 固定机位'.encode())
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", "application/octet-stream" if match else "text/html; charset=utf-8")
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)
        self.server.last = time.monotonic()

    def log_message(self, *args):
        pass


if __name__ == "__main__":
    try:
        server = ThreadingHTTPServer((host, port), Preview)
    except OSError:
        with urllib.request.urlopen(url + "/alive", timeout=2) as response:
            if response.read(32) != b"piARno-preview":
                raise
        server = None
    subprocess.Popen([str(edge), "--app=" + url + ("/#front" if "--front" in sys.argv else "/#usb")])
    if server:
        server.timeout = 10
        server.last = time.monotonic()
        with server:
            while time.monotonic() - server.last < 7200:
                server.handle_request()
