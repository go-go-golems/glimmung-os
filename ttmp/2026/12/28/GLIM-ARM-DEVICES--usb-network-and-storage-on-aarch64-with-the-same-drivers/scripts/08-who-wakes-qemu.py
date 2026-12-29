"""Starts machines that crash and restart. For each one that is not back after 8.5 s: when QEMU
reported the reset, how fast the serial log grows, what the processor executes, and which of
QEMU's threads use time."""
import json, os, re, socket, subprocess, threading, time
def threads(pid):
    r = {}
    for t in os.listdir(f"/proc/{pid}/task"):
        try:
            s = open(f"/proc/{pid}/task/{t}/stat").read(); name = s[s.index("(")+1:s.rindex(")")]; f = s[s.rindex(")")+2:].split()
            r[f"{name}/{t}"] = (int(f[11]) + int(f[12]), f[0])
        except OSError: pass
    return r
def one(i, out):
    n = f"s{i}"; subprocess.run(["rm", "-rf", f"out/run/{n}"]); q = f"out/{n}.sock"
    if os.path.exists(q): os.remove(q)
    t0 = time.time(); now = lambda: round(time.time() - t0, 2)
    m = subprocess.Popen(["taskset", "-c", "5-9,15-19", "tools/aarch64/qemu.sh", "trial=null"], stdout=subprocess.DEVNULL,
        env=dict(os.environ, UEFI="1", WAIT="32", RUN=n, PROCESSORS="1", MORE=f"-qmp unix:{q},server=on,wait=off" + (" -netdev user,id=quiet,restrict=on -object filter-buffer,id=awake,netdev=quiet,interval=100000" if i % 2 else "")))
    s = socket.socket(socket.AF_UNIX)
    while True:
        try: s.connect(q); break
        except OSError: time.sleep(0.02)
    f = s.makefile("rw"); lock = threading.Lock(); ev = []; answers = []
    f.readline(); f.write('{"execute":"qmp_capabilities"}\n'); f.flush()
    def listen():
        try:
            for line in f:
                d = json.loads(line)
                if "event" in d: ev.append((now(), d["event"]))
                elif isinstance(d.get("return"), str): answers.append(d["return"])
        except (OSError, ValueError): pass
    threading.Thread(target=listen, daemon=True).start()
    log = f"out/run/{n}/serial.txt"
    def ends(): return open(log, "rb").read().count(b"UEFI firmware")
    stored = back = None; seen = []
    while m.poll() is None:
        b = open(log, "rb").read() if os.path.exists(log) else b""
        if stored is None and b"record is stored" in b: stored = now()
        if back is None and b.count(b"loader: Glimmung OS") > 1: back = now()
        if stored and back is None and now() - stored > 3.5 + 1.2 * len(seen) and len(seen) < 4 and b.count(b"UEFI firmware") < 2:
            f.write(json.dumps({"execute": "query-version"}) + "\n"); f.flush(); seen.append(now()); time.sleep(0.7)
        time.sleep(0.03)
    out[i] = (stored, [e for e in ev], back, seen)
out = {}; ts = [threading.Thread(target=one, args=(i, out)) for i in range(20)]
[t.start() for t in ts]; [t.join() for t in ts]
for i in sorted(out):
    st, ev, back, seen = out[i]; r = ev[0][0] if ev else None
    kind = "woken every 100 ms" if i % 2 else "as before"
    late = "in time" if r and r - st < 1 else f"SLOW: stored {st}, asked for the version {seen[:1]}, reset {r}"
    print(f"{kind}: {late}")
