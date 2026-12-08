#!/usr/bin/env python3
"""Independent inform peer for the native binary or a QEMU command prefix."""
import http.server
import json
import os
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import threading
import zlib

from cryptography.hazmat.primitives import padding
from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes
from cryptography.hazmat.primitives.ciphers.aead import AESGCM

FACTORY = bytes.fromhex("ba86f2bbe107c7c57eb5f2690775c712")
KEY = bytes.fromhex("00112233445566778899aabbccddeeff")
MAC = bytes.fromhex("020000000123")
HEADER = struct.Struct(">4sI6sH16sII")


def unpack(frame, key, gcm):
    header, body = frame[:HEADER.size], frame[HEADER.size:]
    magic, version, mac, flags, nonce, data_version, size = HEADER.unpack(header)
    assert (magic, version, mac, data_version, size) == (b"TNBU", 0, MAC, 1, len(body))
    assert flags == (11 if gcm else 3)
    if gcm:
        data = AESGCM(key).decrypt(nonce, body, header)
    else:
        aes = Cipher(algorithms.AES(key), modes.CBC(nonce)).decryptor()
        unpad = padding.PKCS7(128).unpadder()
        data = unpad.update(aes.update(body) + aes.finalize()) + unpad.finalize()
    return json.loads(zlib.decompress(data))


def pack(payload, key, gcm, *, compress=False, tamper=False):
    data = json.dumps(payload).encode()
    if compress:
        data = zlib.compress(data)
    nonce = os.urandom(16)
    flags = 1 | (8 if gcm else 0) | (2 if compress else 0)
    if gcm:
        header = HEADER.pack(b"TNBU", 0, bytes(6), flags, nonce, 1, len(data) + 16)
        body = AESGCM(key).encrypt(nonce, data, header)
    else:
        pad = padding.PKCS7(128).padder()
        data = pad.update(data) + pad.finalize()
        header = HEADER.pack(b"TNBU", 0, bytes(6), flags, nonce, 1, len(data))
        aes = Cipher(algorithms.AES(key), modes.CBC(nonce)).encryptor()
        body = aes.update(data) + aes.finalize()
    if tamper:
        body = body[:-1] + bytes([body[-1] ^ 1])
    return header + body


