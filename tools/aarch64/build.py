#!/usr/bin/env python3
"""Build the Glimmung AArch64 lab alongside the default F12 build."""
import functools
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess as sp
import tempfile
from concurrent.futures import ThreadPoolExecutor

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
        src = Path("monitor/observer") / name
        obj = tmp / ("monitor-" + name + ".o")
        sp.run([cc, *flags, "-I", tmp, "-c", src, "-o", obj], check=True)
        objects.append(obj)
        if name == "map.c":
            check_early([(src, obj)], prefix)
    elf = tmp / "monitor.elf"
    sp.run([ld, "-static", "--build-id=sha1", "--gc-sections",
            "--defsym=is_monitor=1", "-T", "arch/aarch64/kernel.ld", *objects,
            *shared, "-o", elf], check=True)
    sp.run([prefix + "objcopy", "-O", "binary", elf, tmp / "Monitor"],
           check=True)
    output = sp.check_output([prefix + "nm", "-n", elf], text=True)
    symbols = {x[2]: int(x[0], 16) for line in output.splitlines()
               if len(x := line.split()) == 3}
    names = ("_start", "__load", "__image_size", "__ro", "__rw",
             "__stack_bottom", "tables", "the_log", "saved", "question",
             "vectors", "exception_stacks", "monitor_main", "expected",
             "build_id_note")
    result = {name: symbols[name] for name in names}
    sized = sp.check_output([prefix + "nm", "-S", elf], text=True)
    result["question_size"] = next(
        int(x[1], 16) for line in sized.splitlines()
        if len(x := line.split()) == 4 and x[3] == "question")
    return result


@functools.cache
def layout():
    """The structures that the monitor reads in the nucleus's memory, as one number,
    as in tools/build.sh."""
    text = sp.check_output([os.environ.get("CC", "clang"),
                            "--target=aarch64-none-elf", "-I.", "-DLAYOUT=0", "-E",
                            "-P", "lib/kernel/layout.c"])
    return f"-DLAYOUT=0x{hashlib.sha1(text).hexdigest()[:16]}ull"


def flags_for(what):
    """The same for everything, and what a kernel or a program needs."""
    common = ["--target=aarch64-none-elf", "-std=gnu11", "-O2", "-g",
              "-ffreestanding", "-fno-pic", "-mcmodel=small", "-fno-builtin",
              "-fno-stack-protector", "-mno-outline-atomics", "-fshort-wchar",
              "-ffunction-sections", "-fdata-sections",
              "-fno-omit-frame-pointer", "-fno-optimize-sibling-calls",
              "-fno-asynchronous-unwind-tables",
              "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter",
              "-fdebug-compilation-dir=.", f"-ffile-prefix-map={ROOT}=.",
              "-I."]
    # Kernels leave the registers for fractions alone, and run without page tables
    # at first. Then every address has to be a multiple of the size.
    return common + (["-mgeneral-regs-only", "-mstrict-align", layout()]
                     if what == "kernel" else [])


def compile_all(units, what, tmp, cc, kind=None):
    """{source: object}, some at once. A kernel and a program get different objects
    of the same source."""
    flags = flags_for(what) if isinstance(what, str) else what
    kind = kind or (what if isinstance(what, str) else "runtime")

    def one(unit):
        obj = tmp / (kind + "-" + str(unit).replace("/", "-") + ".o")
        sp.run([cc, *flags, "-c", unit, "-o", obj], check=True)
        return unit, obj
    with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as pool:
        return dict(pool.map(one, units))


def find(*patterns):
    return [str(p) for pattern in patterns for p in sorted(Path().glob(pattern))]


