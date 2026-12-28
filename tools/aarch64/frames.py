"""Read the interrupted context. The current PC can be in wait_here."""
import struct

from walk import TOP, PAGE, DIRECT, END, BLOCK

FRAME = struct.Struct("<38Q")
FAULTS = {"null": 0x25, "stack": 0x25, "constant": 0x25,
          "data": 0x21, "undefined": 0, "otherbrk": 0x3c}


def unpack_frame(blob, cpu):
    if len(blob) < (cpu + 1) * FRAME.size:
        raise ValueError("short exception frame")
    words = FRAME.unpack_from(blob, cpu * FRAME.size)
    sp, pc, pstate, esr, far, vector, slot = words[31:]
    if slot != cpu or pstate & 0xf != 5:
        raise ValueError("unexpected CPU or exception level")
    return dict(x=words[:31], sp=sp, pc=pc, pstate=pstate, esr=esr,
                far=far, vector=vector, cpu=slot)


def check_fault(blob, mode, symbols):
    f = unpack_frame(blob, 0)
    pc = symbols["fault_" + mode]
    ec = 0x25 if mode == "neighbour" else FAULTS[mode]
    if (f["vector"] != 4 or f["pc"] != pc or
            (f["esr"] >> 26) & 63 != ec):
        raise ValueError("wrong fault site, vector or class")
    if mode == "stack":
        if f["sp"] != TOP - 16 * PAGE - 16:
            raise ValueError("missing interrupted stack pointer")
    elif not TOP - 16 * PAGE <= f["sp"] < TOP:
        raise ValueError("outside interrupted stack")
    targets = {"constant": symbols["readonly"], "stack": f["sp"],
               "null": 0x10, "data": pc, "neighbour": DIRECT + END - BLOCK}
    if mode in targets:
        if (f["far"] != targets[mode] or f["x"][0] != targets[mode] or
                f["esr"] & (1 << 10)):
            raise ValueError("wrong fault address or x0")
        if ec == 0x25 and not f["esr"] & (1 << 6):
            raise ValueError("expected a write")
        if mode == "neighbour" and f["esr"] & 63 != 6:
            raise ValueError("expected an L2 translation fault")
        code = 12 if mode in ("constant", "data") else 4
        if f["esr"] & 60 != code:
            raise ValueError("wrong fault status")
    if mode == "otherbrk" and f["esr"] & 65535 != 0x47:
        raise ValueError("wrong breakpoint")
    return f


def check_irq(blob, cpu, event, s):
    f = unpack_frame(blob, cpu)
    if (f["vector"] != 5 or f["pstate"] & 128 or
            f["pc"] != event["a"] or event["cpu"] != cpu or
            not s["_start"] <= f["pc"] < s["__ro"]):
        raise ValueError("inconsistent interrupted PC, mask or CPU")
    top = TOP - cpu * 17 * PAGE
    if not top - 16 * PAGE <= f["sp"] < top or f["sp"] % 16:
        raise ValueError("IRQ on wrong stack")
    return f
