#!/usr/bin/env python3
"""A pretend Farscape web companion, for working on the pages without a device.

    python3 tools/companion-panel-mock.py [--port 8080]

then open http://127.0.0.1:8080/ and sign in with "password". It serves
src/helpers/web/companion/*.html straight from disk (reload to see edits) and answers
the same /login, /api/command and /api/farscape requests as the firmware, with made-up
contacts and a message heard every few seconds. Not used by the firmware build.
"""
import argparse
import hashlib
import json
import pathlib
import random
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

ROOT = pathlib.Path(__file__).resolve().parent.parent
PAGES = ROOT / "src/helpers/web/companion"
MAX_TEXT_LEN = 160
HISTORY = 400
MAX_CONTACTS = 350

lock = threading.Lock()
dev = {
    "boot": random.randint(1, 2**31),
    "rev": 0,
    "seq": 0,
    "name": "Farscape Test",
    "key": hashlib.sha256(b"self").hexdigest(),
    "password": "password",
    "token": "",
    "ssid": "HomeNet",
    "setup_allowed": True,
    "channels": [{"i": 0, "name": "Public"}, {"i": 1, "name": "#local"}],
    "manual_add": False,
    "app_connected": False,
    "autoadd_config": 0,
    "autoadd_hops": 0,
    "history": [],
}
NAMES = ["Alice", "Bob 🚲", "Desk Node", "Hilltop Repeater", "Cafe Room", "Weather Sensor", "Carol"]
TYPES = [1, 1, 1, 2, 3, 4, 1]
CONTACTS = [
    {"key": hashlib.sha256(n.encode()).hexdigest(), "name": n, "type": t,
     "heard": int(time.time()) - random.randint(60, 90000), "direct": random.random() < 0.5, "fav": n == "Alice"}
    for n, t in zip(NAMES, TYPES)
]
CHATTER = ["anyone on?", "heard you 5/5", "@[Farscape Test] are you there?", "testing from the hill",
           "rain on the way", "morning all", "great signal today, three hops to the coast"]


def add(**m):
    dev["seq"] += 1
    dev["rev"] += 1
    m.update(seq=dev["seq"], rev=dev["rev"])
    m.setdefault("ts", int(time.time()))
    m.setdefault("out", False)
    dev["history"].append(m)
    del dev["history"][:-HISTORY]
    return m


def touch(m):
    dev["rev"] += 1
    m["rev"] = dev["rev"]


def chatter():
    while True:
        time.sleep(random.uniform(4, 9))
        with lock:
            if random.random() < 0.7:
                add(ch=random.choice(dev["channels"])["i"], name=random.choice(["Alice", "Bob 🚲", "Carol"]),
                    text=random.choice(CHATTER))
            else:
                c = random.choice([c for c in CONTACTS if c["type"] == 1])
                add(peer=c["key"], name=c["name"], text=random.choice(CHATTER))
            for m in dev["history"]:  # acks arrive for pending direct messages
                if m.get("st") == "pending" and random.random() < 0.8:
                    m["st"] = "delivered" if random.random() < 0.8 else "unconfirmed"
                    touch(m)


