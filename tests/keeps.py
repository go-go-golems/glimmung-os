"""keeps.py DISK LOG [monitor] — what services keep on the memory card. A machine is
started, a setting is changed, and the machine loses its power as soon as the answer
is here. The next one has to know the setting. Without "monitor" the USB driver is a
program."""
import fcntl, http.client, json, os, signal, subprocess, sys, time

DISK, NAME = sys.argv[1:3]
MONITOR = "monitor=on" if "monitor" in sys.argv else "network=on"
RUN = f"out/run/{NAME}"
KEY = open("out/web-key").read().strip()
HEATER = open("tests/heater.js").read()
COUNTER = open("services/counter/service.js").read()
QEMU = os.environ.get("QEMU", "tools/qemu.sh")  # or that for Arm
bad = 0


def check(ok, what, more=""):
    global bad
    bad += not ok
    print("ok    " if ok else "FAILED", what, "" if ok else str(more)[:300],
          flush=True)


class Machine:
    def __init__(self, more=()):
        subprocess.run(["rm", "-rf", RUN])
        env = dict(os.environ, KEEP="1", WAIT="60", RUN=NAME, DISK=DISK,
                   PROCESSORS="3")
        self.process = subprocess.Popen([QEMU, MONITOR, *more],
                                        env=env, stdout=subprocess.DEVNULL,
                                        start_new_session=True)
        for _ in range(100):
            if os.path.exists(RUN + "/web-address"):
                self.address = open(RUN + "/web-address").read().strip()
                if self.address:
                    break
            time.sleep(0.05)

    def ask(self, method, path, body=None):
        c = http.client.HTTPConnection(self.address, timeout=10)
        c.request(method, path, body, {"Glimmung-Key": KEY})
        r = c.getresponse()
        return r.status, r.read().decode()

    def js(self, text):
        status, body = self.ask("POST", "/js/eval", text)
        return json.loads(body) if status == 200 else body.strip()

    def services(self):
        try:
            return {s["name"]: s for s in json.loads(self.ask("GET", "/services")[1])}
        except (OSError, http.client.HTTPException, ValueError):
            return {}

    def until(self, what, seconds=20):
        end = time.time() + seconds
        while time.time() < end:
            if what(self.services()):
                return True
            time.sleep(0.05)
        return False

    def kept(self):
        return self.until(lambda s: s and all(x["serves"] and x["kept"]
                                              for x in s.values()))

    def cut(self):
        """the power goes, without a warning to anybody"""
        os.killpg(self.process.pid, signal.SIGKILL)
        self.process.wait()
        # the simulator holds the card until it is really gone
        with open(DISK, "r+b") as f:
            for _ in range(200):
                try:
                    return fcntl.lockf(f, fcntl.LOCK_EX | fcntl.LOCK_NB)
                except OSError:
                    time.sleep(0.05)

    def log(self):
        return open(RUN + "/serial.txt", errors="replace").read()


m = Machine()
check(m.kept(), "the store opens", m.services())
status, text = m.ask("POST", "/services/heater", HEATER)
check(status == 200, "a service is installed", text)
check(m.js("(await use('heater')).set(63)") == 63, "its setting is changed")
m.js("await (await use('heater')).warm()")
m.cut()

m = Machine()
check(m.until(lambda s: "heater" in s and s["heater"]["serves"]),
      "after a loss of power the installed service is there", m.services())
state = m.js("await (await use('heater')).look()")
check(state == {"now": 15, "goal": 63, "name": "one"},
      "its setting is as it was, and the rest begins again", state)

# another version of a service from the bundle, and a setting in many steps
m.ask("POST", "/services/counter", COUNTER.replace("value: 40", "value: 100"))
for i in range(200):
    m.js(f"await (await use('heater')).set({i})")
m.cut()
m = Machine()
check(m.until(lambda s: "heater" in s and s["heater"]["serves"])
      and m.kept(), "it starts again", m.services())
time.sleep(0.3)
check(m.js("await (await use('heater')).look()")["goal"] == 199,
      "the last of 200 changes is there")
source = m.ask("GET", "/services/counter/source")[1]
check("value: 100" in source, "the installed counter takes the bundle's place",
      source)

# a broken service, and one that ends: the setting comes back from the card
m.js("await (await use('heater')).set(77)")
m.ask("POST", "/services/heater/js/eval", "native.end()")
check(m.until(lambda s: s["heater"]["serves"]), "it has begun again")
check(m.js("await (await use('heater')).look()")["goal"] == 77,
      "a service that has ended gets its setting back")

# a new version with one more setting
newer = HEATER.replace("name: 'one' }", "name: 'one', limit: 90 }")
status, text = m.ask("POST", "/services/heater", newer)
state = m.js("await (await use('heater')).look()")
check(state == {"now": 15, "goal": 77, "name": "one", "limit": 90},
      "a new version has the old settings and its new one", state)

# the card is taken out: everything goes on, and nothing is kept
subprocess.run(["tools/ask-qemu", "eject -f card"],
               env=dict(os.environ, RUN=NAME, UNTIL=""), timeout=10)
m.js("await (await use('heater')).set(80)")
m.js("await (await use('heater')).set(81)")
check(m.until(lambda s: s and not s["heater"]["kept"]),
      "without a card the list says that nothing is kept", m.services())
check(m.js("await (await use('heater')).look()")["goal"] == 81,
      "and the service goes on")
subprocess.run(["tools/ask-qemu", f"change card {DISK} raw"],
               env=dict(os.environ, RUN=NAME, UNTIL=""), timeout=10)
check(m.kept(), "the card is back", m.log()[-600:])
time.sleep(0.5)
m.cut()
m = Machine()
check(m.kept(), "it starts again", m.services())
time.sleep(0.3)
state = m.js("await (await use('heater')).look()")
check(state["goal"] == 81, "what was changed without a card was written later",
      state)

check(m.ask("DELETE", "/services/heater")[0] == 200, "it is removed")
m.cut()
m = Machine()
check(m.kept() and "heater" not in m.services(), "and stays away", m.services())
log = m.log()
check("has failed" not in log and "I stop here" not in log, "nobody has failed", log)
m.cut()
print(f"keeps: {bad} failed")
sys.exit(bad > 0)
