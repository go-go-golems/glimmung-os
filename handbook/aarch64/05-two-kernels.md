# Lab 5 · Two kernels in one machine

[Arm handbook](README.md) · [Main lab 5](../05-two-kernels.md) · [Previous](04-a-record-that-survives.md) · [Next](06-when-a-kernel-hangs.md)

A CPU tells us that `kernel_main` is at `0xffffffff80004780`. Asking QEMU
for that physical address would read past all the RAM in the machine.
How can an observer check what lies there without running guest code?

## What you will see

```text
table 0x400ce000 slot 511  0x00000000400d5003
table 0x400d5000 slot 510  0x00000000400d6003
table 0x400d6000 slot   0  0x00000000400d7003
table 0x400d7000 slot   4  0x0040000040084787
0xffffffff80004780 -> 0x40084780
```

The second part of the experiment starts CPU 1. Here is what Linux
recovered from that boot.

```text
smp: PSCI CPU_ON target=0x1 status=0
smp: SGI 1 pending while masked on CPU 1
smp: CPU 0 -> 1 -> 0, both handlers returned
```

## What you need to know

In [main lab 5](../05-two-kernels.md) the monitor reads the nucleus.
Here Linux is the independent observer. The two guest CPUs share one
nucleus, its data and one set of upper page tables. A physical address
inside this VM describes guest RAM. Ask QEMU to read it.

The image's load address and linked address give one way to predict
where its symbols should land. Use that relationship to locate the
contiguous table pool. Once QEMU has stopped the machine, read the
pool into `tables.bin`. The host can now compare the prediction with
the mappings that actually exist.

## Building it

Open [walk.py](../../tools/aarch64/walk.py). In the example, bits
47 through 39 select index 511. Read eight little-endian bytes at
`0x400ce000 + 511 × 8`. The low two bits are both set. At this level
that means descend to `0x400d5000`. The next two indices are 510 and 0.

At the final level, index 4 names a 4 KiB page. Keep the address bits,
drop the attributes and add the original offset `0x780`. The result is
`0x40084780`. A level 2 block would finish one step earlier, keeping
21 offset bits. The log and event array can span several pages, so
`check_span` checks the translation of each one before coalescing a read.

### How to start CPU 1

1. The device tree names CPUs with a hardware identity called an
   affinity. We keep the 64-bit identities in `board.mpidr`. The event
   format uses small slot numbers. The two happen to agree in this VM.
2. [smp.c](../../arch/aarch64/smp.c) calls the Power State Coordination
   Interface (PSCI) via `hvc #0`. In this run x0 holds `0xc4000003`
   for CPU_ON, x1 the target affinity 1 and x2 the **physical** entry
   `0x4008009c`. CPU 1 receives the context in x3 as its own x0, here
   slot 1. Success means the request was accepted. Wait for CPU 1 to
   publish readiness before sending anything.
3. [secondary_entry](../../arch/aarch64/entry.S) selects a new stack,
   loads the existing tables, branches high and disables the low view.
   Its high stack ends at `0xffffffffbffef000`, just below CPU 0's guard.
   Its exception stack is also private. It enters `secondary_main`
   without clearing BSS or restarting the allocator.
4. Each CPU initializes its part of the interrupt controller. CPU 0
   sends software-generated interrupt (SGI) 1. CPU 1 checks for the
   pending bit while delivery is masked, unmasks, takes the IRQ, returns
   and sends the same ID back. It publishes completion with release
   ordering. CPU 0 uses an acquire load and also requires its own IRQ.

## Try it

```sh
python3 tools/aarch64/walk.py out/session/hang kernel_main
python3 tools/aarch64/walk.py out/session/hang the_events
python3 tools/aarch64/walk.py out/session/hang 0xffff800040200123
python3 tools/aarch64/walk.py out/session/hang 0xffffffffbffef000
python3 tools/aarch64/run.py --accel tcg --test smp
python3 tools/aarch64/walk.py out/session/smp secondary_entry
python3 - <<'PY'
import json
for r in json.load(open("out/session/smp/events.json")):
    if r["kind"] == "trap":
        print(r["number"], r["cpu"], hex(r["a"]), hex(r["b"]))
PY
```

The third query ends at a block and returns `0x40200123`. The fourth
asks for CPU 0's guard page. Expect `unmapped`. In this run the
last command printed

```text
4 1 0xffffffff80003964 0x10001
5 0 0xffffffff80003a10 0x10001
```

The PCs may move. The first interrupt must reach CPU 1, the second
CPU 0. The last argument is `0x10000 | 1` each time.

## Questions

1. Why restrict child pointers to the table dump?
2. Does this pair of walkers give Glimmung two independent kernels?

## How we know

Compare the C [ownership check](../../arch/aarch64/walk.c) with the
Python translation. The [tests](../../tools/aarch64/test.py) damage
a second page, introduce a cycle and redirect a pointer outside the dump.
The host also checks each interrupted PC and stack against a different
slot in `last_trap`. CPU 1 had SP `0xffffffffbffeefe0`. CPU 0 had
`0xffffffffbffffee0`. The main [look.c](../../monitor/look.c) still walks x86 tables.

## Answers

1. A bad entry can name an arbitrary physical address, including device
   registers. It is safe to reject a child outside the captured pool.
2. No. A second CPU still shares the first one's translations. A real
   monitor needs its own image, reserved RAM and page tables. Remove
   the monitor's pages from every nucleus alias and prove that a write
   from the nucleus fails while the monitor keeps running.
