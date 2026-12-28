"""Serve TouchDeck Studio over USB on localhost. Requires Python 3 and pyserial."""
import argparse
import json
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
from urllib.parse import urlsplit

import serial
from serial.tools import list_ports

HERE = Path(__file__).resolve().parent
LIMIT = 7000


class Board:
    def __init__(self):
        self.connection = None

    def exchange(self, request):
        if self.connection is None:
            ports = [p for p in list_ports.comports() if p.vid == 0x303A and
                     p.pid == 0x4005 and (p.product == "TouchDeck USB Controls" or
                     (p.product == "Espressif Device" and p.location and p.location.startswith("3-8:")))]
            if len(ports) != 1:
                raise OSError("Connect one TouchDeck with USB controls enabled, then reload.")
            self.connection = serial.Serial(ports[0].device, 115200, timeout=5, write_timeout=5)
            time.sleep(0.1)
            self.connection.reset_input_buffer()
            try:
                self.connection.write(b"GET\n")
                layout = json.loads(self.connection.read_until(b"\n", 32768))
                if layout.get("version") != 1 or not isinstance(layout.get("profiles"), list):
                    raise ValueError("Unexpected device response")
            except (OSError, ValueError, AttributeError) as exc:
                self.connection.close()
                self.connection = None
                raise OSError("The USB interface did not identify itself as TouchDeck Studio.") from exc
        try:
            self.connection.write(request + b"\n")
            line = self.connection.read_until(b"\n", 32768)
            if not line.endswith(b"\n"):
                raise OSError("The board did not finish its reply. Check the USB connection.")
        except (OSError, serial.SerialException):
            self.connection.close()
            self.connection = None
            raise
        if line.startswith(b"ERR "):
            raise ValueError(line[4:].decode("utf-8", "replace").strip())
        return line.rstrip(b"\n")


class Studio(BaseHTTPRequestHandler):
    def reply(self, code, body, mime="text/plain; charset=utf-8"):
        self.send_response(code)
        self.send_header("Content-Type", mime)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.send_header("X-Frame-Options", "DENY")
        self.send_header("X-Content-Type-Options", "nosniff")
        self.end_headers()
        self.wfile.write(body)

    def local_request(self):
        port = self.server.server_port
        hosts = {f"127.0.0.1:{port}", f"localhost:{port}"}
        host = self.headers.get("Host", "")
        origin = self.headers.get("Origin")
        if host in hosts and (origin is None or origin == f"http://{host}"):
            return True
        self.reply(403, b"Local Studio requests only")
        return False

    def board_request(self, request, mime="text/plain; charset=utf-8"):
        try:
            response = self.server.board.exchange(request)
        except ValueError as error:
            self.reply(400, str(error).encode())
        except OSError as error:
            self.reply(503, str(error).encode())
        else:
            self.reply(200, response, mime)

    def do_GET(self):
        if not self.local_request():
            return
        path = urlsplit(self.path).path
        if path == "/":
            self.reply(200, (HERE / "studio.html").read_bytes(), "text/html; charset=utf-8")
        elif path == "/config":
            self.board_request(b"GET", "application/json")
        else:
            self.reply(404, b"Unknown path")

    def do_POST(self):
        if not self.local_request():
            return
        try:
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= LIMIT or self.headers.get_content_type() != "application/json":
                raise ValueError("Invalid request size or content type")
            body = self.rfile.read(length)
            if self.path == "/config":
                obj = json.loads(body)
                request = b"SAVE " + json.dumps(obj, separators=(",", ":"), ensure_ascii=False).encode()
                if len(request) > LIMIT + 5:
                    raise ValueError("Configuration too large")
            elif self.path == "/clock" and len(body) == 8 and body.count(b":") == 2 and body.replace(b":", b"").isdigit():
                request = b"CLOCK " + body
            else:
                raise ValueError("Invalid request")
        except (ValueError, UnicodeError) as error:
            self.reply(400, str(error).encode())
            return
        self.board_request(request)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--port", type=int, default=8765)
    args = parser.parse_args()
    with HTTPServer(("127.0.0.1", args.port), Studio) as server:
        server.board = Board()
        print(f"TouchDeck Studio is listening at http://localhost:{args.port}", flush=True)
        server.serve_forever()
