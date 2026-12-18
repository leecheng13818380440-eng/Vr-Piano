from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import subprocess
import sys
import time
import urllib.request

host = "127.0.0.1"
port = 18473
url = f"http://{host}:{port}"
html = Path(__file__).with_name("PianoChest.html")
edge = Path("C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe")


class Preview(BaseHTTPRequestHandler):
    def do_GET(self):
        if self.headers.get("Host") != f"{host}:{port}":
            return self.send_error(403)
        if self.path == "/alive":
            data = b"piARno-preview"
        elif self.path == "/":
            data = html.read_bytes().replace('piARno · 外接摄像头'.encode(), 'piARno · USB 固定机位'.encode())
        else:
            return self.send_error(404)
        self.send_response(200)
        self.send_header("Content-Type", "text/html; charset=utf-8")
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
            while time.monotonic() - server.last < 300:
                server.handle_request()
