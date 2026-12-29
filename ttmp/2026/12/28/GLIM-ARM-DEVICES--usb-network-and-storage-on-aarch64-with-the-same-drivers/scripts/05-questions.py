import http.client, json, os, subprocess, sys, threading, time
name, more = "asks-" + sys.argv[1], sys.argv[2:]
run = f"out/run/{name}"; subprocess.run(["rm", "-rf", run])
m = subprocess.Popen(["tools/aarch64/qemu.sh", "network=on", *more], stdout=subprocess.DEVNULL, env=dict(os.environ, UEFI="1", KEEP="1", WAIT="90", RUN=name))
key = open("out/web-key").read().strip(); counter = open("services/counter/service.js").read()
def ask(method, path, body=None):
    c = http.client.HTTPConnection(address, timeout=30); c.request(method, path, body, {"Glimmung-Key": key}); r = c.getresponse(); return r.status, r.read().decode()
try:
    for _ in range(600):
        time.sleep(0.05)
        if os.path.exists(run + "/serial.txt") and "the network is there" in open(run + "/serial.txt", errors="replace").read(): break
    address = open(run + "/web-address").read().strip(); time.sleep(0.5)
    print(name, ask("POST", "/services/asker", """service('asker').call('run', { takes: { times: 'number' }, returns: 'number',
      run: async ({ use, times }) => { const c = await use('counter'); let last = 0; for (let i = 0; i < times; i++) last = await c.increment(1); return last; } })""")[0])
    for n in (500, 1000, 2000):
        t = time.time(); r = ask("POST", "/services/asker/call", json.dumps({"call": "run", "args": [n]})); print(f"{name}: {n} questions in {time.time()-t:.2f} s {r[0]}", flush=True)
    for n in (500, 1000, 2000):
        got = []; t = time.time(); th = threading.Thread(target=lambda: got.append(ask("POST", "/services/asker/call", json.dumps({"call": "run", "args": [n]})))); th.start(); k = 0
        while th.is_alive(): ask("POST", "/services/counter", f"// {k}\n" + counter); k += 1
        print(f"{name}: {n} questions with {k} replacements in {time.time()-t:.2f} s {got[0]}", flush=True)
finally:
    m.terminate(); m.wait()