class Handler(BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        pass

    def send(self, code, body, ctype="application/json; charset=utf-8"):
        data = body if isinstance(body, bytes) else (body if isinstance(body, str) else json.dumps(body)).encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Cache-Control", "no-store")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def authed(self):
        return dev["token"] and self.headers.get("X-Auth-Token") == dev["token"]

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def do_GET(self):
        url = urlparse(self.path)
        if url.path == "/":
            return self.send(200, (PAGES / "login.html").read_bytes(), "text/html; charset=utf-8")
        if url.path == "/app":
            return self.send(200, (PAGES / "app.html").read_bytes(), "text/html; charset=utf-8")
        if url.path == "/favicon.ico":
            return self.send(404, b"", "text/plain")
        if url.path == "/api/farscape":
            return self.api(False, parse_qs(url.query), b"")
        self.send(404, b"Not found", "text/plain")

    def do_POST(self):
        url = urlparse(self.path)
        body = self.body()
        if url.path == "/login":
            if body.decode() != dev["password"]:
                return self.send(401, b"Bad password", "text/plain")
            if not dev["token"]:
                dev["token"] = "%032X" % random.getrandbits(128)
            return self.send(200, dev["token"].encode(), "text/plain")
        if not self.authed():
            return self.send(401, b"Unauthorized", "text/plain")
        if url.path == "/api/command":
            return self.send(200, self.cli(body.decode()).encode(), "text/plain")
        if url.path == "/api/farscape":
            return self.api(True, parse_qs(url.query), body)
        if url.path == "/api/firmware-update":
            return self.send(200, b"OK", "text/plain")
        self.send(404, b"Not found", "text/plain")

    def cli(self, cmd):
        with lock:
            if cmd.startswith("set name "):
                dev["name"] = cmd[9:][:31]
                return "OK"
            if cmd.startswith("set wifi.ssid "):
                dev["ssid"] = cmd[14:]
                return "OK - connecting to " + dev["ssid"]
            if cmd.startswith("set wifi.pwd"):
                return "OK"
            if cmd == "set wifi.clear":
                dev["ssid"] = ""
                return "OK - Wi-Fi forgotten"
            if cmd.startswith("set setup.ap "):
                dev["setup_allowed"] = cmd.endswith("on")
                return "OK"
            if cmd.startswith("set web.password "):
                pwd = cmd[17:]
                if not 4 <= len(pwd) <= 32:
                    return "Err - use 4 to 32 characters"
                dev["password"] = pwd
                return "OK - sign in again with the new password"
            if cmd == "reboot":
                dev["boot"] = random.randint(1, 2**31)
                dev["history"].clear()
                dev["rev"] = dev["seq"] = 0
                return "OK"
        return "Unknown command"

    def api(self, post, q, body):
        if not self.authed():
            return self.send(401, b"Unauthorized", "text/plain")
        op = q.get("op", [""])[0]
        arg = lambda k, d=None: q.get(k, [d])[0]
        with lock:
            if not post and op == "state":
                connected = bool(dev["ssid"])
                return self.send(200, {
                    "boot": dev["boot"], "rev": dev["rev"], "name": dev["name"], "key": dev["key"],
                    "time": int(time.time()), "version": "v1.19.0-mock",
                    "radio": {"freq": 915.0, "bw": 250.0, "sf": 10, "cr": 5, "tx": 22},
                    "wifi": {"ssid": dev["ssid"], "connected": connected, "ip": "192.168.1.50" if connected else "",
                             "setupNetwork": not connected, "setupNetworkAllowed": dev["setup_allowed"]},
                    "defaultPassword": dev["password"] == "password", "historySize": HISTORY,
                    "limits": {"direct": MAX_TEXT_LEN, "channel": MAX_TEXT_LEN - len(dev["name"].encode()) - 2},
                    "contacts": len(CONTACTS), "maxContacts": MAX_CONTACTS, "appConnected": dev["app_connected"],
                    "autoAdd": {"manual": dev["manual_add"], "config": dev["autoadd_config"],
                                "hops": dev["autoadd_hops"]},
                    "channels": dev["channels"]})
            if not post and op == "contacts":
                off = int(arg("offset", 0))
                items = CONTACTS[off:off + 4]  # small pages, to exercise paging
                nxt = off + 4 if off + 4 < len(CONTACTS) else None
                return self.send(200, {"total": len(CONTACTS), "items": items, "next": nxt})
            if not post and op == "messages":
                since = int(arg("since", 0))
                items = sorted((({"seq": m["seq"], "rev": m["rev"], "del": True} if m.get("del") else m)
                                for m in dev["history"] if m["rev"] > since), key=lambda m: m["rev"])
                more = len(items) > 25
                items = items[:25]
                cursor = items[-1]["rev"] if items else since
                return self.send(200, {"boot": dev["boot"], "rev": dev["rev"], "items": items, "cursor": cursor,
                                       "more": more})
            if post and op == "send":
                to = arg("to", "")
                text = body.decode("utf-8")
                if to.startswith("c"):
                    limit = MAX_TEXT_LEN - len(dev["name"].encode()) - 2
                    if len(body) > limit:
                        return self.send(400, {"error": "text too long for one channel message"})
                    add(ch=int(to[1:]), name=dev["name"], text=text, out=True)
                else:
                    c = next((c for c in CONTACTS if c["key"] == to[1:]), None)
                    if not c:
                        return self.send(404, {"error": "no such contact"})
                    if len(body) > MAX_TEXT_LEN:
                        return self.send(400, {"error": "text too long for one message"})
                    add(peer=c["key"], name=c["name"], text=text, out=True, st="pending")
                return self.send(200, {"ok": True})
            if post and op == "channel-add":
                name = body.decode().split("\n")[0]
                used = {c["i"] for c in dev["channels"]}
                i = next(i for i in range(40) if i not in used)
                dev["channels"].append({"i": i, "name": name})
                return self.send(200, {"ok": True, "i": i})
            if post and op == "channel-remove":
                i = int(arg("i", -1))
                dev["channels"] = [c for c in dev["channels"] if c["i"] != i]
                return self.send(200, {"ok": True})
            if post and op == "contact-add":
                key, typ, name = (arg("key") or "").lower(), arg("type", "0"), body.decode("utf-8", "replace")
                if len(key) != 64 or any(ch not in "0123456789abcdef" for ch in key):
                    return self.send(400, {"error": "public key must be 64 hex digits"})
                if typ not in ("1", "2", "3", "4"):
                    return self.send(400, {"error": "type must be 1 to 4"})
                if not 1 <= len(body) <= 31 or any(ord(ch) < 0x20 for ch in name):
                    return self.send(400, {"error": "name must be 1 to 31 bytes of UTF-8"})
                if key == "0" * 64 or key == dev["key"]:
                    return self.send(400, {"error": "that public key can't be added"})
                if any(c["key"] == key for c in CONTACTS):
                    return self.send(409, {"error": "already in your contacts"})
                if len(CONTACTS) >= MAX_CONTACTS:
                    return self.send(409, {"error": "the contact list is full"})
                CONTACTS.append({"key": key, "name": name, "type": int(typ), "heard": 0, "direct": False, "fav": False})
                return self.send(200, {"ok": True})
            if post and op == "contact-remove":
                key = (arg("key") or "").lower()
                if not any(c["key"] == key for c in CONTACTS):
                    return self.send(404, {"error": "no such contact"})
                CONTACTS[:] = [c for c in CONTACTS if c["key"] != key]
                return self.send(200, {"ok": True})
            if post and op == "history-clear":
                to = arg("to", "")
                if to.startswith("c") and to[1:].isdigit():
                    match = lambda m: m.get("ch") == int(to[1:])
                elif to.startswith("d") and len(to) == 65:
                    match = lambda m: m.get("peer") == to[1:].lower()
                else:
                    return self.send(400, {"error": "bad conversation"})
                n = 0
                for m in dev["history"]:
                    if not m.get("del") and match(m):
                        for k in [k for k in m if k not in ("seq", "rev", "ts", "out")]:
                            del m[k]
                        m["del"] = True
                        touch(m)
                        n += 1
                return self.send(200, {"ok": True, "cleared": n})
            if post and op == "autoadd":
                try:
                    manual = arg("manual")
                    config = int(arg("config", dev["autoadd_config"]))
                    hops = int(arg("hops", dev["autoadd_hops"]))
                except ValueError:
                    return self.send(400, {"error": "bad settings"})
                if manual is None:
                    return self.send(400, {"error": "missing settings"})
                if not (0 <= config <= 31 and 0 <= hops <= 64):
                    return self.send(400, {"error": "bad settings"})
                dev["manual_add"] = manual == "1"
                dev["autoadd_config"], dev["autoadd_hops"] = config, hops
                return self.send(200, {"ok": True})
            if post and op in ("advert", "clock"):
                return self.send(200, {"ok": True})
        self.send(404, b"Unknown op", "text/plain")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8080)
    ap.add_argument("--quiet", action="store_true", help="no made-up traffic")
    ap.add_argument("--seed", type=int, help="repeatable made-up data (for screenshots)")
    ap.add_argument("--app-connected", action="store_true", help="report a MeshCore app as connected")
    args = ap.parse_args()
    dev["app_connected"] = args.app_connected
    if args.seed is not None:
        random.seed(args.seed)
        for c in CONTACTS:
            c["heard"] = int(time.time()) - random.randint(60, 90000)
    with lock:
        for i in range(12):
            add(ch=0, name=random.choice(["Alice", "Bob 🚲", "Carol"]), text=random.choice(CHATTER),
                ts=int(time.time()) - 3600 * (12 - i))
        add(peer=CONTACTS[0]["key"], name="Alice", text="hi from Alice", ts=int(time.time()) - 600)
    if not args.quiet:
        threading.Thread(target=chatter, daemon=True).start()
    print(f"Farscape companion mock on http://127.0.0.1:{args.port}/ (password: password)")
    ThreadingHTTPServer(("127.0.0.1", args.port), Handler).serve_forever()


if __name__ == "__main__":
    main()
