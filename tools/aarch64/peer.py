"""Ask the second kernel for evidence and check it from outside the VM."""
import re
import secrets
import struct
import time
import zlib

from frames import FRAME, PAGE_FAULT, check_fault
from walk import (ADDRESS, BLOCK, DIRECT, END, PAGE, RAM, check_span, physical,
                  translate)

PAIRED = {"neighbour": "neighbour", "watch-stack": "stack",
          "watch-memory": "memory", "watch-hang": "hang"}
PRIVATE = END - BLOCK
TOP = 0xffffffffb0000000
MARK = 0x474c494d4d554e47
EVENT = struct.Struct("<QQQQHHI")


def require(ok, reason):
    if not ok:
        raise ValueError(reason)


def check_meta(meta):
    s = meta["monitor"]
    require(s["__load"] == PRIVATE + PAGE and
            s["_start"] == 0xffffffffa0000000 and
            s["__image_size"] == s["__stack_bottom"] - s["_start"]
            + 16 * PAGE < BLOCK - 2 * PAGE, "wrong monitor layout")
    for table in (s, meta["symbols"]):
        size = physical(table, "__stack_bottom") - physical(table, "tables")
        require(size == 11 * PAGE, "wrong table pool size")


def check_build(meta, nucleus, monitor):
    s, m = meta["symbols"], meta["monitor"]
    off = s["build_id_note"] - s["_start"] + 16
    pos = m["expected"] - m["_start"]
    require(off >= 0 and pos >= 0 and off + 20 <= len(nucleus) and
            nucleus[off:off + 20] == monitor[pos:pos + 20],
            "monitor built for a different nucleus")


def exchange(port, folder, until, mode):
    """Two separate questions. Each waits for the previous answer."""
    uart = folder / "serial.log"
    data = bytearray()

    def receive(marker, offset=0):
        # both kernels write, so something can already follow the marker
        while marker not in data[offset:]:
            left = until - time.monotonic()
            if left <= 0:
                raise TimeoutError("no serial answer from the monitor")
            port.settimeout(left)
            chunk = port.recv(4096)
            require(chunk and len(data) < 16384, "broken serial connection")
            data.extend(chunk)
            uart.write_bytes(data)
            require(b"I stop here." not in data, "guest refused boot")
    if mode == "watch-hang":
        receive(b"trial hang: interrupts masked\n")
        port.sendall(b"?")
    receive(b"monitor: ready\n")
    time.sleep(.05)
    tokens = bytes(secrets.SystemRandom().sample(range(65, 91), 2))
    (folder / "questions.bin").write_bytes(tokens)
    for number, token in enumerate(tokens, 1):
        start = len(data)
        port.sendall(bytes([token]))
        receive(f"mark={MARK:#x}\n".encode(), start)
        prefix = f"monitor: reply {number} {chr(token)} ".encode()
        require(data[start:].startswith(prefix), "stale serial reply")
    return bytes(data)


