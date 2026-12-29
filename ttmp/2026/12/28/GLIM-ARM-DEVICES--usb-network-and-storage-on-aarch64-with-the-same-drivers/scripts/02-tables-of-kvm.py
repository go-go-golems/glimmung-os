"""02-tables-of-kvm.py NAME ADDRESS... — start the Arm system under KVM and stop it
after a few seconds. The kernel then writes what its interrupt unit (ITS) knows into
the machine's memory, and this shows 8 words from each ADDRESS (in hexadecimal)."""
import json, os, socket, subprocess, sys, time

name, places = "tables-" + sys.argv[1], sys.argv[2:]
where = f"out/{name}.sock"
if os.path.exists(where):
    os.remove(where)
machine = subprocess.Popen(
    ["tools/aarch64/qemu.sh", "network=on"], stdout=subprocess.DEVNULL,
    env=dict(os.environ, UEFI="1", KEEP="1", WAIT="20", RUN=name, PROCESSORS="3",
             MORE=f"-qmp unix:{where},server=on,wait=off"))
try:
    log = f"out/run/{name}/serial.txt"
    for _ in range(300):
        time.sleep(0.05)
        if os.path.exists(log) and "network is there" in open(
                log, errors="replace").read():
            break
    s = socket.socket(socket.AF_UNIX)
    s.connect(where)
    f = s.makefile("rw")

    def ask(what, **how):
        f.write(json.dumps({"execute": what, "arguments": how}) + "\n")
        f.flush()
        while True:
            answer = json.loads(f.readline())
            if "return" in answer or "error" in answer:
                return answer

    f.readline()
    ask("qmp_capabilities")
    ask("stop")
    for p in places:
        print(ask("human-monitor-command",
                  **{"command-line": f"xp /8gx 0x{p}"})["return"], end="")
finally:
    machine.terminate()
    machine.wait()
