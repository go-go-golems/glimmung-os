"""services.py ADDRESS [QUESTIONS] — a developer's way through the running system:
services in JavaScript are installed, used, replaced while somebody uses them, and
broken in every way that we know. After each accident the others still have to
answer."""
import http.client, json, sys, threading, time

ADDRESS = sys.argv[1]
# asked without a pause, and all of them have to be done within 20 seconds
QUESTIONS = int(sys.argv[2]) if len(sys.argv) > 2 else 20000
KEY = open("out/web-key").read().strip()
COUNTER = open("services/counter/service.js").read()
END = "native.end()"  # its process ends in the middle of a question
HANG = "native.limit(Infinity); for (;;);"  # and here nobody can interrupt it
good = bad = 0


def ask(method, path, body=None, key=KEY, patience=25):
    c = http.client.HTTPConnection(ADDRESS, timeout=patience)
    c.request(method, path, body, {"Glimmung-Key": key})
    r = c.getresponse()
    return r.status, r.read().decode()


def check(ok, what, more=""):
    global good, bad
    good, bad = good + bool(ok), bad + (not ok)
    if not ok:
        print("FAILED", what, str(more)[:300], flush=True)


def install(name, text):
    return ask("POST", "/services/" + name, text)


def js(text, name=None):
    path = f"/services/{name}/js/eval" if name else "/js/eval"
    status, body = ask("POST", path, text)
    return json.loads(body) if status == 200 else body.strip()


def alive(after):
    begun = time.time()
    status, _ = ask("GET", "/services")
    check(status == 200 and time.time() - begun < 1, "http answers after " + after)
    check(js("6 * 7") == 42, "the shell answers after " + after)


for i in range(100):  # until the machine is there
    try:
        status, body = ask("GET", "/services", patience=1)
        if status == 200 and body.count('"serves": true') == 2:
            break
    except OSError:
        pass
    time.sleep(0.1)
check(ask("GET", "/services", key="wrong")[0] == 403, "no key, no answer")

# use
check(js('const c = await use("counter"); await c.increment(1)') == 41, "41")
check("Promise<number>" in ask("GET", "/services/counter/js/import/doc")[1],
      "the generated documentation")
check('ask("increment"' in ask("GET", "/services/counter/js/import/src")[1],
      "the generated library")
check("The count is 41" in ask("GET", "/services/counter/docs")[1], "live docs")
check(ask("GET", "/services/counter/source")[1] == COUNTER, "the source")
said = json.loads(ask("POST", "/services/counter/call",
                      '{"call": "increment", "args": ["x"]}')[1])
check("amount" in said.get("error", ""), "a wrong argument", said)

# bad versions leave the old one alone
for text, why in (('service("counter").call("other", { run: () => 1 })', "missing"),
                  ('service("counter"', ""), ('service("else")', "the name"),
                  ("for (;;);", "interrupted"), ('throw Error("no")', "no"),
                  (COUNTER.replace(".state", ".start(() => { throw Error('ill') })"
                                   ".state"), "ill")):
    status, body = install("counter", text)
    check(status == 409 and why in body, "a bad version: " + text[:30], body)
    check(js("state.value", "counter") == 41, "the old one goes on", text[:30])
alive("bad versions")

# somebody asks without a pause while the counter is replaced
check(install("asker", """service('asker').call('run', {
  takes: { times: 'number' }, returns: 'number',
  run: async ({ use, times }) => {
    const c = await use('counter');
    let last = await c.increment(0);
    for (let i = 0; i < times; i++) {
      const next = await c.increment(1);
      if (next !== last + 1) throw Error(`${next} after ${last}`);
      last = next;
    }
    return last;
  } })""")[0] == 200, "asker")
answer = []
t = threading.Thread(target=lambda: answer.append(ask(
    "POST", "/services/asker/call", f'{{"call": "run", "args": [{QUESTIONS}]}}')))
t.start()
times = 0
while t.is_alive() and times < 100:
    status, body = install("counter", f"// {times}\n" + COUNTER)
    check(status == 200, "a replacement under load", body)
    times += 1
t.join()
check(answer[0][1] == f'{{"value":{QUESTIONS + 41}}}', "nobody noticed", answer)
check(times >= 10, "enough replacements while it asked", times)
print(f"{times} replacements during {QUESTIONS} questions")

# accidents
check(js("for (;;);") == "interrupted", "an endless loop")
alive("a loop")
install("rogue", "service('rogue').state({ n: 1 }).call('hi', { run: () => 'hi' })")
check(js("(async () => { for (;;) await 0; })()", "rogue") == "interrupted",
      "an endless chain of promises")
said = js(END, "rogue")
check("ended" in str(said), "it ends in the middle", said)
alive("an end")
time.sleep(0.5)
check(js("state.n", "rogue") == 1, "it was started again")
js("const all = []; for (;;) all.push([all, 'x'.repeat(100)]);", "rogue")
alive("no memory")
t = threading.Thread(target=js, args=(HANG, "rogue"))
t.start()
time.sleep(0.3)
alive("one that hangs")
status, body = install("rogue", "service('rogue').state({ n: 5 })"
                       ".call('hi', { run: () => 'hi' })")
check(status == 200 and js("state.n", "rogue") == 5, "a new one replaces it", body)
t.join()
deep = js("(function f() { return f() + 1; })()", "rogue")
check(isinstance(deep, str), "endless recursion", deep)
alive("no stack")
for i in range(3):
    js(END, "rogue")
    time.sleep(0.3)
status, body = ask("GET", "/services")
rogue = next(s for s in json.loads(body) if s["name"] == "rogue")
check(not rogue["serves"] and "failed" in rogue["why"],
      "it stays away after too many failures", rogue)
check(ask("DELETE", "/services/rogue")[0] == 200, "removed")
check(ask("GET", "/services/rogue/info")[0] == 409, "and gone")
alive("everything")
print(f"services: {good} checks passed, {bad} failed")
sys.exit(bad != 0)
