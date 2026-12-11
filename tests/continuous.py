#!/usr/bin/env python3
"""Exercise the ongoing version receipt and withdrawal through real inform frames."""
from http.server import BaseHTTPRequestHandler, HTTPServer
from pathlib import Path
import subprocess
import sys
import tempfile
import threading

from interop import KEY, pack, unpack

VERSION = "0123456789abcdef"
REJECTED_VERSION = "fedcba9876543210"
SSID = "UniCube-Test"
PASSWORD = "synthetic-wlan-password"
CONFIG = f"""wireless.1.ssid={SSID}
wireless.1.parent=wifi0
wireless.1.status=enabled
wireless.1.usage=user
wireless.1.devname=ath0
aaa.1.ssid={SSID}
aaa.1.devname=ath0
aaa.1.status=enabled
aaa.1.wpa=2
aaa.1.wpa.key.1.mgmt=WPA-PSK
aaa.1.wpa.1.pairwise=CCMP
aaa.1.pmf.status=disabled
aaa.1.ft.status=disabled
aaa.1.radius.macacl.status=disabled
aaa.1.wpa.psk={PASSWORD}
netconf.1.ip=192.0.2.1
"""


def run(command, scoped=True):
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        baseline = root / "baseline"
        baseline.write_text(CONFIG)
        baseline.chmod(0o600)
        mgmt = root / "baseline.mgmt"
        mgmt.write_text("led_enabled=true\n")
        mgmt.chmod(0o600)
        state = root / "state"
        state.write_text("g" + KEY.hex())
        state.chmod(0o600)
        ready = root / "ready"
        ready.touch()
        hook = root / "helper"
        hook.write_text('''#!/bin/sh
[ "$1" = --attest ] && [ -f "${0%/*}/ready" ] || exit 1
IFS= read -r name
IFS= read -r key
[ "$name" = UniCube-Test ] && [ "$key" = synthetic-wlan-password ]
''')
        hook.chmod(0o700)
        versions = []
        observed = threading.Event()

        class Peer(BaseHTTPRequestHandler):
            def do_POST(self):
                frame = self.rfile.read(int(self.headers["Content-Length"]))
                body = unpack(frame, KEY, True)
                versions.append(body["cfgversion"])
                if not scoped:
                    answer = {"_type": "setparam", "mgmt_cfg": f"cfgversion={VERSION}\n"}
                elif len(versions) in (1, 3):
                    rejected = len(versions) == 3
                    if rejected:
                        ready.unlink()
                    answer = {"_type": "setparam", "system_cfg": CONFIG,
                              "cfgversion": REJECTED_VERSION if rejected else VERSION,
                              "mgmt_cfg": "led_enabled=true\n"}
                else:
                    answer = {"_type": "noop", "interval": 5}
                reply = pack(answer, KEY, True)
                self.send_response(200)
                self.send_header("Content-Length", str(len(reply)))
                self.end_headers()
                self.wfile.write(reply)
                if len(versions) == (4 if scoped else 2):
                    observed.set()

            def log_message(self, *_):
                pass

        with HTTPServer(("127.0.0.1", 0), Peer) as server:
            worker = threading.Thread(target=server.serve_forever)
            worker.start()
            args = list(command)
            if scoped:
                args.extend(["-p", SSID, "-d", str(baseline), "-c", str(hook)])
            args.extend(["127.0.0.1", str(server.server_port), "127.0.0.1",
                         "02:00:00:00:01:23", str(state)])
            proc = subprocess.Popen(args, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, text=True)
            try:
                completed = observed.wait(55)
            finally:
                proc.terminate()
                _, stderr = proc.communicate(timeout=5)
                server.shutdown()
                worker.join()
        assert completed, (versions, stderr)
        assert versions == (["0", VERSION, VERSION, "0"] if scoped else ["0", "0"]), versions
        if scoped:
            assert "withdrew the WLAN version" in stderr
            assert PASSWORD not in stderr
            print("Verified repeated acknowledgment and withdrawal without acknowledging the failed replacement")
        else:
            print("Verified management-only replies do not acknowledge a configuration version")


if __name__ == "__main__":
    run(sys.argv[1:])
    run(sys.argv[1:], scoped=False)
