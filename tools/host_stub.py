#!/usr/bin/env python3
"""主机桩：电脑上跑，代替手机 App 与板子联调（W1 G0 用）。

用法：
  python tools/host_stub.py serve                    # 收 presence / ack，打印到控制台
  python tools/host_stub.py display 2 breath amber --board 192.168.1.50
  python tools/host_stub.py heartbeat --board 192.168.1.50
"""

import argparse
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.request import Request, urlopen


class StubHandler(BaseHTTPRequestHandler):
    def _read(self):
        length = int(self.headers.get("Content-Length", "0") or 0)
        raw = self.rfile.read(length).decode("utf-8", "replace") if length else ""
        try:
            return json.loads(raw) if raw else {}
        except json.JSONDecodeError:
            return {"_raw": raw}

    def do_POST(self):
        body = self._read()
        stamp = time.strftime("%H:%M:%S")
        if self.path == "/home/presence":
            print(f"[{stamp}] presence presence={body.get('presence')} moving={body.get('moving')} "
                  f"dist_cm={body.get('dist_cm')} still_s={body.get('still_s')}")
        elif self.path == "/home/ack":
            print(f"[{stamp}] ack src={body.get('src')} up_ms={body.get('up_ms')}")
        else:
            print(f"[{stamp}] POST {self.path} {body}")
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(b'{"ok":true}')

    def do_GET(self):
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.end_headers()
        self.wfile.write(b'{"ok":true}')

    def log_message(self, *args):
        pass


def post(board, path, payload):
    url = f"http://{board}{path}"
    req = Request(url, data=json.dumps(payload).encode(), method="POST",
                  headers={"Content-Type": "application/json"})
    with urlopen(req, timeout=3) as resp:
        print(resp.status, resp.read().decode())


def main():
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)

    serve = sub.add_parser("serve")
    serve.add_argument("--port", type=int, default=8080)

    disp = sub.add_parser("display")
    disp.add_argument("prio", type=int)
    disp.add_argument("mode", choices=["off", "solid", "breath", "flash", "rainbow"])
    disp.add_argument("color", nargs="?", default="amber",
                      choices=["amber", "green", "red", "blue", "white"])
    disp.add_argument("--ttl", type=int, default=0)
    disp.add_argument("--expr", default=None)
    disp.add_argument("--board", required=True)

    hb = sub.add_parser("heartbeat")
    hb.add_argument("--board", required=True)

    args = parser.parse_args()
    if args.cmd == "serve":
        print(f"host stub listening on :{args.port} (Ctrl+C to stop)")
        HTTPServer(("0.0.0.0", args.port), StubHandler).serve_forever()
    elif args.cmd == "display":
        post(args.board, "/home/display", {
            "prio": args.prio, "mode": args.mode, "color": args.color,
            "expr": args.expr, "ttl_s": args.ttl,
        })
    elif args.cmd == "heartbeat":
        post(args.board, "/home/heartbeat", {"ts": int(time.time() * 1000)})


if __name__ == "__main__":
    sys.exit(main())
