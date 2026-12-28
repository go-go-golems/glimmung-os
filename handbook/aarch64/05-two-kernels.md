# Lab 5 · Two kernels in one machine

[Arm handbook](README.md) · [Main lab 5](../05-two-kernels.md) · [Previous](04-a-record-that-survives.md) · [Next](06-when-a-kernel-hangs.md)

Can the nucleus destroy its observer with one bad store? First use two
CPUs in a single kernel. Then use two separately linked kernels and
try to overwrite the monitor's memory from the nucleus. The important
evidence comes after the fault, when the host sends a new question.

## What you will see

```text
fault: cpu=0 vector=4 pc=0xffffffff80002aa4 sp=0xffffffffbfffff10 esr=0x96000046
fault address: 0xffff80004fe00000
fault: stopped
monitor: build 02993208b2815698
monitor: affinity=0x1 root=0x4fe1f000 observing=0x400ce000
monitor: events=4 last=6 log=404 crc=8679321e
monitor: fault pc=0xffffffff80002aa4 sp=0xffffffffbfffff10 esr=0x96000046 far=0xffff80004fe00000
monitor: instruction=0xf900001f
monitor: ready
monitor: reply 1 B pc=0xffffffff80002aa4 mark=0x474c494d4d554e47
monitor: reply 2 K pc=0xffffffff80002aa4 mark=0x474c494d4d554e47
```

The letters come from the host, one at a time. They change on each run.
Other builds will have different addresses. Before looking at that
exchange, here is how an observer finds `kernel_main` in the nucleus.

```text
table 0x400ce000 slot 511  0x00000000400d5003
table 0x400d5000 slot 510  0x00000000400d6003
table 0x400d6000 slot   0  0x00000000400d7003
table 0x400d7000 slot   4  0x0040000040084787
0xffffffff80004a98 -> 0x40084a98
```

As a control, the single-kernel `smp` trial starts CPU 1 and exchanges
two interrupts.

```text
smp: PSCI CPU_ON target=0x1 status=0
smp: SGI 1 pending while masked on CPU 1
smp: CPU 0 -> 1 -> 0, both handlers returned
```

## What you need to know

In [main lab 5](../05-two-kernels.md) the monitor reads the nucleus.
That now works on Arm. On the F12 the monitor starts the nucleus.
Here the Arm bootstrap starts the monitor on CPU 1 and enters the
nucleus on CPU 0. Linux can check both from outside the VM.

| Property | `smp` | `neighbour` |
|---|---|---|
| CPU 0 | Nucleus | Same nucleus Image |
| CPU 1 | Second thread of execution in that nucleus | Separately linked `monitor.elf` |
| Translation tables | One upper tree | Separate trees and stacks |
| How do we know CPU 1 ran? | It returned from an interrupt and sent a reply | It read the failed instruction and answered two fresh requests |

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
drop the attributes and add the original offset `0xa98`. The result is
`0x40084a98`. A level 2 block would finish one step earlier, keeping
21 offset bits. The log and event array can span several pages, so
`check_span` checks the translation of each one before coalescing a read.

### Control experiment with the same address space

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

### Give the observer its own memory

[The build](../../tools/aarch64/build.py) links `lab.elf` and
`monitor.elf` separately. The loader never maps the final 2 MiB into the
nucleus. It starts the second image with PSCI at `0x4fe01000` and passes
the address of [a private record](../../arch/aarch64/partition.c) in x0.

| Physical address in the recorded VM | Purpose |
|---|---|
| `0x40080000` | Nucleus Image |
| `0x400ce000` | Nucleus TTBR1 root |
| `0x4fe00000` | Private word, readiness tick and answer count |
| `0x4fe01000` | First instruction of the Monitor binary |
| `0x4fe1f000` | Monitor TTBR1 root |
| `0x4ffff000` | Monitor's boot record |

CPU 1 clears its own BSS. [Its mapper](../../monitor/aarch64/map.c)
gives it a guarded stack, private code, data, vectors and log. It
can also read the first 2 MiB of RAM. That window is read-only and
execute-never. It contains every object this observer needs. The
monitor checks the expected build ID and publishes readiness. CPU 0
now finishes its bootstrap and drops all low translations.

### Follow the store

The trial takes the first range kept back in its boot record. It adds
`DIRECT` to the physical start. At `fault_neighbour`, `str xzr, [x0]`
would zero the private word. Both trees select slots 256, 1 and 127.
In the nucleus, slot 127 is zero. In the monitor, it points at a fourth
table. Slot 0 there maps the word read-write and execute-never.

After the abort the nucleus records its registers and event, prints
its last line and publishes a terminal flag with a release store. Only
after an acquire load does [the observer](../../monitor/aarch64/main.c)
read those bytes. Its [C walker](../../monitor/aarch64/look.c) bounds
every child to the nucleus table pool and checks each physical output
against the linked layout. It rejects a cycle, an unexpected block or
a redirected page. It reads the actual instruction at the saved PC.

## Try it

Start with the new experiment. The last command compares the saved
registers byte for byte. It should print nothing.

```sh
python3 tools/aarch64/run.py --accel tcg --test neighbour
python3 tools/aarch64/walk.py out/session/neighbour 0xffff80004fe00000
python3 tools/aarch64/walk.py --monitor out/session/neighbour 0xffff80004fe00000
python3 tools/aarch64/walk.py --monitor out/session/neighbour monitor_main
cmp out/session/neighbour/{trap.bin,monitor-trap.bin}
```

Expect `unmapped` in the first walk and `0x4fe00000` in the second.
Resolve the PC against the nucleus ELF, even when you got the value
from the monitor. This build reports `arch/aarch64/traps.S:101`.

```sh
python3 - <<'PY'
import json, subprocess
r = json.load(open("out/session/neighbour/report.json"))
subprocess.run(["aarch64-linux-gnu-addr2line", "-e", "out/arm64/lab.elf",
                hex(r["fault_pc"])], check=True)
PY
```

Now compare the single-kernel control with the two-kernel trial.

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
2. Would this prevent a privileged nucleus from mapping the page itself?

## How we know

Compare the C [ownership check](../../arch/aarch64/walk.c) with the
Python translation. The [tests](../../tools/aarch64/test.py) damage
a second page, introduce a cycle and redirect a pointer outside the dump.
The host also checks each interrupted PC and stack against a different
slot in `last_trap`. CPU 1 had SP `0xffffffffbffeefe0`. CPU 0 had
`0xffffffffbffffee0`. The main [look.c](../../monitor/look.c) still walks x86 tables.

For `neighbour`, Linux stops both CPUs after the replies. It compares
the two logs with the UART bytes and checks the monitor's instruction
word against the nucleus page, both saved frames, the private word
and all 512 reservation bits. An offline test redirects an unrelated
block at the monitor. Checking only the faulting address would miss it.
See the [transcript](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/monitor-tcg.txt).

## Answers

1. A bad entry can name an arbitrary physical address, including device
   registers. It is safe to reject a child outside the captured pool.
2. No. Both kernels run at EL1. The installed translations catch
   unintended access. A privileged kernel could install a different
   mapping. The two kernels also share the virtual UART. A stronger
   boundary would need control of translation at a higher level and
   separate attention to DMA and device ownership.
