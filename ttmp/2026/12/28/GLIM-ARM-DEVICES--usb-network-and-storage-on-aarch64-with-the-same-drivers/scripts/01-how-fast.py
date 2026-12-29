"""01-how-fast.py NAME [key=value ...] — start the Arm system with a network, ask it
100 times for a short text, one after the other, and say how long the answers took."""
import http.client, os, subprocess, sys, time

name, more = "speed-" + sys.argv[1], sys.argv[2:]
run = f"out/run/{name}"
subprocess.run(["rm", "-rf", run])
machine = subprocess.Popen(
    ["tools/aarch64/qemu.sh", "network=on", *more], stdout=subprocess.DEVNULL,
    env=dict(os.environ, UEFI="1", KEEP="1", WAIT="50", RUN=name,
             PROCESSORS=os.environ.get("PROCESSORS", "3")))
key = open("out/web-key").read().strip()
try:
    end = time.time() + 40
    while time.time() < end:
        try:
            if "the network is there" in open(run + "/serial.txt",
                                              errors="replace").read():
                break
        except OSError:
            pass
        time.sleep(0.05)
    address = open(run + "/web-address").read().strip()
    took = []
    end = time.time() + 20
    while len(took) < 100 and time.time() < end:
        t = time.time()
        try:
            c = http.client.HTTPConnection(address, timeout=5)
            c.request("GET", "/services/counter", None, {"Glimmung-Key": key})
            c.getresponse().read()
            took.append((time.time() - t) * 1000)
        except (OSError, http.client.HTTPException) as e:
            print("no answer:", repr(e)[:80])
    first = took[:8]
    took.sort()
    if took:
        print(f"{name}: {len(took)} answers, middle {took[len(took) // 2]:.1f} ms, "
              f"longest {took[-1]:.1f} ms, first ones",
              *(f"{t:.0f}" for t in first))
    print(*[l for l in open(run + "/serial.txt", errors="replace")
            if "woken" in l][:3], end="")
finally:
    machine.terminate()
    machine.wait()
