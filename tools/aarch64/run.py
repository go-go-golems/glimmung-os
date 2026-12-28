#!/usr/bin/env python3
"""Boot the Glimmung nucleus on QEMU virt and inspect a stalled guest."""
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

from frames import FRAME, FAULTS, check_fault, check_irq
from walk import PAGE, BLOCK, RAM, END, TOP, check_span, physical, translate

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
    check(off == 0x80000 and flags == 2 and s["__load"] == off + RAM
          and s["_start"] == 0xffffffff80000000
          and size == s["__image_size"] == s["__stack_bottom"]
          - s["_start"] + 16 * PAGE, "Image header does not match ELF")
    for name in ("kernel_main", "kernel_start", "frames_agree"):
        physical(s, name)
    return meta


COUNT = {"timer": 6, "hang": 3, "leak": 203, "tidy": 204,
         **{mode: 4 for mode in FAULTS}}
REFUSALS = {
    "missing": "live frame marked free", "badtable": "outside table storage",
    "badcycle": "table visited twice", "badblock": "wrong physical address",
    "badalias": "wrong permissions or attributes",
    "badguard": "unexpected mapping",
    "badhole": "incomplete map", "badtype": "invalid descriptor",
}
MODES = ["normal", "memory", "breakpoint", "double", *COUNT, *REFUSALS]
HIGH = END // PAGE
BITMAP = (HIGH + 32767) // 32768


def expected_free(s):
    return (END - RAM - BLOCK - s["__image_size"]) // PAGE - BITMAP


def verify_serial(text, mode, s):
    check("nucleus: build " in text and "nucleus: boot 1, start 1" in text,
          "missing shared startup")
    if mode in REFUSALS:
        reason = "nucleus: arm walk: " + REFUSALS[mode]
        check(reason in text and "I stop here." in text and
              "frames are free" not in text and "trial " not in text,
              "expected a specific refusal before the trial")
        if mode == "missing":
            last = s["__load"] + s["__image_size"] - PAGE
            check(f"at {last:#x}." in text, "wrong stack page")
        return
    free = expected_free(s)
    root = physical(s, "tables")
    pages = (END - RAM - BLOCK + s["__image_size"]) // PAGE + 4
    check(f"root={root:#x} pages={pages} TTBR0=off guard=absent" in text
          and f"{free} of {HIGH} frames are free" in text
          and "I stop here." not in text, "bad walker or allocator result")
    if mode in FAULTS:
        pc = s["fault_" + mode]
        check(f"fault: cpu=0 vector=4 pc={pc:#x}" in text
              and "fault: stopped" in text and "end of run" not in text,
              "unexpected fault report")
        return
    if mode == "timer":
        times = re.findall(r"IRQ (\d) deadline=(\d+) fired=(\d+) returned",
                           text)
        check("pending while masked, count=0" in text and len(times) == 2,
              "timer did not complete both IRQs")
        last = 0
        for i, row in enumerate(times, 1):
            n, deadline, fired = map(int, row)
            check(n == i and last < deadline <= fired, "timer out of order")
            last = fired
        return
    required = {
        "memory": (f"trial memory: {free} of {free} frames kept what was "
                   f"written, {free} are free again"),
        "breakpoint": f"pc={s['lab_brk']:#x} esr=0xf2000047 ERET=ok",
        "double": f"rejected a second return of {RAM + PAGE * BITMAP:#x}",
        "leak": f"trial leak: {free - 1} frames are free",
        "tidy": f"trial tidy: {free} frames are free",
        "hang": "trial hang: interrupts masked",
        "normal": "nucleus: end of run",
    }
    check(required[mode] in text, "missing trial result")


