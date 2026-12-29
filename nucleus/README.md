# The nucleus

This is the kernel of Glimmung OS. It is going to hold only what must stay true
even if a program stops at its very next instruction: who owns which memory, who
may send a message to whom, which thread runs. Drivers, the network, the screen
and every service will run outside of it.

It runs programs that cannot damage each other, takes the processor back from those
that do not stop, and carries messages between them. It starts one program, `init`,
and that one starts all others.

```sh
tools/build.sh
tools/qemu.sh                   # start it, and show its log
tools/qemu.sh trial=memory      # and let it try out all free memory
```

## What happens at a start

1. Whoever starts it, the loader or the monitor, puts it into memory, builds its
   first page tables and writes a **boot record**
   ([`boot/bootinfo.h`](../boot/bootinfo.h)): which memory there is, what is in
   use, which processors it may have. It looks for nothing else.
2. `start` in [`arch/x86_64/entry.S`](../arch/x86_64/entry.S) (on AArch64
   [`boot/virt/entry.S`](../boot/virt/entry.S)) is its first
   instruction, and calls `kernel_main()` in [`main.c`](main.c).
3. `kernel_start()` in [`lib/kernel/start.c`](../lib/kernel/start.c) reads the
   boot record and puts the processor into a state of which we know everything.
   From here on, an instruction that fails gives a report.
4. `frames_start()` notes for each page of memory whether it is free.
   `frames_agree()` compares that with the page tables. If they contradict each
   other, the nucleus says where, and stops.
5. It writes what it does into a ring of events (`lib/kernel/events.h`), for
   whoever wants to count and compare: the start, each page that is taken or
   given back, each trap, the end.
6. If the settings contain `trial=NAME`, that trial runs. Then the processor
   sleeps.

## Files

| File | What it does |
|---|---|
| `main.c` | the steps above |
| `memory/frames.c` | which pages of physical memory are free; take one, give one back |
| `memory/space.c` | the memory that one program sees, and copying to and from it |
| `execution/process.c` | programs begin, take turns and end |
| `execution/calls.c` | what a program can ask ([`abi/calls.h`](../abi/calls.h)) |
| `execution/handles.c` | the numbers with which a program names things |
| `device/interrupt.c` | interrupts for programs, and signals, which programs cause |
| `device/device.c` | a PCI device in the hands of one program |
| `x86_64/iommu.c` | which memory a device can reach, and which interrupts it can cause (`device/iommu.h`) |
| `aarch64/smmu.c`, `aarch64/its.c` | the same for the other processor, where these are two units |
| `ipc/endpoint.c` | requests, and who may answer them |
| `trials.c` | tests that need the real machine |

Most of the trials break something on purpose:

| `trial=` | What it does |
|---|---|
| `memory` | writes to every free page and reads it back |
| `null` | writes through a null pointer |
| `constant` | writes to a constant |
| `data` | runs data as if it were code |
| `divide` | divides by zero |
| `address` | uses an address that cannot exist |
| `stack` | calls itself until the stack is full |
| `breakpoint` | stops at a breakpoint, and goes on |
| `neighbour` | writes to memory that is kept back from it |
| `hang` | waits forever, with interrupts switched off |
| `deaf` | the same, and has erased its table of traps before. On AArch64: and hears no signal at all |
| `tidy` | takes 100 pages and gives them back |
| `leak` | the same, but keeps one of them |
| `late` | only on AArch64: sets an alarm while the last one is still on its way |

All but `memory`, `tidy` and `leak` are in `x86_64/trials.c`.
[`aarch64/trials.c`](aarch64/trials.c) has those of the other processor, where dividing by
zero is no mistake.

## Two processors

Every file here is compiled for x86-64 and for AArch64, except the two folders with those
names. They hold the trials, and `frames_agree()`, which compares the list of free memory
with the page tables. Everything else that depends on the processor is behind the headers
in [`arch/`](../arch/README.md).

## Rules

- **It knows no names.** No service, runtime or window appears in here, and no
  monitor. Adding a program to the system must leave `nucleus.elf` unchanged.
- **There is one nucleus.** Development and the finished system start the same
  file.
- **Nothing in it waits.** What a program waits for is written in its record. There
  is one stack for each processor and none for a program.
- **One lock.** Whoever holds it never waits for another processor.
- **Pages of a device go back last.** First it stops, then the IOMMU says that
  nothing is on its way.
- **A request that was taken is never given to somebody else.** If its receiver ends,
  the client learns that nobody knows what has happened.
- **A file appears with its first caller.**

## Change it while it runs

```sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on &
tools/glim log -f
```

Change a line here. In a second terminal, `tools/build.sh && tools/glim start`
puts the new nucleus into the place of the old one, in about two seconds.

## Read on

- Labs [2](../handbook/02-which-memory-is-free.md),
  [3](../handbook/03-when-an-instruction-fails.md) and
  [4](../handbook/04-a-record-that-survives.md) build what is here.
- [From the first instruction to memory that can be trusted](../reports/01-from-the-first-instruction-to-memory-that-can-be-trusted.md)
  tells how it came about.
- `tests/memory.c` runs the code for free memory on your computer.
