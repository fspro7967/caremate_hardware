#!/usr/bin/env python3
"""主机桩：电脑上跑，代替手机 App 与板子联调（计划 H4：板子轮询，主机是 server）。

用法：
  python tools/host_stub.py serve --port 8080
      # 板子会每 200 ms GET /home/display；presence/ack 会打印到控制台

  python tools/host_stub.py display 2 breath amber --host 127.0.0.1:8080
      # 把显示状态推给桩，板子下一轮轮询就会应用

  python tools/host_stub.py clear --host 127.0.0.1:8080
"""

import argparse
import json
import sys
import time
from http.server import BaseHTTPRequestHandler, HTTPServer
from urllib.request import Request, urlopen

STATE = {"prio": 6, "mode": "off", "color": "off", "expr": None, "ttl_s": 0}


class StubHandler(BaseHTTPRequestHandler):
    def _read(self):
        length = int(self.headers.get("Content-Length", "0") or 0)
        raw = self.rfile.read(length).decode("utf-8", "replace") if length else ""
        try:
            return json.loads(raw) if raw else {}
        except json.JSONDecodeError:
            return {"_raw": raw}

    def _json(self, code, payload):
        body = json.dumps(payload).encode()
        self.send_response(code)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path == "/home/display":
            self._json(200, STATE)
        else:
            self._json(200, {"ok": True})

    def do_POST(self):
        body = self._read()
        stamp = time.strftime("%H:%M:%S")
        if self.path == "/home/display":
            STATE.update({k: body.get(k, STATE[k])
                          for k in ("prio", "mode", "color", "expr", "ttl_s")})
            print(f"[{stamp}] display set -> {STATE}")
        elif self.path == "/home/presence":
            print(f"[{stamp}] presence presence={body.get('presence')} moving={body.get('moving')} "
                  f"dist_cm={body.get('dist_cm')} still_s={body.get('still_s')}")
        elif self.path == "/home/ack":
            print(f"[{stamp}] ack src={body.get('src')} up_ms={body.get('up_ms')}")
        else:
            print(f"[{stamp}] POST {self.path} {body}")
        self._json(200, {"ok": True})

    def log_message(self, *args):
        pass


def post(host, path, payload):
    req = Request(f"http://{host}{path}", data=json.dumps(payload).encode(),
                  method="POST", headers={"Content-Type": "application/json"})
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
    disp.add_argument("--host", default="127.0.0.1:8080")

    clear = sub.add_parser("clear")
    clear.add_argument("--host", default="127.0.0.1:8080")

    args = parser.parse_args()
    if args.cmd == "serve":
        print(f"host stub listening on :{args.port} (Ctrl+C to stop)")
        HTTPServer(("0.0.0.0", args.port), StubHandler).serve_forever()
    elif args.cmd == "display":
        post(args.host, "/home/display", {
            "prio": args.prio, "mode": args.mode, "color": args.color,
            "expr": args.expr, "ttl_s": args.ttl,
        })
    elif args.cmd == "clear":
        post(args.host, "/home/display", {"prio": 6, "mode": "off", "color": "off",
                                          "expr": None, "ttl_s": 0})


if __name__ == "__main__":
    sys.exit(main())
