import json, os, socket, subprocess, sys, threading, time
def one(i, out):
    n = f"e{i}"; subprocess.run(["rm", "-rf", f"out/run/{n}"]); q = f"out/{n}.sock"
    if os.path.exists(q): os.remove(q)
    t0 = time.time()
    m = subprocess.Popen(["taskset", "-c", "5-9,15-19", "tools/aarch64/qemu.sh", "trial=null"], stdout=subprocess.DEVNULL,
        env=dict(os.environ, UEFI="1", WAIT="18", RUN=n, PROCESSORS="1", MORE=f"-qmp unix:{q},server=on,wait=off -gdb unix:out/{n}.gdb,server=on,wait=off"))
    s = socket.socket(socket.AF_UNIX)
    while True:
        try: s.connect(q); break
        except OSError: time.sleep(0.02)
    f = s.makefile("rw"); f.readline(); f.write('{"execute":"qmp_capabilities"}\n'); f.flush()
    ev = []
    def look():
        time.sleep(11)
        if ev: return
        r = subprocess.run(["gdb", "-q", "-batch", "-ex", f"target remote out/{n}.gdb", "-x", "out/stuck.gdb"], capture_output=True, text=True, timeout=10)
        open(f"out/{n}.stuck", "w").write(r.stdout + r.stderr[-500:])
    threading.Thread(target=look).start()
    try:
        for line in f:
            d = json.loads(line)
            if "event" in d: ev.append((round(time.time() - t0, 2), d["event"], d.get("data", {}).get("reason", "")))
    except (OSError, ValueError): pass
    m.wait()
    log = open(f"out/run/{n}/serial.txt", errors="replace").read()
    out[i] = ("good " if "end of run" in log else "STUCK", len(ev), ev[:6], ev[-2:])
out = {}
ts = [threading.Thread(target=one, args=(i, out)) for i in range(int(sys.argv[1]))]
[t.start() for t in ts]; [t.join() for t in ts]
for i in sorted(out): print(i, *out[i])
