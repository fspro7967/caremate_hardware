"""One live reminder cycle. Run with hotspot IPv4 and the C3 COM port."""
import sys
import time
from http.server import HTTPServer

import serial
from host_stub import StubHandler


class Cycle:
    def __init__(self):
        self.state = "waiting"
        self.last = self.since = self.ack = None
        self.sensor = None
        self.samples = 0

    def change(self, state):
        if state != self.state:
            self.state = state
            print(time.strftime("%H:%M:%S"), state, flush=True)

    def tick(self, now):
        if self.state == "blue" and now - self.ack >= 1.5:
            self.change("confirmed")
        if self.last is not None and now - self.last > 5:
            self.since = None
            if self.state in ("green", "alert"):
                self.change("stale")

    def sample(self, now, data):
        self.tick(now)
        self.last = now
        self.samples += 1
        if not data["presence"]:
            self.since = None
            self.change("absent")
            return
        if self.state in ("alert", "blue", "confirmed"):
            return
        self.change("green")
        if self.since is None or data["moving"]:
            self.since = now
        seconds = min(data["still_s"], int(now - self.since))
        print("still", seconds, "s, distance", data.get("dist_cm"), flush=True)
        if seconds >= 15:
            self.change("alert")

    def button(self, now):
        self.tick(now)
        if self.state == "alert":
            self.ack = now
            self.change("blue")
        else:
            print("button ignored in", self.state, flush=True)


class Handler(StubHandler):
    def setup(self):
        super().setup()
        self.connection.settimeout(1)

    def do_GET(self):
        if self.path != "/home/display":
            return self.send_error(404)
        cycle = self.server.cycle
        cycle.tick(time.monotonic())
        mode, color = {"green": ("solid", "green"), "alert": ("flash", "red"),
                       "blue": ("solid", "blue")}.get(cycle.state, ("off", "off"))
        self._json(200, dict(prio=2, mode=mode, color=color, ttl_s=0))

    def do_POST(self):
        size = self.headers.get("Content-Length", "")
        if not size.isdigit() or not 0 < int(size) <= 512:
            return self.send_error(400)
        data = self._read()
        cycle = self.server.cycle
        ip = self.client_address[0]
        if cycle.state == "stop":
            return self._json(200, {"ok": True})
        if not isinstance(data, dict) or cycle.sensor not in (None, ip):
            return self.send_error(400)
        if (self.path == "/home/presence" and data.get("presence") in (0, 1)
                and data.get("moving") in (0, 1) and type(data.get("still_s")) is int):
            cycle.sensor = ip
            cycle.sample(time.monotonic(), data)
        elif self.path == "/home/ack" and cycle.sensor == ip and data.get("src") == "button":
            cycle.button(time.monotonic())
        else:
            return self.send_error(400)
        self._json(200, {"ok": True})


def run(ip, port):
    with serial.Serial(port, 115200, timeout=.02) as panel, HTTPServer((ip, 8080), Handler) as server:
        server.timeout = .08
        cycle = server.cycle = Cycle()
        start = time.monotonic()
        panel.reset_input_buffer()
        try:
            while time.monotonic() - start < 180:
                server.handle_request()
                now = time.monotonic()
                cycle.tick(now)
                if panel.in_waiting:
                    line = panel.readline(160).strip()
                    if line.startswith(b"[panel]"):
                        print(time.strftime("%H:%M:%S"), line.decode(errors="replace"), flush=True)
                if not cycle.samples and now - start > 25:
                    break
                if cycle.ack is not None and now - cycle.ack > 3 and cycle.state == "absent":
                    break
        finally:
            print("samples", cycle.samples, "final", cycle.state, "ack", cycle.ack is not None)
            cycle.change("stop")
            end = time.monotonic() + 1.5
            while time.monotonic() < end:
                server.handle_request()


if __name__ == "__main__":
    run(*sys.argv[1:])