def build_for_uefi(tmp, cc, ld, prefix, made):
    """The nucleus as a file that a loader starts, and that loader. All objects are
    those of the Image, except the first instructions and the check of the tables."""
    apart = compile_all(["boot/uefi/aarch64/start.S", "boot/uefi/aarch64/launch.c",
                         "nucleus/memory/agree.c", "nucleus/aarch64/smmu.c",
                         "nucleus/aarch64/its.c"], "kernel", tmp, cc)
    objects = [o for u, o in made.items() if not u.startswith("boot/virt/")
               and u != "nucleus/aarch64/walk.c"]
    link = [ld, "-static", "--build-id=sha1", "-T", "arch/kernel.ld", "-z",
            "max-page-size=4096", "-o"]
    elf = tmp / "nucleus.elf"
    sp.run([*link, elf, *apart.values(), *objects], check=True)
    # the full monitor. It has the same start and the same parts for the processor
    own = compile_all(find("monitor/*.c", "monitor/history/*.c",
                           "monitor/aarch64/*.[cS]", "monitor/page/*.S",
                           "lib/net/*.c", "lib/usb/*.c", "lib/store/*.c",
                           "boot/image.c", "boot/symbols.c"),
                      "kernel", tmp, cc, "full")
    full = tmp / "full-monitor.elf"
    sp.run([*link, full, *(o for u, o in apart.items() if u.startswith("boot/")),
            *(o for u, o in made.items()
              if u.startswith(("arch/", "lib/kernel/", "lib/base/"))
              or u == "boot/crash.c"),
            *own.values(), sqlite(cc)], check=True)
    # the loader is a Windows program, as the firmware wants it
    flags = ["--target=aarch64-pc-windows-msvc", "-std=c11", "-O2", "-g",
             "-ffreestanding", "-fno-stack-protector", "-mno-stack-arg-probe",
             "-mgeneral-regs-only", "-fshort-wchar", "-Wall", "-Wextra",
             "-Werror", "-Wno-unused-parameter", f"-ffile-prefix-map={ROOT}=.",
             "-gno-record-command-line"]
    units = compile_all(["boot/uefi/main.c", "boot/uefi/aarch64.c",
                         "boot/uefi/aarch64/enter.S", "boot/acpi.c",
                         "boot/image.c", "boot/crash.c", "lib/base/base.c",
                         "arch/aarch64/traps_text.c"], flags, tmp, cc, "loader")
    card = Path("out/arm64/card")
    (card / "EFI/BOOT").mkdir(parents=True, exist_ok=True)
    sp.run(["lld-link", "/nologo", "/subsystem:efi_application",
            "/entry:efi_main", "/nodefaultlib", "/machine:arm64", "/Brepro",
            f"/out:{card}/EFI/BOOT/BOOTAA64.EFI", *units.values()], check=True)
    # without the numbers of source lines, which stay in out/symbols
    Path("out/symbols").mkdir(exist_ok=True)
    for kernel, name in ((elf, "nucleus.elf"), (full, "monitor.elf")):
        sp.run([prefix + "objcopy", "--strip-debug", kernel, card / name],
               check=True)
        note = sp.check_output([prefix + "readelf", "-n", kernel], text=True)
        identity = note.split("Build ID: ")[1][:16]
        shutil.copyfile(kernel, f"out/symbols/{identity}.elf")
    shutil.copyfile(tmp / "all.bin", card / "programs.bin")


def check_early(objects, prefix):
    """These run at physical addresses, before the page tables. An address that the
    linker writes into the file is one of the high view, and would be wrong."""
    for unit, obj in objects:
        section = ""
        for line in sp.check_output([prefix + "readelf", "-r", obj],
                                    text=True).splitlines():
            if line.startswith("Relocation section"):
                section = line.split("'")[1]
            elif ("_GOT_" in line or "_ABS64" in line and
                  ".debug" not in section and ".eh_frame" not in section):
                raise SystemExit(f"{unit} uses an absolute address too early: "
                                 f"{section} {line}")


def engine(cc):
    """QuickJS and its mathematics, as in tools/build.sh. It takes half a minute,
    so it is only compiled when a file or an option has changed."""
    flags = [f for f in flags_for("program") if not f.startswith(("-W", "-g"))]
    flags += ["-nostdlibinc", "-isystem", "runtimes/quickjs/include"]
    version = Path("vendor/quickjs/VERSION").read_text().strip()
    own = flags + ["-fno-math-errno", "-g1", "-w",
                   f'-DCONFIG_VERSION="{version}"']
    sources = find("vendor/quickjs/*.c", "vendor/musl/*.c")
    made_from = hashlib.sha256(" ".join(own).replace(str(ROOT), "").encode())
    made_from.update(sp.check_output([cc, "--version"]))
    for path in sources + find("vendor/quickjs/*.h", "vendor/musl/*.h",
                               "runtimes/quickjs/include/**/*.h"):
        made_from.update(Path(path).read_bytes())
    out, mark = Path("out/arm-quickjs"), Path("out/arm-quickjs/made-from")
    if not mark.is_file() or mark.read_text() != made_from.hexdigest():
        print("Compiling QuickJS", flush=True)
        for folder in ("vendor/quickjs", "vendor/musl"):
            sp.run(["sha256sum", "--quiet", "-c", "SHA256SUMS"], cwd=folder,
                   check=True)
        shutil.rmtree(out, ignore_errors=True)
        out.mkdir(parents=True)
        compile_all(sources, own, out, cc)
        mark.write_text(made_from.hexdigest())
    return flags, sorted(out.glob("*.o"))