def capture(ask, folder, meta, mode, length):
    """QEMU is paused. All reads use physical addresses in this VM."""
    def dump(name, pa, size):
        ask("pmemsave", val=pa, size=size, filename=name)

    for cpu, key in enumerate(("symbols", "monitor")):
        regs = ask("human-monitor-command",
                   **{"command-line": "info registers", "cpu-index": cpu})
        (folder / ("regs-1.txt" if cpu else "regs.txt")).write_text(regs)
        s = meta[key]
        prefix = "monitor-" if cpu else ""
        blob = prefix + "tables.bin"
        dump(blob, physical(s, "tables"), 11 * PAGE)
        pages = (folder / blob).read_bytes()
        size = 8 + length
        dump(prefix + "log.bin", check_span(pages, s, "the_log", size), size)
        symbol = "saved" if cpu else "last_trap"
        dump(prefix + "trap.bin", check_span(pages, s, symbol, FRAME.size),
             FRAME.size)
        if not cpu:
            count = {"watch-hang": 3, "watch-memory": 4096}.get(mode, 4)
            size = 8 + count * EVENT.size
            dump("events.bin", check_span(pages, s, "the_events", size), size)
            if mode in ("watch-stack", "neighbour"):
                site = "fault_" + PAIRED[mode]
                dump("instruction.bin", check_span(pages, s, site, 4), 4)
    dump("terminal.bin", physical(meta["symbols"], "terminal"), 8)
    dump("probe.bin", PRIVATE, 24)
    dump("reserved.bin", RAM + PRIVATE // PAGE // 8, BLOCK // PAGE // 8)


def leaves(data, root):
    """Visit every leaf, including aliases outside the normal direct map."""
    seen = set()

    def visit(pa, shift, prefix):
        offset = pa - root
        require(pa not in seen and offset % PAGE == 0 and
                0 <= offset <= len(data) - PAGE, "unsafe table pointer")
        seen.add(pa)
        for i, e in enumerate(struct.unpack_from("<512Q", data, offset)):
            if not e:
                continue
            va = prefix | i << shift
            if shift > 12 and e & 3 == 3:
                yield from visit(e & ~3, shift - 9, va)
            else:
                size = 1 << shift
                require((shift, e & 3) in ((21, 1), (12, 3))
                        and (e & ADDRESS) % size == 0, "bad leaf")
                yield va, e & ADDRESS, size, e
    yield from visit(root, 39, 0xffff000000000000)


def check_views(npages, mpages, s, m):
    nr, mr = physical(s, "tables"), physical(m, "tables")
    require(nr != mr and len(npages) == len(mpages) == 11 * PAGE,
            "wrong table captures")
    for va, pa, size, e in leaves(npages, nr):
        require(pa + size <= PRIVATE or pa >= END, "private memory alias")
    require(translate(npages, nr, DIRECT + PRIVATE) is None,
            "unexpected neighbour translation")
    external = []
    for va, pa, size, e in leaves(mpages, mr):
        xn, ro = bool(e & (1 << 53)), bool(e & 128)
        require(xn or ro, "writable executable monitor page")
        if RAM <= pa < PRIVATE:
            require(ro and xn, "observer may write or execute nucleus memory")
            external.append((va, pa, size))
        elif not PRIVATE <= pa < END:
            require(pa == 0x09000000 and size == PAGE and xn,
                    "unexpected monitor device")
    require(external == [(DIRECT + RAM, RAM, BLOCK)], "wrong observer window")
    require(translate(mpages, mr, TOP - 17 * PAGE) is None,
            "monitor guard mapped")
    for name in ("monitor_main", "vectors", "tables", "exception_stacks"):
        check_span(mpages, m, name, 4)
    probe = translate(mpages, mr, DIRECT + PRIVATE)
    require(probe and probe[0] == PRIVATE and not probe[1] & 128,
            "private probe missing or read-only")
    stack = translate(mpages, mr, TOP - 16 * PAGE)
    require(stack and stack[0] == physical(m, "__stack_bottom")
            and not stack[1] & 128, "bad monitor stack")
    for name in ("tables", "terminal", "the_events", "the_log", "last_trap"):
        check_span(npages, s, name, 8)


def check_registers(text, m):
    fields = dict(re.findall(r"\b(PC|SP|PSTATE)\s*=\s*(?:0x)?([\da-fA-F]+)",
                             text))
    require("CPU#1" in text and len(fields) == 3, "missing monitor registers")
    pc, sp, state = (int(fields[k], 16) for k in ("PC", "SP", "PSTATE"))
    require(m["question"] <= pc < m["question"] + m["question_size"]
            and TOP - 16 * PAGE <= sp <= TOP and not sp % 16
            and state & 0x2cf == 0x2c5, "CPU 1 outside private receive loop")
    return pc


def check_ring(data, mode, s, free):
    """The all-frame trial wraps. Check the surviving suffix in time order."""
    trial = PAIRED[mode]
    count = {"memory": 2 * free + 4, "hang": 3}.get(trial, 4)
    size = min(4096, count)
    require(len(data) == 8 + size * EVENT.size and
            struct.unpack_from("<Q", data)[0] == count, "wrong ring length")
    prev, given = 0, set()
    first_free = RAM + (END // PAGE + 32767) // 32768 * PAGE
    image = range(s["__load"], s["__load"] + s["__image_size"])
    for n in range(count - size + 1, count + 1):
        off = 8 + ((n - 1) % 4096) * EVENT.size
        seal, tick, a, b, kind, cpu, _ = EVENT.unpack_from(data, off)
        require(cpu == 0 and seal ^ tick ^ a ^ b ^ (kind << 48) == n
                and tick >= prev, "wrong nucleus event")
        prev = tick
        if n == 1:
            ok = (kind, a, b) == (1, 1, 0)
        elif n == 2:
            ok = (kind, a, b) == (2, free, END // PAGE)
        elif n == 3:
            ok = (kind, a, b) == (5, s["trial_" + trial], 0)
        elif trial == "memory":
            ok = ((kind, a, b) == (7, 0, 0) if n == count else
                  kind == 4 and RAM <= a < PRIVATE and not a % PAGE
                  and b == free + 1 - (count - n))
        else:
            ok = (kind, a, b) == (6, s["fault_" + trial], PAGE_FAULT)
        if ok and trial == "memory" and kind == 4:
            ok = a >= first_free and a not in image and a not in given
            given.add(a)
        require(ok, "unexpected nucleus event payload")
    return count, kind


def verify(folder, meta, mode, free):
    def read(name):
        return (folder / name).read_bytes()

    s, m = meta["symbols"], meta["monitor"]
    check_views(read("tables.bin"), read("monitor-tables.bin"), s, m)
    pc = check_registers((folder / "regs-1.txt").read_text(), m)
    mark, ready, replies = struct.unpack("<3Q", read("probe.bin"))
    require(mark == MARK and ready and replies == 2, "probe damaged")
    require(read("reserved.bin") == b"\xff" * 64, "private frame free")
    committed, = struct.unpack("<Q", read("terminal.bin"))
    require(committed == int(mode != "watch-hang"), "wrong terminal flag")
    count, kind = check_ring(read("events.bin"), mode, s, free)
    first = max(count - 4096, 0) % 4096
    stamp, = struct.unpack_from("<Q", read("events.bin"), 16 + first * 40)
    require(ready <= stamp, "monitor started after recorded activity")
    serial = read("serial.log")
    output, sep, tail = serial.partition(b"monitor: build ")
    require(sep, "monitor never printed")
    for label, text in (("", output), ("monitor-", sep + tail)):
        raw = read(label + "log.bin")
        require(raw == struct.pack("<Q", len(text)) + text +
                bytes(len(serial) - len(text)), label + "log mismatch")

    nr, mr = physical(s, "tables"), physical(m, "tables")
    lines = [f"monitor: affinity=0x1 root={mr:#x} observing={nr:#x}"]
    if committed:
        lines.append(f"monitor: events={count} last={kind} log={len(output)} "
                     f"crc={zlib.crc32(output):08x}")
    saved = read("monitor-trap.bin")
    require(saved == read("trap.bin"), "observer saved different registers")
    fault_pc = 0
    if kind == 6:
        f = check_fault(saved, PAIRED[mode], s)
        fault_pc = f["pc"]
        word, = struct.unpack("<I", read("instruction.bin"))
        expected = 0xf900001f if mode == "neighbour" else 0xf90003ff
        require(word == expected, "wrong store instruction")
        lines += ["monitor: fault pc={pc:#x} sp={sp:#x} esr={esr:#x} "
                  "far={far:#x}".format(**f),
                  f"monitor: instruction=0x{word:08x}"]
    else:
        require(saved == bytes(FRAME.size), "unexpected fault")
        lines.append("monitor: observed end of run" if committed else
                     "monitor: no terminal record, snapshot unavailable")
    lines.append("monitor: ready")
    tokens = read("questions.bin")
    require(len(tokens) == len(set(tokens)) == 2 and tokens.isalpha()
            and tokens.isupper(), "bad questions")
    for n, token in enumerate(tokens, 1):
        lines.append(f"monitor: reply {n} {chr(token)} pc={fault_pc:#x} "
                     f"mark={mark:#x}")
    require(tail.decode("ascii").splitlines()[1:] == lines,
            "monitor report disagrees with memory")
    return dict(nucleus_root=nr, monitor_root=mr, monitor_pc=pc,
                fault_pc=fault_pc, events=count, replies=replies,
                probe=mark, ready=ready, committed=committed)
