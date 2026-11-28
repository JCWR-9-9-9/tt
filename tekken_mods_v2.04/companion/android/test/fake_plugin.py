"""A stand-in for the console: the same line protocol, the same replies, driven by the same rules.

It is deliberately written from PROTOCOL.md alone, so if the doc and the app disagree, this test fails -
which is the point. State is in memory; nothing here knows about the real plugin.
"""
import json, socket, threading, sys

PIN = "4271"
stats = {"conn": 0, "req": 0, "err": 0}


class World:
    def __init__(self):
        self.slot = 1
        self.speed = 0
        self.ovl = 0
        self.stk = [3, 7]
        self.recording = False
        self.playing = False
        self.health_on = False
        self.health_mode = 0
        self.health_ok = True
        self.slots = {n: {"notation": "", "presses": [], "steps": 0, "src": None} for n in range(1, 11)}

    def full_slots(self):
        return [str(n) for n in range(1, 11) if self.slots[n]["src"]]

    def health_name(self):
        # menu_logic.h: menu_value(), index for index with HEALTH_* - this is the list the plugin sends
        names = ["Normal", "Infinite", "1-Hit", "Damage 80%", "Damage 60%", "Damage 50%",
                 "Damage 105%", "Damage 110%", "Damage 120%", "Damage 150%", "Damage 200%"]
        return names[self.health_mode] if 0 <= self.health_mode < len(names) else "?"


# rm_health_choice(): the percent the phone sends is matched against the menu's own DMG list by
# distance, and a tie keeps the earlier (smaller) step. Index 0 (Normal) is not a writable percent.
DMG_TABLE = [(80, 3), (60, 4), (50, 5), (105, 6), (110, 7), (120, 8), (150, 9), (200, 10)]


def health_obj(w):
    return {"ok": w.health_ok, "mode": w.health_mode, "name": w.health_name()}