def decode(raw, s, mode="hang"):
    """Decode a fixed prefix captured while stopped, before any ring wrap."""
    count = COUNT[mode]
    check(len(raw) == 8 + count * EVENT.size and
          struct.unpack_from("<Q", raw)[0] == count, "bad length or count")
    kinds = [1, 2, 5]
    if mode in FAULTS:
        kinds.append(6)
    elif mode == "timer":
        kinds += [6, 6, 7]
    elif mode != "hang":
        kinds += [3] * 100 + [4] * (count - 104) + [7]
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
    values = [(1, 0), (expected_free(s), HIGH), (s["trial_" + mode], 0)]
    check([(r["a"], r["b"]) for r in out[:3]] == values, "bad event payload")
    if mode in FAULTS:
        check((out[3]["a"], out[3]["b"]) ==
              (s["fault_" + mode], FAULTS[mode]), "bad fault event")
    if mode == "timer":
        check(all(r["b"] == 0x10000 + 27 for r in out[3:5]), "bad timer ID")
    return out


def outstanding(events, s, mode):
    """Which addresses have no matching return? Check counts separately."""
    held = set()
    free = events[1]["a"]
    first = RAM + BITMAP * PAGE
    for row in events[3:-1]:
        p = row["a"]
        check(first <= p < s["__load"] and p % PAGE == 0, "bad frame")
        if row["kind"] == "take":
            check(p not in held, "duplicate take")
            held.add(p)
        else:
            check(p in held, "unmatched give")
            held.remove(p)
        check(row["b"] == free - len(held), "wrong free count")
    check(events[-1]["a"] == events[-1]["b"] == 0, "bad end event")
    expected = {events[3 + 41]["a"]} if mode == "leak" else set()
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
    root = physical(s, "tables")
    length = physical(s, "__stack_bottom") - root
    check(length == 11 * PAGE, "unexpected table pool")
    request(stream, "pmemsave", val=root, size=length, filename="tables.bin")
    pages = (work / "tables.bin").read_bytes()
    check(len(pages) == length, "short page table dump")
    check_span(pages, s, "kernel_main", 4)
    check(translate(pages, root, TOP - 17 * PAGE) is None, "mapped guard")
    size = 8 + COUNT[mode] * EVENT.size
    for name, sym, size in [("events.bin", "the_events", size),
                            ("log.bin", "the_log", 8 + len(serial))]:
        pa = check_span(pages, s, sym, size)
        request(stream, "pmemsave", val=pa, size=size, filename=name)
    log = (work / "log.bin").read_bytes()
    check(log == struct.pack("<Q", len(serial)) + serial,
          "guest memory log differs from UART")
    records = decode((work / "events.bin").read_bytes(), s, mode)
    (work / "events.json").write_text(json.dumps(records, indent=2) + "\n")
    if mode in FAULTS or mode == "timer":
        pa = check_span(pages, s, "last_trap", FRAME.size)
        request(stream, "pmemsave", val=pa, size=FRAME.size,
                filename="trap.bin")
        blob = (work / "trap.bin").read_bytes()
        if mode == "timer":
            snap = check_irq(blob, 0, records[4], s)
            fired = re.findall(rb"fired=(\d+)", serial)
            check(all(int(t) <= row["ticks"] for t, row in
                      zip(fired, records[3:5])), "early IRQ event")
        else:
            snap = check_fault(blob, mode, s)
        (work / "trap.json").write_text(json.dumps(snap, indent=2) + "\n")
        print(f"Interrupted PC={snap['pc']:#x} SP={snap['sp']:#x}")
    elif mode == "hang":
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
        observe = mode in COUNT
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
            goal = (b"trial hang: interrupts masked\n" if mode == "hang"
                    else b"nucleus: end of run\n")
            if mode in FAULTS:
                goal = b"fault: stopped\n"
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
            verify_serial(serial.decode("ascii"), mode, meta["symbols"])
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
                     choices=("all", *MODES))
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
    for mode in MODES if opts.test == "all" else [opts.test]:
        trial(mode, accel, meta, opts.timeout, opts.save)
    print(f"\nCompleted {opts.test} on {accel}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, sp.SubprocessError) as exc:
        sys.exit(f"FAILED: {exc}")