def sqlite(cc):
    """SQLite for the store, as in tools/build.sh, compiled only if it changed."""
    out = Path("out/arm-sqlite")
    folder = Path("vendor/sqlite")
    made_from = hashlib.sha256(sp.check_output([cc, "--version"]))
    for path in find("vendor/sqlite/*.txt", "vendor/sqlite/include/**/*",
                     "vendor/sqlite/SHA256SUMS"):
        if Path(path).is_file():
            made_from.update(Path(path).read_bytes())
    mark = out / "made-from"
    if not mark.is_file() or mark.read_text() != made_from.hexdigest():
        print("Compiling SQLite", flush=True)
        out.mkdir(parents=True, exist_ok=True)
        sp.run(["sha256sum", "--quiet", "-c", "SHA256SUMS"], cwd=folder,
               check=True)
        archive = find("vendor/sqlite/sqlite-amalgamation-*.zip")[0]
        sp.run(["unzip", "-q", "-j", "-o", archive, "*/sqlite3.[ch]", "-d", out],
               check=True)
        sp.run([cc, "--target=aarch64-none-elf", "-fno-pic",
                "-fno-omit-frame-pointer", "-fno-stack-protector",
                "-mno-outline-atomics", "-std=c11", "-Os", "-g1", "-w",
                "-nostdlibinc", "-isystem", folder / "include",
                f"@{folder}/options.txt", "-c", out / "sqlite3.c", "-o",
                out / "sqlite3.o"], check=True)
        mark.write_text(made_from.hexdigest())
    return out / "sqlite3.o"


def build_programs(tmp, cc, ld, prefix):
    """The programs in two files, init first. programs.bin has those that need no
    device, for a start without firmware. all.bin has HTTP, the USB driver and the
    store as well."""
    lib = find("programs/lib/*.c", "lib/program/*.c", "lib/base/base.c")
    names = ["init", "client", "counter", "trouble"]
    own = {n: [f"programs/{n}.c", *find(f"programs/{n}/*.c")] for n in names}
    made = compile_all(lib + sum(own.values(), []), "program", tmp, cc)
    files = []
    for name in names:
        elf = tmp / f"{name}.elf"
        sp.run([ld, "-static", "--gc-sections", "-T", "programs/program.ld",
                "-z", "max-page-size=4096", "-o", elf,
                *(made[u] for u in own[name] + lib)], check=True)
        sp.run([prefix + "objcopy", "--strip-all", elf], check=True)
        files.append(elf)
    flags, objects = engine(cc)
    runtime = compile_all(find("runtimes/quickjs/*.c"), flags, tmp, cc)
    elf = tmp / "js.elf"
    sp.run([ld, "-static", "--gc-sections", "-T", "programs/program.ld",
            "-z", "max-page-size=4096", "-o", elf, *runtime.values(),
            *objects, *(made[u] for u in lib)], check=True)
    sp.run([prefix + "objcopy", "--strip-all", elf], check=True)
    files.append(elf)
    texts = find("js/*.js", "services/*/service.js")
    sp.run(["python3", "tools/bundle.py", tmp / "programs.bin", *files, *texts],
           check=True)
    own = {"http": find("services/http/*.c", "lib/net/*.c"),
           "usb": find("services/usb/*.c", "lib/usb/*.c", "boot/image.c"),
           "store": find("services/store/*.c", "lib/store/*.c")}
    more = compile_all(sum(own.values(), []), "program", tmp, cc)
    for name, units in own.items():
        elf = tmp / f"{name}.elf"
        sp.run([ld, "-static", "--gc-sections", "-T", "programs/program.ld",
                "-z", "max-page-size=4096", "-o", elf,
                *(more[u] for u in units), *(made[u] for u in lib),
                *([sqlite(cc)] if name == "store" else [])], check=True)
        sp.run([prefix + "objcopy", "--strip-all", elf], check=True)
        files.append(elf)
    sp.run(["python3", "tools/bundle.py", tmp / "all.bin", *files, *texts],
           check=True)