def handle(w, req):
    if not isinstance(req, dict):
        return {"ok": False, "err": "args"}
    pin = req.get("pin")
    if not isinstance(pin, str) or len(pin) != 4 or pin != PIN:
        return {"ok": False, "err": "pin"}
    cmd = req.get("cmd", "")

    if cmd == "hello":
        return {"ok": True, "svc": "tkcm", "plugin": "2.28", "installer": "02.09",
                "proto": 1, "tid": "CUSA06014", "game": True}
    if cmd == "cap":
        return {"ok": True,
                "speeds": ["100%", "75%", "50%", "33%", "25%"],
                "ovls": ["Auto", "PS4", "Pro A", "Pro B", "Linear", "Off"],
                "gaps": {"def": 20, "zero": 0, "frames_per_cs": 1, "max": 500},
                "limits": {"steps": 18000, "slots": 10, "notation": 96},
                "buttons": ["1", "2", "3", "4", "5", "6", "7", "8"]}
    if cmd == "state":
        return {"ok": True, "slot": w.slot, "slots_full": w.full_slots(), "speed": w.speed,
                "ovl": w.ovl, "stk": w.stk, "recording": w.recording, "playing": w.playing,
                "menu_open": False, "health": health_obj(w), "cfg_dirty": False}
    if cmd == "ping":
        return {"ok": True, "t": 1234}
    if cmd == "slots":
        out = []
        for n in range(1, 11):
            s = w.slots[n]
            e = {"n": n, "full": bool(s["src"]), "steps": s["steps"],
                 "presses": len(s["presses"]), "notation": s["notation"]}
            if s["src"]:
                e["src"] = s["src"]     # absent on an empty slot, as the doc says
            out.append(e)
        return {"ok": True, "slots": out}
    if cmd == "slot":
        n = req.get("n", w.slot)
        if not isinstance(n, int) or not 1 <= n <= 10:
            return {"ok": False, "err": "slot"}
        s = w.slots[n]
        if not s["src"]:
            return {"ok": False, "err": "empty"}
        return {"ok": True, "n": n, "full": True, "steps": s["steps"],
                "notation": s["notation"], "presses": s["presses"]}
    if cmd == "save":
        n = req.get("n", w.slot)
        if not isinstance(n, int) or not 1 <= n <= 10:
            return {"ok": False, "err": "slot"}
        if w.recording:
            return {"ok": False, "err": "busy"}
        nt = req.get("notation")
        pl = req.get("presses")
        if nt is None and not pl:
            return {"ok": False, "err": "args"}
        if nt is not None and nt == "" and not pl:
            return {"ok": False, "err": "args"}
        if nt is not None and not isinstance(nt, str):
            return {"ok": False, "err": "args"}
        if nt is not None:
            parts = [p for p in nt.replace("~", ",").split(",") if p]
            if not parts:
                return {"ok": False, "err": "notation", "at": 0}
            w.slots[n] = {"notation": nt, "presses": [{"b": p, "cs": 20, "hold": 3} for p in parts],
                          "steps": len(parts) * 10 - 1, "src": "maker"}
        else:
            if not isinstance(pl, list) or not pl:
                return {"ok": False, "err": "args"}
            for p in pl:
                if not isinstance(p, dict) or "b" not in p:
                    return {"ok": False, "err": "args"}
            w.slots[n] = {"notation": ",".join(p["b"] for p in pl), "presses": pl,
                          "steps": sum(p.get("hold", 3) + p.get("cs", 20) for p in pl), "src": "maker"}
        s = w.slots[n]
        return {"ok": True, "n": n, "steps": s["steps"], "presses": len(s["presses"])}
    if cmd == "delete":
        n = req.get("n", w.slot)
        if not isinstance(n, int) or not 1 <= n <= 10:
            return {"ok": False, "err": "slot"}
        if w.recording:
            return {"ok": False, "err": "busy"}
        w.slots[n] = {"notation": "", "presses": [], "steps": 0, "src": None}
        return {"ok": True, "n": n}
    if cmd == "settings":
        changed = []
        if "slot" in req:
            n = req["slot"]
            if not isinstance(n, int) or not 1 <= n <= 10:
                return {"ok": False, "err": "args"}
            w.slot = n
            changed.append("slot")
        if "speed" in req:
            v = req["speed"]
            if not isinstance(v, int) or not 0 <= v < 5:
                return {"ok": False, "err": "args"}
            w.speed = v
            changed.append("speed")
        if "ovl" in req:
            v = req["ovl"]
            if not isinstance(v, int) or not 0 <= v < 6:
                return {"ok": False, "err": "args"}
            w.ovl = v
            changed.append("ovl")
        if "stk" in req:
            v = req["stk"]
            if not isinstance(v, list) or len(v) != 2:
                return {"ok": False, "err": "args"}
            w.stk = v
            changed.append("stk")
        if not changed:
            return {"ok": False, "err": "args"}
        return {"ok": True, "changed": changed}
    if cmd == "record":
        if w.recording or w.playing:
            return {"ok": False, "err": "busy"}
        w.recording = True
        return {"ok": True, "recording": True}
    if cmd == "play":
        n = req.get("n", w.slot)
        if not isinstance(n, int) or not 1 <= n <= 10:
            return {"ok": False, "err": "slot"}
        if w.recording or w.playing:
            return {"ok": False, "err": "busy"}
        if not w.slots[n]["src"]:
            return {"ok": False, "err": "empty"}
        w.playing = True
        return {"ok": True, "playing": True}
    if cmd == "stop":
        w.recording = False
        w.playing = False
        return {"ok": True, "recording": False, "playing": False}
    if cmd == "health":
        on = req.get("on", False)
        if not isinstance(on, bool):
            return {"ok": False, "err": "args"}
        if not on:
            w.health_on = False
            w.health_mode = 0
        else:
            dmg = req.get("dmg", 100)
            if not isinstance(dmg, int) or not 50 <= dmg <= 200:
                return {"ok": False, "err": "args"}
            # nearest writable percent, ties to the smaller - the rule rm_health_choice() implements
            best = None
            dist = 1 << 30
            for pct, mode in DMG_TABLE:
                d = abs(pct - dmg)
                if d <= dist:
                    dist = d
                    best = mode
            w.health_on = True
            w.health_mode = best
        return {"ok": True, "health": health_obj(w)}
    return {"ok": False, "err": "cmd"}


def serve(conn, w):
    f = conn.makefile("rwb")
    while True:
        line = f.readline()
        if not line:
            break
        stats["req"] += 1
        try:
            req = json.loads(line.decode())
        except Exception:
            resp = {"ok": False, "err": "args"}
        else:
            resp = handle(w, req)
        if not resp.get("ok"):
            stats["err"] += 1
        f.write((json.dumps(resp, separators=(",", ":")) + "\n").encode())
        f.flush()


def main():
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 9876
    s = socket.socket()
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(("127.0.0.1", port))
    s.listen(4)
    w = World()
    print(f"fake plugin on {port} pin={PIN}", flush=True)
    while True:
        c, _ = s.accept()
        stats["conn"] += 1
        threading.Thread(target=serve, args=(c, w), daemon=True).start()


if __name__ == "__main__":
    main()
