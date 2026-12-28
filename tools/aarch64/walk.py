#!/usr/bin/env python3
"""Translate an upper-half address using only a stopped guest's table dump."""
import argparse
import json
from pathlib import Path
import struct

PAGE = 4096
BLOCK = 1 << 21
DIRECT = 0xffff800000000000
TOP = 0xffffffffc0000000
RAM = 0x40000000
END = 0x50000000
ADDRESS = 0x0000fffffffff000


def physical(s, symbol):
    """The linear ELF load offset is the observer's independent reference."""
    offset = s[symbol] - s["_start"]
    if not 0 <= offset < s["__image_size"]:
        raise ValueError(f"{symbol} outside Image")
    return s["__load"] + offset


def translate(data, root, va, trace=None):
    """Return (physical address, descriptor) or None for an unmapped VA."""
    if va >> 48 != 0xffff:
        raise ValueError("not a TTBR1 address")
    seen = set()
    table = root
    for shift in (39, 30, 21, 12):
        offset = table - root
        if offset % PAGE or not 0 <= offset <= len(data) - PAGE:
            raise ValueError("outside captured tables")
        if table in seen:
            raise ValueError("cyclic table")
        seen.add(table)
        slot = (va >> shift) & 511
        e, = struct.unpack_from("<Q", data, offset + 8 * slot)
        if trace is not None:
            trace.append(f"table {table:#x} slot {slot:3d}  {e:#018x}")
        if not e:
            return None
        if shift > 12 and e & 3 == 3:
            table = e & ~3
            continue
        if (shift, e & 3) not in ((21, 1), (12, 3)):
            raise ValueError("invalid descriptor")
        mask = (1 << shift) - 1
        base = e & ADDRESS
        if base > 0xffffffff or base & mask:
            raise ValueError("invalid output address")
        return base | (va & mask), e
    raise ValueError("missing leaf")


def check_span(data, s, name, size):
    """Only coalesce reads if every intervening page agrees with the ELF."""
    root = physical(s, "tables")
    start = physical(s, name)
    if size < 1 or start + size > physical(s, "__stack_bottom"):
        raise ValueError("outside the linked kernel")
    off = 0
    while off < size:
        found = translate(data, root, s[name] + off)
        if not found or found[0] != start + off:
            raise ValueError(f"{name} mapping differs from ELF")
        off += PAGE - ((start + off) % PAGE)
    return start


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("capture", type=Path, help="e.g. out/session/hang")
    parser.add_argument("address", help="symbol or upper address in hex")
    parser.add_argument("--monitor", action="store_true",
                        help="use the separate monitor ELF and TTBR1")
    args = parser.parse_args()
    meta = json.loads((args.capture.parent / "manifest.json").read_text())
    s = meta["monitor" if args.monitor else "symbols"]
    name = "monitor-tables.bin" if args.monitor else "tables.bin"
    if not (args.capture / name).is_file():
        parser.error(f"capture needs {name}")
    data = (args.capture / name).read_bytes()
    va = s.get(args.address)
    if va is None:
        va = int(args.address, 0)
    trail = []
    result = translate(data, physical(s, "tables"), va, trail)
    print(*trail, sep="\n")
    print(f"{va:#x} ->", hex(result[0]) if result else "unmapped")


if __name__ == "__main__":
    main()
