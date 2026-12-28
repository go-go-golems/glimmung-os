#!/usr/bin/env python3
"""Build the Glimmung AArch64 lab alongside the default F12 build."""
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import tempfile

ROOT = Path(__file__).resolve().parents[2]


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def build_monitor(tmp, cc, ld, flags, prefix, nucleus, shared):
    """Resolve the observed image at build time, keeping two separate ELFs."""
    names = ("tables", "__stack_bottom", "terminal", "the_events",
             "the_log", "last_trap", "build_id_note")
    with (tmp / "symbols.h").open("w") as f:
        for key in names:
            name = key.lstrip("_")
            print(f"#define N_{name} {nucleus[key]:#x}ull", file=f)
        off = nucleus["build_id_note"] - nucleus["_start"] + 16
        identity = (tmp / "Image").read_bytes()[off:off + 20]
        if len(identity) != 20:
            raise ValueError("missing nucleus build identity")
        print("#define N_ID {" + ",".join(map(str, identity)) + "}", file=f)
    objects = []
    for name in ("entry.S", "map.c", "look.c", "main.c"):
        src = Path("monitor/aarch64") / name
        obj = tmp / ("monitor-" + name + ".o")
        sp.run([cc, *flags, "-I", tmp, "-c", src, "-o", obj], check=True)
        objects.append(obj)
    elf = tmp / "monitor.elf"
    sp.run([ld, "-static", "--build-id=sha1", "--gc-sections",
            "--defsym=peer=1", "-T", "arch/aarch64/link.ld", *objects,
            *shared, "-o", elf], check=True)
    sp.run([prefix + "objcopy", "-O", "binary", elf, tmp / "Monitor"],
           check=True)
    output = sp.check_output([prefix + "nm", "-n", elf], text=True)
    symbols = {x[2]: int(x[0], 16) for line in output.splitlines()
               if len(x := line.split()) == 3}
    names = ("_start", "__load", "__image_size", "__ro", "__rw",
             "__stack_bottom", "tables", "the_log", "saved", "question",
             "vectors", "emergency", "monitor_main", "expected",
             "build_id_note")
    result = {name: symbols[name] for name in names}
    sized = sp.check_output([prefix + "nm", "-S", elf], text=True)
    result["question_size"] = next(
        int(x[1], 16) for line in sized.splitlines()
        if len(x := line.split()) == 4 and x[3] == "question")
    return result


def main():
    os.chdir(ROOT)
    prefix = os.environ.get("CROSS_COMPILE", "aarch64-linux-gnu-")
    cc = os.environ.get("CC", "clang")
    ld = os.environ.get("LD", "ld.lld")
    tools = ["nm", "objcopy", "addr2line"]
    for tool in [cc, ld] + [prefix + name for name in tools]:
        if not shutil.which(tool):
            raise SystemExit(f"Missing {tool}. See handbook/aarch64.")
    arm = Path("arch/aarch64")
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        flags = ["--target=aarch64-none-elf", "-O2", "-ffreestanding",
                 "-fno-pic", "-mcmodel=small", "-fno-builtin",
                 "-fno-stack-protector", "-mgeneral-regs-only",
                 "-mno-outline-atomics", "-mstrict-align",
                 "-ffunction-sections", "-fdata-sections",
                 "-fno-unwind-tables", "-Wall", "-Wextra", "-Werror",
                 "-gdwarf-4", "-gline-tables-only", "-fdebug-compilation-dir=.",
                 "-I."]
        units = [arm / u for u in ("entry.S", "main.c", "virt.c",
                                    "map.c", "walk.c", "irq.c", "traps.c",
                                    "traps.S", "smp.c", "partition.c")]
        units += [Path(u) for u in (
            "lib/base/base.c", "lib/kernel/events.c", "lib/kernel/log.c",
            "lib/kernel/start.c", "lib/kernel/build_id.c", "nucleus/main.c",
            "nucleus/trials.c", "nucleus/memory/frames.c",
            "nucleus/memory/balance.c")]
        objects, shared = [], []
        for unit in units:
            obj = t / (str(unit).replace("/", "-") + ".o")
            extra = ["-g"] if unit.name == "traps.S" else []
            sp.run([cc, *flags, *extra, "-c", unit, "-o", obj], check=True)
            objects.append(obj)
            if (unit.name == "traps.S" or
                    unit.parts[0] == "lib" and unit.name != "events.c"):
                shared.append(obj)
        elf = t / "lab.elf"
        sp.run([ld, "-static", "--build-id=sha1", "--gc-sections", "-T",
                arm / "link.ld", *objects, "-o", elf], check=True)
        nm = sp.check_output([prefix + "nm", "-n", elf], text=True)
        syms = {x[2]: int(x[0], 16) for l in nm.splitlines()
                if len(x := l.split()) == 3}
        keep = ["_start", "__load", "__image_size", "kernel_main",
                "kernel_start", "frames_agree", "tables", "__stack_bottom",
                "__ro", "__rw", "the_events", "lab_brk", "the_log",
                "wait_here", "trial_hang", "trial_leak", "trial_tidy"]
        keep += ["last_trap", "trial_timer", "readonly", "vectors",
                 "exception_stacks", "__stack1_top", "secondary_entry",
                 "secondary_main", "trial_smp", "trial_masked"]
        keep += ["terminal", "handoff", "trial_memory", "build_id_note"]
        for name in ("neighbour", "null", "constant", "stack", "undefined",
                     "data", "otherbrk"):
            keep += ["fault_" + name, "trial_" + name]
        sp.run([prefix + "objcopy", "-O", "binary", elf, t / "Image"],
               check=True)
        out = ROOT / "out/arm64"
        out.mkdir(exist_ok=True, parents=True)
        meta = {"symbols": {s: syms[s] for s in keep}}
        sized = sp.check_output([prefix + "nm", "-S", elf], text=True)
        span = next(int(row[1], 16) for line in sized.splitlines()
                    if len(row := line.split()) == 4 and row[-1] == "wait_here")
        locations = {}
        for off in range(0, span, 4):
            pc = hex(syms["wait_here"] + off)
            source = sp.check_output([prefix + "addr2line", "-e", elf, pc],
                                     text=True).strip()
            if "main.c:" not in source:
                raise SystemExit("missing source line for " + pc)
            locations[pc] = str(arm / source.split("/")[-1])
        meta["symbols"]["wait_sites"] = locations
        meta["monitor"] = build_monitor(t, cc, ld, flags, prefix,
                                        syms, shared)
        for name in ["Image", "lab.elf", "Monitor", "monitor.elf"]:
            meta[name] = digest(t / name)
            shutil.copyfile(t / name, out / name)
        (out / "manifest.json").write_text(json.dumps(meta, indent=2) + "\n")
        print("Built", out / "Image", meta["Image"])


if __name__ == "__main__":
    main()
