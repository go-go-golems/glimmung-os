#!/usr/bin/env python3
"""Boot Glimmung A0 on QEMU virt and inspect a stalled guest from outside."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import select
import struct
import subprocess as sp
import sys
import tempfile
import time

ROOT = Path(__file__).resolve().parents[2]
IMAGES = ROOT / "out/arm64"
QEMU = "qemu-system-aarch64"
EVENT = struct.Struct("<QQQQHHI")
NAMES = ["unknown", "start", "frames", "take", "give", "trial", "trap", "end"]


def check(condition, why):
    if not condition:
        raise ValueError(why)


def read_meta():
    check((IMAGES / "manifest.json").is_file(),
          "build first with python3 tools/aarch64/build.py")
    meta = json.loads((IMAGES / "manifest.json").read_text())
    for name in ["lab.elf", "Image"]:
        data = (IMAGES / name).read_bytes()
        check(hashlib.sha256(data).hexdigest() == meta[name],
              f"{name} does not match manifest.json. Rebuild the kit.")
    check(data[56:60] == b"ARM\x64", "bad Image header")
    off, size, flags = struct.unpack_from("<QQQ", data, 8)
    s = meta["symbols"]
    check(off == 0x80000 and flags == 2 and s["_start"] == off + 0x40000000
          and size == s["__image_size"] == s["pool_end"] - s["_start"],
          "Image header does not match ELF")
    check(s["pool_end"] - s["pool"] == 4 * 1024 * 1024, "unexpected arena")
    return meta


COUNT = {"hang": 6, "leak": 206, "tidy": 207}


def decode(raw, s, mode="hang"):
    """Decode a fixed prefix captured while stopped, before any ring wrap."""
    count = COUNT[mode]
    check(len(raw) == 8 + count * EVENT.size and
          struct.unpack_from("<Q", raw)[0] == count, "bad length or count")
    kinds = [1, 2, 3, 4, 6, 5]
    if mode != "hang":
        kinds += [3] * 100 + [4] * (count - 107) + [7]
    out = []
    previous = 0
    for i, expected in enumerate(kinds):
        offset = 8 + i * EVENT.size
        seal, ticks, a, b, kind, cpu, _ = EVENT.unpack_from(raw, offset)
        number = seal ^ ticks ^ a ^ b ^ (kind << 48) ^ (cpu << 32)
        check(number == i + 1 and kind == expected and cpu == 0,
              f"bad seal, kind or CPU at record {i+1}")
        check(ticks >= previous, "clock went backwards")
        previous = ticks
        out.append(dict(number=number, ticks=ticks, a=a, b=b,
                        kind=NAMES[kind], cpu=cpu))
    high = s["pool_end"] // 4096
    bitmap_pages = (high + 32767) // 32768
    free = 1024 - 1 - bitmap_pages
    frame = s["pool"] + (1 + bitmap_pages) * 4096
    trial = "wait_here" if mode == "hang" else "trial_" + mode
    values = [(1, 0), (free, high), (frame, free - 1), (frame, free),
              (s["lab_brk"], 0x3c), (s[trial], 0)]
    check([(r["a"], r["b"]) for r in out[:6]] == values, "bad event payload")
    return out


def outstanding(events, s, mode):
    """Which addresses have no matching return? Check counts separately."""
    held = set()
    free = events[1]["a"]
    first = events[2]["a"]
    for row in events[6:-1]:
        p = row["a"]
        check(first <= p < s["pool_end"] and p % 4096 == 0, "bad frame")
        if row["kind"] == "take":
            check(p not in held, "duplicate take")
            held.add(p)
        else:
            check(p in held, "unmatched give")
            held.remove(p)
        check(row["b"] == free - len(held), "wrong free count")
    check(events[-1]["a"] == events[-1]["b"] == 0, "bad end event")
    expected = {events[6 + 41]["a"]} if mode == "leak" else set()
    check(held == expected, "wrong outstanding frames")
    return sorted(held)


class Monitor:
    """Private QMP pipe. Read one reply at a time with a bounded wait."""
    def __init__(self, proc, timeout):
        self.proc = proc
        self.timeout = timeout
        self.buffer = b""

    def receive(self):
        deadline = time.monotonic() + self.timeout
        while True:
            while b"\n" not in self.buffer:
                left = deadline - time.monotonic()
                fd = self.proc.stdout.fileno()
                if left <= 0 or not select.select([fd], [], [], left)[0]:
                    raise TimeoutError("QMP reply")
                chunk = os.read(fd, 16384)
                check(chunk, "QMP disconnected")
                self.buffer += chunk
                check(len(self.buffer) < 1024 * 1024, "oversized QMP reply")
            msg, self.buffer = self.buffer.split(b"\n", 1)
            packet = json.loads(msg)
            if "event" not in packet:
                return packet


def request(stream, op, **args):
    body = json.dumps({"execute": op, "arguments": args}) + "\r\n"
    stream.proc.stdin.write(body.encode())
    stream.proc.stdin.flush()
    reply = stream.receive()
    check("return" in reply, f"{op}: {reply}")
    return reply["return"]


def check_stopped(regs, symbols):
    # HMP is text, not a stable QMP schema. Fail visibly on format changes.
    pattern = r"\b(PC|PSTATE)\s*=\s*(?:0x)?([a-fA-F0-9]+)"
    fields = dict(re.findall(pattern, regs))
    check("PC" in fields and "PSTATE" in fields,
          "unrecognized QEMU register format")
    pc = hex(int(fields["PC"], 16))
    state = int(fields["PSTATE"], 16)
    check(pc in symbols["wait_sites"], f"stopped outside wait_here: {pc}")
    check(state & 0x3cf == 0x3c5,
          f"expected EL1h and DAIF masked, got {state:#x}")
    return f"PC={pc} wait_here at {symbols['wait_sites'][pc]} PSTATE={state:#x}"


def inspect(work, s, serial, timeout, proc, mode):
    # pmemsave resolves relative filenames in QEMU's private working directory.
    stream = Monitor(proc, timeout)
    check("QMP" in stream.receive(), "missing QMP greeting")
    request(stream, "qmp_capabilities")
    check(request(stream, "query-status")["running"], "not running")
    request(stream, "stop")
    state = request(stream, "query-status")
    check(not state["running"] and state["status"] == "paused",
          f"could not pause VM: {state}")
    print("QMP stopped guest; reading log and events by physical address")
    args = {"command-line": "info registers"}
    regs = request(stream, "human-monitor-command", **args)
    (work / "regs.txt").write_text(regs)
    print(check_stopped(regs, s))
    size = 8 + COUNT[mode] * EVENT.size
    for name, sym, size in [("events.bin", "the_events", size),
                            ("log.bin", "the_log", 8 + len(serial))]:
        request(stream, "pmemsave", val=s[sym], size=size, filename=name)
    log = (work / "log.bin").read_bytes()
    check(log == struct.pack("<Q", len(serial)) + serial,
          "guest memory log differs from UART")
    records = decode((work / "events.bin").read_bytes(), s, mode)
    (work / "events.json").write_text(json.dumps(records, indent=2) + "\n")
    if mode == "hang":
        for r in records:
            print("  {number} {kind:6s} cpu={cpu} "
                  "a={a:#x} b={b:#x}".format(**r))
    else:
        held = outstanding(records, s, mode)
        print("Outstanding frames:", ", ".join(map(hex, held)) or "none")
    # Destroy the disposable VM while stopped. No guest response needed.
    request(stream, "quit")
    print(f"PASS host recovered {len(records)} sealed events and matched log")


def trial(mode, accel, meta, timeout, dest):
    with tempfile.TemporaryDirectory(prefix="glim-") as tmp:
        work = Path(tmp)
        uart = work / "serial.log"
        err = work / "qemu.log"
        observe = mode != "normal"
        args = [QEMU, "-machine", "virt,gic-version=3", "-accel", accel,
                "-cpu", "host" if accel == "kvm" else "cortex-a72",
                "-m", "256M", "-smp", "1", "-display", "none", "-nodefaults",
                "-nic", "none", "-monitor", "none",
                "-serial", "file:serial.log",
                "-no-reboot", "-kernel", str(IMAGES / "Image"),
                "-append", "trial=" + mode]
        if observe:
            args += ["-qmp", "stdio"]
        print(f"\n[{mode}] QEMU virt / {accel} / 1 vCPU / 256 MiB", flush=True)
        until = time.monotonic() + timeout
        with err.open("wb") as fp:
            proc = sp.Popen(args, cwd=work, stdin=sp.PIPE,
                            stdout=sp.PIPE, stderr=fp)
        try:
            goal = {"hang": b"HANG sealed=6 DAIF=masked\n",
                    "normal": b"PASS sealed=6 PSCI=SYSTEM_OFF\n",
                    "leak": b"OBSERVE leak\n", "tidy": b"OBSERVE tidy\n"}[mode]
            while True:
                serial = uart.read_bytes() if uart.exists() else b""
                if goal in serial:
                    break
                if b"FAIL " in serial or proc.poll() is not None:
                    # The guest could exit between the last read and poll.
                    serial = uart.read_bytes() if uart.exists() else b""
                    check(goal in serial, "guest failed before expected marker")
                    break
                if time.monotonic() > until:
                    raise TimeoutError("waiting for guest marker")
                time.sleep(.02)
            print(serial.decode("ascii"), end="")
            want = [b"GLIMMUNG A0 EL1", b"double-give=rejected", b"ERET=ok"]
            check(all(p in serial for p in want) and b"FAIL" not in serial,
                  "bad boot transcript")
            if observe:
                time.sleep(.08)
                inspect(work, meta["symbols"], serial, timeout, proc, mode)
            check(proc.wait(timeout=timeout) == 0, "QEMU exited with error")
            if dest:
                target = dest / mode
                target.mkdir()
                for file in work.iterdir():
                    if file.is_file() and file.stat().st_size:
                        shutil.copyfile(file, target / file.name)
        except Exception:
            if uart.exists():
                print(uart.read_text(errors="replace")[-1500:], file=sys.stderr)
            print(err.read_text(errors="replace")[-1500:], file=sys.stderr)
            raise
        finally:
            if proc.poll() is None:
                proc.terminate()
                try:
                    proc.wait(timeout=2)
                except sp.TimeoutExpired:
                    proc.kill()
                    proc.wait()
            proc.stdin.close()
            proc.stdout.close()


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--accel", default="auto", choices=("auto", "tcg", "kvm"))
    arg.add_argument("--test", default="all",
                     choices=("all", "normal", "hang", "leak", "tidy"))
    arg.add_argument("--save", type=Path, help="new directory for evidence")
    arg.add_argument("--timeout", type=int, default=15, choices=range(1, 301),
                     metavar="SECONDS")
    opts = arg.parse_args()
    check(shutil.which(QEMU), "install qemu-system-arm first")
    meta = read_meta()
    arm = platform.machine().lower() in ("aarch64", "arm64")
    available = arm and os.access("/dev/kvm", os.R_OK | os.W_OK)
    accel = opts.accel
    if accel == "auto":
        accel = "kvm" if available else "tcg"
    if accel == "kvm":
        check(available, "need arm64 and access to /dev/kvm; try --accel tcg")
    version = sp.check_output([QEMU, "--version"], text=True).splitlines()[0]
    print(version)
    if opts.save:
        opts.save.mkdir(mode=0o700, parents=True, exist_ok=False)
        info = dict(qemu=version, accel=accel, host_arch=platform.machine(),
                    image=meta["Image"])
        (opts.save / "run.json").write_text(json.dumps(info, indent=2) + "\n")
        shutil.copyfile(IMAGES / "manifest.json", opts.save / "manifest.json")
    modes = ["normal", "hang", "leak", "tidy"]
    for mode in modes if opts.test == "all" else [opts.test]:
        trial(mode, accel, meta, opts.timeout, opts.save)
    print(f"\nCompleted {opts.test} on {accel}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, sp.SubprocessError) as exc:
        sys.exit(f"FAILED: {exc}")
