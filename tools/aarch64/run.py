#!/usr/bin/env python3
"""Boot the Glimmung nucleus on QEMU virt and inspect a stalled guest."""
import argparse
import contextlib
import hashlib
import io
import json
import os
from pathlib import Path
import platform
import re
import shutil
import select
import socket
import struct
import subprocess as sp
import sys
import tempfile
import time
from concurrent.futures import ProcessPoolExecutor

import peer
from frames import (ALARM, FRAME, FAULTS, LOOK, check_fault, check_irq,
                    trap_number)
from walk import PAGE, BLOCK, RAM, END, TOP, check_span, physical, translate

ROOT = Path(__file__).resolve().parents[2]
IMAGES = ROOT / "out/arm64"
os.environ["PATH"] += f":{ROOT}/out/arm-sim/usr/bin"  # get-qemu.sh
QEMU = "qemu-system-aarch64"
EVENT = struct.Struct("<QQQQHHI")
NAMES = ["unknown", "start", "frames", "take", "give", "trial", "trap", "end"]


def check(condition, why):
    if not condition:
        raise ValueError(why)


def read_meta(paired=True):
    check((IMAGES / "manifest.json").is_file(),
          "build first with python3 tools/aarch64/build.py")
    meta = json.loads((IMAGES / "manifest.json").read_text())
    extra = ["monitor.elf", "Monitor"] if paired else []
    for name in extra + ["lab.elf", "Image"]:
        data = (IMAGES / name).read_bytes()
        check(hashlib.sha256(data).hexdigest() == meta[name],
              f"{name} does not match manifest.json. Rebuild the kit.")
    check(data[56:60] == b"ARM\x64", "bad Image header")
    off, size, flags = struct.unpack_from("<QQQ", data, 8)
    s = meta["symbols"]
    check(off == 0x80000 and flags == 2 and s["__load"] == off + RAM
          and s["_start"] == 0xffffffff80000000
          and size == s["__image_size"] == s["__stack_bottom"]
          - s["_start"] + 32 * PAGE, "Image header does not match ELF")
    for name in ("kernel_main", "kernel_start", "frames_agree"):
        physical(s, name)
    if paired:
        peer.check_meta(meta)
        peer.check_build(meta, data, (IMAGES / "Monitor").read_bytes())
    return meta


TWO_CPUS = ("smp", "masked")
CRASHED = "nucleus: the record stays in memory, and I stop\n"
COUNT = {"timer": 6, "smp": 6, "masked": 4,
         "hang": 3, "leak": 203, "tidy": 204,
         **{mode: 4 for mode in FAULTS}}
REFUSALS = {
    "missing": "live frame marked free", "badtable": "outside table storage",
    "badcycle": "table visited twice", "badblock": "wrong physical address",
    "badalias": "wrong permissions or attributes",
    "badguard": "unexpected mapping",
    "badhole": "incomplete map", "badtype": "invalid descriptor",
}
MODES = ["normal", "memory", "breakpoint", "double", *COUNT, *REFUSALS,
         *peer.PAIRED]
HIGH = END // PAGE
BITMAP = (HIGH + 32767) // 32768


def expected_free(s):
    return (END - RAM - BLOCK - s["__image_size"]) // PAGE - BITMAP


