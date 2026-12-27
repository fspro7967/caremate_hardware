"""Run on the isolated test hotspot: python button_check.py HOST_IP COM9."""
import sys
import threading
import time
from http.server import HTTPServer

import serial
from host_stub import StubHandler


class Handler(StubHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(2)

    def do_GET(self):
        if self.path != "/home/display":
            return self.send_error(404)
        self.server.clients.add(self.client_address[0])
        mode, color = self.server.display
        self._json(200, dict(prio=2, mode=mode, color=color, ttl_s=120))

    def do_POST(self):
        if not 0 < int(self.headers.get("Content-Length", 0)) <= 512:
            return self.send_error(400)
        data = self._read()
        ip = self.client_address[0]
        if not isinstance(data, dict):
            return self.send_error(400)
        if self.path == "/home/presence" and "dist_cm" in data:
            if not self.server.sensor:
                print("radar", ip, data, flush=True)
                self.server.sensor = ip
            self.server.samples += 1
        elif (self.path == "/home/ack" and ip == self.server.sensor
              and data.get("src") == "button" and self.server.armed):
            print("BOOT ack", ip, data, flush=True)
            self.server.acks += 1
            self.server.confirmed.set()
        else:
            return self.send_error(400)
        self._json(200, {"ok": True})


def run(ip, port):
    with serial.Serial(port, 115200, timeout=.15) as panel, HTTPServer((ip, 8080), Handler) as srv:
        srv.clients = set()
        srv.sensor = None
        srv.samples = srv.acks = 0
        srv.confirmed = threading.Event()
        srv.armed = False
        srv.display = off = ("off", "off")
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        start = time.monotonic()
        flash = blue = dark = False
        ack_time = None
        try:
            while True:
                now = time.monotonic()
                if not srv.armed:
                    if srv.sensor and len(srv.clients) >= 2:
                        srv.armed = True
                        srv.display = ("flash", "green")
                        start = now
                        print("ready", srv.clients, flush=True)
                    elif now - start > 25:
                        print("missing device", srv.clients, srv.sensor)
                        break
                elif srv.confirmed.is_set():
                    if ack_time is None:
                        ack_time = now
                        srv.display = ("solid", "blue")
                    if now - ack_time >= 1.5:
                        srv.display = off
                    if now - ack_time >= 5:
                        break
                elif now - start >= 100:
                    break
                line = panel.readline(150).strip()
                if line.startswith(b'[panel]'):
                    if line.endswith(b'000100') and not flash and srv.armed:
                        print("C3 green", flush=True)
                        flash = True
                    if ack_time and line.endswith(b'000001'):
                        blue = True
                        print("C3 blue", flush=True)
                    if blue and line.endswith(b'000000'):
                        dark = True
                        print("C3 off", flush=True)
        finally:
            srv.display = off
            time.sleep(1)
            srv.shutdown()
        print("samples", srv.samples, "acks", srv.acks, "green/blue/off", flash, blue, dark)
        return 0 if flash and blue and dark and srv.acks == 1 else 1


if __name__ == "__main__":
    sys.exit(run(*sys.argv[1:]))