def run(command):
    wlan = (
        "wireless.3.ssid=UniCube-Test\nwireless.3.parent=wifi0\n"
        "wireless.3.status=enabled\nwireless.3.usage=user\nwireless.3.devname=ath7\n"
        "aaa.8.devname=ath7\naaa.8.ssid=UniCube-Test\naaa.8.status=enabled\n"
        "aaa.8.wpa=2\naaa.8.wpa.key.1.mgmt=WPA-PSK\naaa.8.wpa.1.pairwise=CCMP\n"
        "aaa.8.pmf.status=disabled\naaa.8.ft.status=disabled\n"
        "aaa.8.radius.macacl.status=disabled\naaa.8.wpa.psk=synthetic-example-key\n"
    )
    baseline = wlan + "netconf.1.ip=192.0.2.1\n"
    renamed = baseline.replace("UniCube-Test", "UniCube-Renamed")
    enrollment = {"_type": "setparam",
                  "mgmt_cfg": f"authkey={KEY.hex()}\nuse_aes_gcm=true\n"}
    cases = [
        (FACTORY, False, None, 404, 0),
        (FACTORY, False, pack(enrollment, FACTORY, False), 200, 0),
        (FACTORY, False, pack(enrollment, FACTORY, False), 200, 0),
        (KEY, True, pack({"_type": "noop"}, KEY, True, tamper=True), 200, 1),
        (KEY, True, pack({"_type": "noop"}, KEY, True, compress=True), 200, 0),
        (KEY, True, pack({"_type": "noop"}, KEY, False), 200, 1),
        (KEY, True, pack({"_type": "setparam",
                          "mgmt_cfg": "cfgversion=unsafe\n",
                          "system_cfg": "aaa.1.wpa_psk=example\n"}, KEY, True), 200, 0),
        (KEY, True, pack({"_type": "setparam", "system_cfg": wlan}, KEY, True), 200, 0),
        (KEY, True, pack({"_type": "setparam", "system_cfg": wlan + "aaa.8.wpa=2\n"},
                         KEY, True), 200, 0),
        (KEY, True, pack({"_type": "setparam", "system_cfg": wlan.replace("WPA-PSK", "SAE")},
                         KEY, True), 200, 0),
        (KEY, True, pack({"_type": "reboot"}, KEY, True), 200, 0),
        (KEY, True, pack({"_type": "reboot"}, KEY, True, tamper=True), 200, 1),
        (FACTORY, False, pack({"_type": "reboot"}, FACTORY, False), 200, 1),
        (KEY, True, pack({"_type": "cmd", "cmd":"reboot"}, KEY, True), 200, 0),
        (KEY, True, pack({"_type": "setparam", "system_cfg": renamed}, KEY, True), 200, 0),
        (KEY, True, pack({"_type": "setparam", "system_cfg":
                         renamed.replace("192.0.2.1", "192.0.2.2")}, KEY, True), 200, 1),
        (KEY, True, pack({"_type": "setparam", "system_cfg":
                         renamed.replace("synthetic-example-key", "other-lab-key")}, KEY, True), 200, 1),
        (KEY, True, pack({"_type": "setparam", "system_cfg": renamed}, KEY, True), 200, 1),
    ]
    captured = []

    class Handler(http.server.BaseHTTPRequestHandler):
        def do_POST(self):
            assert self.path == "/inform"
            key, gcm, body, status, _ = cases[len(captured)]
            msg = unpack(self.rfile.read(int(self.headers["Content-Length"])), key, gcm)
            assert msg["mac"] == "02:00:00:00:01:23"
            assert msg["x_authkey"] == key.hex()
            assert msg["default"] is not gcm
            assert msg["cfgversion"] == "0"
            captured.append(msg)
            self.send_response(status)
            self.send_header("Content-Length", str(len(body) if body else 0))
            self.end_headers()
            if body:
                self.wfile.write(body)

        def log_message(self, *_):
            pass

    with tempfile.TemporaryDirectory() as tmp, http.server.HTTPServer(
        ("127.0.0.1", 0), Handler
    ) as server:
        thread = threading.Thread(target=server.serve_forever)
        thread.start()
        try:
            state = Path(tmp) / "state"
            hook = Path(tmp) / "local-reboot-hook"
            marker = Path(tmp) / "reboot-hook-ran"
            hook.write_text('#!/bin/sh\n[ "$#" -eq 0 ] && : > "${0%/*}/reboot-hook-ran"\n')
            hook.chmod(0o700)
            previous = Path(tmp) / "baseline"
            previous.write_text(baseline)
            previous.chmod(0o600)
            for i, (_, _, _, _, expected) in enumerate(cases):
                args = command + ["-n"]
                if i == 2:
                    args += ["-e"]
                if 7 <= i <= 9:
                    args += ["-p", "UniCube-Test"]
                if 11 <= i <= 13:
                    args += ["-b", str(hook)]
                if i >= 14:
                    if i == 17:
                        previous.chmod(0o644)
                    args += ["-p", "UniCube-Renamed", "-d", str(previous)]
                args += ["127.0.0.1", str(server.server_port), "127.0.0.1",
                         "02:00:00:00:01:23", str(Path(tmp) / "factory" if i == 12 else state)]
                result = subprocess.run(args, capture_output=True, text=True, timeout=10)
                assert result.returncode == expected, (i, result.stderr)
                assert len(captured) == i + 1
                if i < 2:
                    assert not state.exists()
                else:
                    assert state.read_text() == "g" + KEY.hex()
                    assert state.stat().st_mode & 0o777 == 0o600
                assert KEY.hex() not in result.stderr
                assert "example" not in result.stderr
                assert marker.exists() == (i >= 13)
                if i == 6:
                    assert "system configuration" in result.stderr
                if 7 <= i <= 9:
                    assert "preview " + ("accepted" if i == 7 else "rejected") in result.stderr
                if i >= 14:
                    assert "rename " + ("validated" if i == 14 else "rejected") in result.stderr
        finally:
            server.shutdown()
            thread.join()
    print(f"Passed {len(cases)} independent inform exchanges")


if __name__ == "__main__":
    if len(sys.argv) < 2:
        raise SystemExit("Usage: interop.py [QEMU options ...] /path/to/unicube")
    run(sys.argv[1:])