def main():
    os.chdir(ROOT)
    # Ubuntu names a server here, and addr2line would ask it about our kernels, for
    # seconds at every call (as in tools/where).
    os.environ.pop("DEBUGINFOD_URLS", None)
    # as in tools/build.sh: who may ask the services everything
    for name in ("key", "web-key"):
        path = ROOT / "out" / name
        if not path.is_file() or not path.stat().st_size:
            path.parent.mkdir(exist_ok=True)
            with open(os.open(path, os.O_WRONLY | os.O_CREAT, 0o600), "w") as f:
                f.write(os.urandom(16).hex())
    prefix = os.environ.get("CROSS_COMPILE", "llvm-")
    cc = os.environ.get("CC", "clang")
    ld = os.environ.get("LD", "ld.lld")
    tools = ["nm", "objcopy", "addr2line", "readelf"]
    for tool in [cc, ld] + [prefix + name for name in tools]:
        if not shutil.which(tool):
            raise SystemExit(f"Missing {tool}. See handbook/aarch64.")
    arm = Path("arch/aarch64")
    with tempfile.TemporaryDirectory() as tmp:
        t = Path(tmp)
        flags = flags_for("kernel")
        # both kernels: the processor and what each kernel does first
        both = [u for u in find("arch/aarch64/*.[cS]", "lib/kernel/*.c",
                                "lib/base/base.c", "boot/crash.c",
                                "boot/virt/tables.S")]
        # the nucleus: everything but what is only for the other processor
        units = both + [u for u in find(
            "nucleus/*.c", "nucleus/*/*.[cS]", "lib/program/*.c",
            "boot/virt/*.[cS]")
            if not u.startswith("nucleus/x86_64/") and u not in both
            and u not in ("nucleus/memory/agree.c", "nucleus/aarch64/smmu.c",
                          "nucleus/aarch64/its.c")]
        made = compile_all(units, "kernel", t, cc)
        objects = list(made.values())
        shared = [made[u] for u in both]
        check_early([(u, o) for u, o in made.items()
                     if u.startswith("boot/virt/") and u.endswith(".c")
                     and u not in ("boot/virt/launch.c",
                                   "boot/virt/no_iommu.c")], prefix)
        build_programs(t, cc, ld, prefix)
        elf = t / "lab.elf"
        sp.run([ld, "-static", "--build-id=sha1", "--gc-sections", "-T",
                arm / "kernel.ld", *objects, "-o", elf], check=True)
        nm = sp.check_output([prefix + "nm", "-n", elf], text=True)
        syms = {x[2]: int(x[0], 16) for l in nm.splitlines()
                if len(x := l.split()) == 3}
        keep = ["_start", "__load", "__image_size", "kernel_main",
                "kernel_start", "frames_agree", "tables", "__stack_bottom",
                "__ro", "__rw", "the_events", "lab_brk", "the_log",
                "wait_here", "trial_hang", "trial_leak", "trial_tidy"]
        keep += ["last_trap", "readonly", "vectors",
                 "exception_stacks", "__stack1_top", "secondary_entry",
                 "trial_smp", "trial_masked"]
        keep += ["terminal", "handoff", "trial_memory", "build_id_note"]
        for name in ("neighbour", "null", "constant", "stack", "undefined",
                     "data", "otherbrk"):
            keep += ["fault_" + name, "trial_" + name]
        keep += ["trial_timer"]
        sp.run([prefix + "objcopy", "-O", "binary", elf, t / "Image"],
               check=True)
        out = ROOT / "out/arm64"
        out.mkdir(exist_ok=True, parents=True)
        meta = {"symbols": {s: syms[s] for s in keep}}
        sized = sp.check_output([prefix + "nm", "-S", elf], text=True)
        # where a processor stands that waits for ever, or has nothing to do
        locations = {}
        for name in ("wait_here", "sleep_until_interrupt"):
            span = next(int(row[1], 16) for line in sized.splitlines()
                        if len(row := line.split()) == 4 and row[-1] == name)
            pcs = [hex(syms[name] + off) for off in range(0, span, 4)]
            lines = sp.check_output([prefix + "addr2line", "-e", elf, *pcs],
                                    text=True).splitlines()
            for pc, line in zip(pcs, lines):
                locations[pc] = f"{name} at {line.split()[0].removeprefix('./')}"
        meta["symbols"]["wait_sites"] = locations
        meta["monitor"] = build_monitor(t, cc, ld, flags, prefix,
                                        syms, shared)
        build_for_uefi(t, cc, ld, prefix, made)
        for name in ["Image", "lab.elf", "Monitor", "monitor.elf",
                     "programs.bin"]:
            meta[name] = digest(t / name)
            shutil.copyfile(t / name, out / name)
        # tools/where finds the names for a log by the number of its build
        off = syms["build_id_note"] - syms["_start"] + 16
        identity = (t / "Image").read_bytes()[off:off + 8].hex()
        (ROOT / "out/symbols").mkdir(exist_ok=True)
        shutil.copyfile(elf, ROOT / f"out/symbols/{identity}.elf")
        (out / "manifest.json").write_text(json.dumps(meta, indent=2) + "\n")
        print("Built", out / "Image", meta["Image"])


if __name__ == "__main__":
    main()