def verify_serial(text, mode, s):
    cpus = 2 if mode in TWO_CPUS else 1
    check("nucleus: build " in text and
          f"nucleus: boot 1, start 1, {cpus} processor" in text,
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
    if mode in peer.PAIRED:
        free -= BLOCK // PAGE
        pages -= BLOCK // PAGE
        mode = peer.PAIRED[mode]
    if mode in TWO_CPUS:
        check("nucleus: end of run, " in text, "incomplete trial")
        pages += 2  # the second RD and SGI frames
        check("processor 1 at 0x1 has begun" in text, "CPU_ON failed")
    if mode == "smp":
        check("SGI 1 pending while masked on CPU 1" in text and
              "CPU 0 -> 1 -> 0, both handlers returned" in text,
              "incomplete interprocessor exchange")
    check(f"root={root:#x} pages={pages} TTBR0=off guard=absent" in text
          and f"{free} of {HIGH} frames are free" in text
          and "I stop here." not in text, "bad walker or allocator result")
    if mode in FAULTS or mode == "neighbour":
        pc = s["fault_" + mode]
        kind = ("invalid instruction" if trap_number(mode) != 14 else "page fault")
        check(f"nucleus: {kind} at {pc:x}" in text and CRASHED in text
              and "end of run" not in text, "unexpected fault report")
        check(("the stack is full" in text) == (mode == "stack"),
              "wrong word about the stack")
        return
    if mode == "timer":
        times = re.findall(r"IRQ (\d) deadline=(\d+) fired=(\d+) returned",
                           text)
        check("PPI=27 Hz=" in text and "pending while masked, count=0" in text
              and len(times) == 2 and "nucleus: end of run, " in text,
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
        "breakpoint": f"breakpoint before {s['lab_brk'] + 4:x}",
        "double": f"rejected a second return of {RAM + PAGE * BITMAP:#x}",
        "leak": f"trial leak: {free - 1} frames are free",
        "tidy": f"trial tidy: {free} frames are free",
        "hang": "trial hang: interrupts masked",
        "masked": "masked: SGI 1 pending on CPU 1, no reply in 10 ms",
        "smp": "nucleus: end of run",
        # no file with programs is given to these machines
        "normal": "the first program does not run: the bundle",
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
    elif mode in ("timer", "smp"):
        kinds += [6, 6, 7]
    elif mode == "masked":
        kinds.append(7)
    elif mode != "hang":
        kinds += [3] * 100 + [4] * (count - 104) + [7]
    out = []
    previous = 0
    for i, expected in enumerate(kinds):
        offset = 8 + i * EVENT.size
        seal, ticks, a, b, kind, cpu, _ = EVENT.unpack_from(raw, offset)
        number = seal ^ ticks ^ a ^ b ^ (kind << 48) ^ (cpu << 32)
        target = 1 if mode == "smp" and i == 3 else 0
        check(number == i + 1 and kind == expected and cpu == target,
              f"bad seal, kind or CPU at record {i+1}")
        check(ticks >= previous, "clock went backwards")
        previous = ticks
        out.append(dict(number=number, ticks=ticks, a=a, b=b,
                        kind=NAMES[kind], cpu=cpu))
    cpus = 2 if mode in TWO_CPUS else 1
    values = [(cpus, 0), (expected_free(s), HIGH), (s["trial_" + mode], 0)]
    check([(r["a"], r["b"]) for r in out[:3]] == values, "bad event payload")
    if mode in FAULTS:
        check((out[3]["a"], out[3]["b"]) ==
              (s["fault_" + mode], trap_number(mode)), "bad fault event")
    if mode in ("timer", "smp"):
        irq = LOOK if mode == "smp" else ALARM
        for r in out[3:5]:
            check(r["b"] == irq, "bad interrupt ID")
            check(s["_start"] <= r["a"] < s["__ro"] and r["a"] % 4 == 0,
                  "bad interrupted PC")
    if mode in TWO_CPUS or mode == "timer":
        check(out[-1]["a"] == out[-1]["b"] == 0, "bad end event")
    return out


def read_traps(blob, records, mode, s, serial):
    """Return saved contexts in interrupt order, one per active slot."""
    if mode == "masked":
        check(blob == bytes(2 * FRAME.size), "trap while masked")
        return []
    if mode == "smp":
        return [check_irq(blob, i, records[4 - i], s) for i in (1, 0)]
    if mode == "timer":
        fired = re.findall(rb"fired=(\d+)", serial)
        check(len(fired) == 2 and all(int(t) <= row["ticks"] for t, row in
                                     zip(fired, records[3:5])),
              "early IRQ event")
        return [check_irq(blob, 0, records[4], s)]
    return [check_fault(blob, mode, s)]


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


def check_stopped(regs, symbols, cpu=0, fault=False):
    # HMP is text, not a stable QMP schema. Fail visibly on format changes.
    pattern = r"\b(PC|PSTATE)\s*=\s*(?:0x)?([a-fA-F0-9]+)"
    fields = dict(re.findall(pattern, regs))
    check("PC" in fields and "PSTATE" in fields,
          "unrecognized QEMU register format")
    pc = hex(int(fields["PC"], 16))
    state = int(fields["PSTATE"], 16)
    check(pc in symbols["wait_sites"], f"stopped where nobody waits: {pc}")
    # SError (0x100) may be on. A sleeping processor has only IRQs off.
    check(state & 0x2cf == 0x2c5,
          f"expected EL1h and D, I and F masked, got {state:#x}")
    reg = re.search(r"\bSP\s*=\s*(?:0x)?([a-fA-F0-9]+)", regs)
    check(reg and re.search(rf"\bCPU#{cpu}\b", regs),
          "missing SP or wrong CPU in QEMU register dump")
    sp_now = int(reg[1], 16)
    lo = symbols["exception_stacks"] + cpu * 16384
    hi = TOP - cpu * 17 * PAGE
    begin, end = (lo, lo + 16384) if fault else (hi - 16 * PAGE, hi)
    check(begin <= sp_now <= end and sp_now % 16 == 0,
          "stopped on the wrong stack")
    return f"PC={pc} {symbols['wait_sites'][pc]} PSTATE={state:#x}"


def verify_pair(work, meta, mode):
    s = meta["symbols"]
    verify_serial((work / "serial.log").read_text(), mode, s)
    peer.check_meta(meta)
    fault = peer.PAIRED[mode] in ("stack", "neighbour")
    stopped = check_stopped((work / "regs.txt").read_text(), s, 0, fault)
    report = peer.verify(work, meta, mode, expected_free(s) - BLOCK // PAGE)
    return dict(report, stopped=stopped)


def inspect(work, meta, serial, timeout, proc, mode):
    s = meta["symbols"]
    # pmemsave resolves relative filenames in QEMU's private working directory.
    stream = Monitor(proc, timeout)
    check("QMP" in stream.receive(), "missing QMP greeting")
    request(stream, "qmp_capabilities")
    check(request(stream, "query-status")["running"], "not running")
    # The last line is written shortly before the processors come to rest.
    s_now = time.monotonic()
    cpus = 2 if mode in peer.PAIRED or mode in TWO_CPUS else 1
    while True:
        request(stream, "stop")
        places = []
        for cpu in range(cpus):
            args = {"command-line": "info registers", "cpu-index": cpu}
            regs = request(stream, "human-monitor-command", **args)
            found = re.search(r"\bPC\s*=\s*(?:0x)?([a-fA-F0-9]+)", regs)
            places.append(found and hex(int(found[1], 16)))
        # The second kernel rests where it listens for the next question.
        m = meta.get("monitor")
        rests = [p in s["wait_sites"] or p is not None and
                 cpu and mode in peer.PAIRED and
                 m["question"] <= int(p, 16) <
                 m["question"] + m["question_size"]
                 for cpu, p in enumerate(places)]
        if (all(rests) or
                time.monotonic() > s_now + 2):
            break  # the checks below say what is wrong
        request(stream, "cont")
        time.sleep(.02)
    state = request(stream, "query-status")
    check(not state["running"] and state["status"] == "paused",
          f"could not pause VM: {state}")
    print("QMP stopped guest; reading log and events by physical address")
    if mode in peer.PAIRED:
        def ask(op, **args):
            return request(stream, op, **args)

        peer.capture(ask, work, meta, mode, len(serial))
        result = verify_pair(work, meta, mode)
        print("CPU 0", result["stopped"])
        print(f"CPU 1 PC={result['monitor_pc']:#x} monitor receive loop")
        (work / "report.json").write_text(json.dumps(result, indent=2) + "\n")
        request(stream, "quit")
        print("PASS private monitor answered twice, both maps and logs agree")
        return
    cpus = 2 if mode in TWO_CPUS else 1
    for cpu in range(cpus):
        args = {"command-line": "info registers", "cpu-index": cpu}
        regs = request(stream, "human-monitor-command", **args)
        (work / ("regs-1.txt" if cpu else "regs.txt")).write_text(regs)
        print(f"CPU {cpu}", check_stopped(regs, s, cpu, mode in FAULTS))
    root = physical(s, "tables")
    length = physical(s, "__stack_bottom") - root
    check(length == 11 * PAGE, "unexpected table pool")
    request(stream, "pmemsave", val=root, size=length, filename="tables.bin")
    pages = (work / "tables.bin").read_bytes()
    check(len(pages) == length, "short page table dump")
    check_span(pages, s, "kernel_main", 4)
    for offset in (17, 34):
        check(translate(pages, root, TOP - offset * PAGE) is None,
              "mapped guard")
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
    if mode in FAULTS or mode in TWO_CPUS or mode == "timer":
        length = cpus * FRAME.size
        pa = check_span(pages, s, "last_trap", length)
        request(stream, "pmemsave", val=pa, size=length,
                filename="trap.bin")
        frames = read_traps((work / "trap.bin").read_bytes(), records, mode,
                            s, serial)
        (work / "trap.json").write_text(json.dumps(frames, indent=2) + "\n")
        for f in frames:
            print("Interrupted CPU {cpu} PC={pc:#x} SP={sp:#x}".format(**f))
        if mode == "masked":
            print("Both exception slots untouched")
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


def wait_serial(mode, proc, uart, until):
    goal = (b"trial hang: interrupts masked\n" if mode == "hang"
            else b"nucleus: end of run, ")
    if mode in FAULTS:
        goal = CRASHED.encode()
    if mode in REFUSALS:
        goal = b"I stop here.\n"
    while True:
        serial = uart.read_bytes() if uart.exists() else b""
        if goal in serial and serial.endswith(b"\n"):
            return serial
        if b"FAIL " in serial or proc.poll() is not None:
            # The guest could exit between the last read and poll.
            serial = uart.read_bytes() if uart.exists() else b""
            check(goal in serial, "guest failed before expected marker")
            return serial
        if time.monotonic() > until:
            raise TimeoutError("waiting for guest marker")
        time.sleep(.02)


def trial(mode, accel, meta, timeout, dest):
    with contextlib.ExitStack() as stack:
        tmp = stack.enter_context(tempfile.TemporaryDirectory(prefix="glim-"))
        work = Path(tmp)
        uart = work / "serial.log"
        err = work / "qemu.log"
        paired = mode in peer.PAIRED
        observe = mode in COUNT or paired
        cpus = 2 if paired or mode in TWO_CPUS else 1
        args = [QEMU, "-machine", "virt,gic-version=3", "-accel", accel,
                "-cpu", "host" if accel == "kvm" else "cortex-a72",
                "-m", "256M", "-smp", str(cpus), "-display", "none",
                "-nodefaults",
                "-nic", "none", "-monitor", "none",
                "-no-reboot", "-kernel", str(IMAGES / "Image"),
                "-append", "" if mode == "normal" else "trial=" + mode]
        fds = ()
        if paired:
            host, guest = socket.socketpair()
            stack.enter_context(host)
            stack.enter_context(guest)
            fds = (guest.fileno(),)
            load = meta["monitor"]["__load"]
            # Use a local file name. Commas in host paths delimit options.
            shutil.copyfile(IMAGES / "Monitor", work / "Monitor")
            args += ["-chardev", f"socket,id=port,fd={fds[0]}",
                     "-serial", "chardev:port", "-device",
                     f"loader,file=Monitor,addr={load:#x},force-raw=on"]
        else:
            args += ["-serial", "file:serial.log"]
        if observe:
            args += ["-qmp", "stdio"]
        print(f"\n[{mode}] QEMU virt / {accel} / {cpus} vCPU / 256 MiB",
              flush=True)
        until = time.monotonic() + timeout
        with err.open("wb") as fp:
            proc = sp.Popen(args, cwd=work, stdin=sp.PIPE, pass_fds=fds,
                            stdout=sp.PIPE, stderr=fp)
        try:
            if paired:
                guest.close()
                serial = peer.exchange(host, work, until, mode)
                (work / "Monitor").unlink()
            else:
                serial = wait_serial(mode, proc, uart, until)
            print(serial.decode("ascii"), end="")
            if not paired:
                verify_serial(serial.decode("ascii"), mode, meta["symbols"])
            if observe:
                inspect(work, meta, serial, timeout, proc, mode)
            if observe:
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
                proc.kill()  # the machine does not switch itself off
                proc.wait()
            proc.stdin.close()
            proc.stdout.close()


def quietly(mode, *args):
    """What the trial prints, and why it has failed or None."""
    out = io.StringIO()
    with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
        try:
            trial(mode, *args)
        except (ValueError, OSError, sp.SubprocessError) as exc:
            return out.getvalue(), str(exc) or type(exc).__name__
    return out.getvalue(), None


def main():
    arg = argparse.ArgumentParser(description=__doc__)
    arg.add_argument("--accel", default="auto", choices=("auto", "tcg", "kvm"))
    arg.add_argument("--test", default="all",
                     choices=("all", *MODES))
    arg.add_argument("--save", type=Path, help="new directory for evidence")
    arg.add_argument("--timeout", type=int, default=15, choices=range(1, 301),
                     metavar="SECONDS")
    arg.add_argument("--jobs", type=int, default=2, choices=range(1, 33),
                     metavar="N", help="so many machines at the same time")
    opts = arg.parse_args()
    check(shutil.which(QEMU), "install qemu-system-arm first")
    meta = read_meta(opts.test == "all" or opts.test in peer.PAIRED)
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
                    image=meta["Image"], monitor=meta["Monitor"])
        (opts.save / "run.json").write_text(json.dumps(info, indent=2) + "\n")
        shutil.copyfile(IMAGES / "manifest.json", opts.save / "manifest.json")
    modes = MODES if opts.test == "all" else [opts.test]
    failed = []
    with ProcessPoolExecutor(opts.jobs) as pool:
        work = {mode: pool.submit(quietly, mode, accel, meta, opts.timeout,
                                  opts.save) for mode in modes}
        for mode, result in work.items():
            text, why = result.result()
            print(text, end="")
            if why:
                print(f"FAILED {mode}: {why}")
                failed.append(mode)
    check(not failed, "of the trials: " + ", ".join(failed))
    print(f"\nCompleted {opts.test} on {accel}")


if __name__ == "__main__":
    try:
        main()
    except (ValueError, OSError, sp.SubprocessError) as exc:
        sys.exit(f"FAILED: {exc}")
