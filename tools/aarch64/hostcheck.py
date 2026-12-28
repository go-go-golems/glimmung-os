#!/usr/bin/env python3
"""Read selected Linux data. No AML execution or hardware writes."""
import argparse
import fcntl
import json
import os
from pathlib import Path
import platform
import shutil
import sys

TABLES = ("FACP", "APIC", "GTDT", "SPCR", "DBG2", "IORT", "PPTT", "MCFG")
LIMIT = 2 * 1024 * 1024


def value(data, off, n=4):
    if off + n > len(data):
        raise ValueError("short field")
    return int.from_bytes(data[off:off + n], "little")


def madt(data):
    if len(data) < 44:
        raise ValueError("short MADT")
    result = dict(gicc=[], gicd=[], gicr=[], its_count=0)
    at = 44
    while at < len(data):
        if at + 2 > len(data):
            raise ValueError("short MADT record")
        tag, n = data[at:at + 2]
        if n < 2 or at + n > len(data):
            raise ValueError("bad MADT record length")
        rec = data[at:at + n]
        if tag == 11:
            result["gicc"].append(dict(uid=value(rec, 8),
                flags=hex(value(rec, 12)), enabled=bool(value(rec, 12) & 1),
                mpidr=hex(value(rec, 68, 8)), gicr_base=hex(value(rec, 60, 8))))
        elif tag == 12:
            result["gicd"].append(dict(base=hex(value(rec, 8, 8)),
                                       version=value(rec, 20, 1)))
        elif tag == 14:
            result["gicr"].append(dict(base=hex(value(rec, 4, 8)),
                                       length=value(rec, 12)))
        elif tag == 15:
            if n < 20:
                raise ValueError("short GIC ITS record")
            result["its_count"] += 1
        at += n
    if result["gicr"]:
        # ACPI 6.6, 5.2.12. GICR range records override per-CPU bases.
        for cpu in result["gicc"]:
            del cpu["gicr_base"]
    return result


def parse(name, data):
    if (len(data) < 36 or len(data) > LIMIT or data[:4] != name.encode()
            or len(data) != value(data, 4) or sum(data) % 256):
        raise ValueError("bad table signature, size, or checksum")
    obj = {"length": len(data), "revision": data[8], "checksum": "ok"}
    if name == "APIC":
        obj.update(madt(data))
    elif name == "FACP" and data[8] >= 5 and len(data) >= 131:
        flags = value(data, 129, 2)
        obj["arm_boot_arch"] = hex(flags)
        obj["psci"] = ("hvc" if flags & 2 else "smc") if flags & 1 else None
    elif name == "GTDT":
        for key, off in [("physical_ns_el1", 56), ("virtual_el1", 64)]:
            obj[key] = dict(gsi=value(data, off),
                            flags=hex(value(data, off + 4)))
    elif name == "SPCR":
        obj.update(interface=data[36] if len(data) > 36 else None,
                   address_space=value(data, 40, 1), width=value(data, 41, 1),
                   access_size=value(data, 43, 1), base=hex(value(data, 44, 8)))
    elif name == "MCFG":
        if len(data) < 44 or (len(data) - 44) % 16:
            raise ValueError("invalid MCFG allocation list")
        obj["segments"] = [dict(base=hex(value(data, i, 8)),
                                segment=value(data, i+8, 2),
                                first_bus=data[i+10], last_bus=data[i+11])
                           for i in range(44, len(data), 16)]
    return obj


def read_tables(folder):
    out = {}
    for name in TABLES:
        try:
            with (folder / name).open("rb") as f:
                out[name] = parse(name, f.read(LIMIT + 1))
        except OSError as exc:
            out[name] = {"unavailable": type(exc).__name__}
        except ValueError as exc:
            out[name] = {"invalid": str(exc)}
    return out


def kvm_query():
    # KVM_GET_API_VERSION, the Linux _IO(0xAE,0) system ioctl. No VM created.
    try:
        with open("/dev/kvm", "rb", buffering=0) as f:
            return {"api": fcntl.ioctl(f, 0xae00, 0)}
    except OSError as exc:
        return {"unavailable": type(exc).__name__, "errno": exc.errno}


def read_info(name):
    try:
        return Path("/sys", name).read_text()[:96].strip()
    except OSError:
        return None


def live():
    return dict(host_arch=platform.machine(), kernel=platform.release(),
                page_size=os.sysconf("SC_PAGE_SIZE"),
                cpu_online=read_info("devices/system/cpu/online"),
                model=read_info("class/dmi/id/product_name"),
                bios=read_info("class/dmi/id/bios_version"),
                uefi=Path("/sys/firmware/efi").is_dir(),
                qemu_aarch64=bool(shutil.which("qemu-system-aarch64")),
                kvm=kvm_query())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--tables", type=Path,
                        help="read an offline folder of ACPI tables")
    args = parser.parse_args()
    if args.tables:
        info = {"source": "offline"}
    else:
        info = {"source": "linux", **live()}
    info["acpi"] = read_tables(args.tables or Path("/sys/firmware/acpi/tables"))
    json.dump(info, sys.stdout, indent=2, sort_keys=True)
    print()


if __name__ == "__main__":
    main()
