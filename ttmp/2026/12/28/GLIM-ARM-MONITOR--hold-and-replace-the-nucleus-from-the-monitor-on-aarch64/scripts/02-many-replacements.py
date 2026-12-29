"""02-many-replacements.py NAME SECONDS [key=value ...] — hold, continue and replace a
nucleus whose programs run, at random moments, and count what goes wrong."""
import http.client, json, os, random, subprocess, sys, time
name, seconds, more = "often-" + sys.argv[1], float(sys.argv[2]), sys.argv[3:]
run = f"out/run/{name}"; subprocess.run(["rm", "-rf", run])
m = subprocess.Popen(["tools/aarch64/qemu.sh", "monitor=on", *more], stdout=subprocess.DEVNULL,
    env=dict(os.environ, UEFI="1", KEEP="1", WAIT=str(int(seconds + 30)), RUN=name, PROCESSORS="4"))
key = open("out/key").read().strip()
def ask(method, path):
    c = http.client.HTTPConnection(address, timeout=5); c.request(method, path, None, {"Glimmung-Key": key}); r = c.getresponse(); return r.status, r.read().decode()
count = {}; slowest = 0
try:
    for _ in range(400):
        time.sleep(0.05)
        if os.path.exists(run + "/serial.txt") and "network is there" in open(run + "/serial.txt", errors="replace").read(): break
    address = open(run + "/address").read().strip(); end = time.time() + seconds
    while time.time() < end:
        time.sleep(random.random() * 0.05)
        for _ in range(random.randrange(4)):
            state = json.loads(ask("POST", "/freeze")[1]); ps = [p["state"] for p in state["nucleus"]["processors"]]
            what = "held" if all(p in ("held", "not started") for p in ps) else "NOT HELD " + ",".join(ps)
            count[what] = count.get(what, 0) + 1
            if what != "held": # late, or never?
                time.sleep(0.1); ps = [p["state"] for p in json.loads(ask("GET", "/state")[1])["nucleus"]["processors"]]
                what = "100 ms later: " + ",".join(ps); count[what] = count.get(what, 0) + 1
            if random.random() < 0.7: ask("POST", "/continue"); time.sleep(random.random() * 0.01)
        t = time.time(); status, text = ask("POST", "/nucleus"); slowest = max(slowest, time.time() - t)
        what = "replaced" if status == 200 else "REFUSED " + text[:90]; count[what] = count.get(what, 0) + 1
        if status != 200: # does it only need longer?
            t = time.time()
            while status != 200 and time.time() - t < 5: status, text = ask("POST", "/nucleus")
            what = f"a second order: {status} after {(time.time() - t) * 1000:.0f} ms"; count[what] = 1
            if status != 200: break
finally:
    m.terminate(); m.wait()
log = open(run + "/serial.txt", errors="replace").read()
print(name, count, f"slowest {slowest*1000:.0f} ms;", log.count("nucleus: boot 1, start"), "starts in the log;", sorted({l for l in log.splitlines() if "fault" in l or "crashed" in l or "I stop" in l or "is later" in l})[:5])
