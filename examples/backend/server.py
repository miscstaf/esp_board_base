"""Small LAN-only backend for the ESP32 GET/PUT round-trip example."""

import argparse
import json
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class BackendServer(ThreadingHTTPServer):
    daemon_threads = True

    def __init__(self, address, mode="normal"):
        super().__init__(address, Handler)
        self.mode = mode
        self.lock = threading.Lock()
        self.state = {"value": 23.4, "enabled": False, "revision": 1}


class Handler(BaseHTTPRequestHandler):
    server: BackendServer
    protocol_version = "HTTP/1.1"

    def setup(self):
        super().setup()
        self.connection.settimeout(3)

    def log_message(self, format, *args):
        # Do not log bodies, credentials, or client-provided request paths.
        pass

    def reply(self, status, body):
        payload = body if isinstance(body, bytes) else json.dumps(body).encode()
        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(payload)))
        self.send_header("Connection", "close")
        self.end_headers()
        self.close_connection = True
        try:
            self.wfile.write(payload)
        except (BrokenPipeError, ConnectionResetError):
            pass

    def do_GET(self):
        if self.path != "/api/state":
            self.reply(404, {"error": "not found"})
            return
        if self.server.mode == "invalid-json":
            self.reply(200, b"{invalid")
        elif self.server.mode == "oversized":
            self.reply(200, b" " * 1024)
        elif self.server.mode == "http-error":
            self.reply(503, {"error": "test unavailable"})
        else:
            with self.server.lock:
                state = dict(self.server.state)
            self.reply(200, state)

    def do_PUT(self):
        if self.path != "/api/state":
            self.reply(404, {"error": "not found"})
            return
        try:
            if self.headers.get("Transfer-Encoding"):
                raise ValueError("chunked requests unsupported")
            length = int(self.headers.get("Content-Length", "0"))
            if not 0 < length <= 128:
                raise ValueError("invalid length")
            body = json.loads(self.rfile.read(length))
            if not isinstance(body, dict) or set(body) != {"enabled"} or type(body["enabled"]) is not bool:
                raise ValueError("expected enabled boolean")
        except (ValueError, UnicodeError, TimeoutError):
            self.reply(400, {"error": "expected bounded JSON enabled boolean"})
            return
        if self.server.mode == "http-error":
            self.reply(503, {"error": "test unavailable"})
            return
        with self.server.lock:
            if self.server.state["enabled"] != body["enabled"]:
                self.server.state["enabled"] = body["enabled"]
                self.server.state["revision"] += 1
            state = dict(self.server.state)
        self.reply(200, state)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--bind", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8080)
    parser.add_argument("--mode", choices=("normal", "invalid-json", "oversized", "http-error"), default="normal")
    args = parser.parse_args()
    with BackendServer((args.bind, args.port), args.mode) as server:
        print(f"ESP32 test backend listening on {args.bind}:{args.port}; mode={args.mode}", flush=True)
        try:
            server.serve_forever()
        except KeyboardInterrupt:
            pass


if __name__ == "__main__":
    main()
