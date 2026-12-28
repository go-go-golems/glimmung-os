# What the kernels share

The nucleus and the monitor are two kernels, and both have to start, write a log,
and report a crash. That code is here once. Each kernel is linked with its own
copy, so while they run they have nothing in common: if one of them is damaged,
the other still has its own.

| File | What it does | Who uses it |
|---|---|---|
| `base/base.c` | number types, memory copies, text into a buffer, one line of the settings | loader and kernels |
| `kernel/start.c` | what each kernel does first: read the boot record, get the processor into a known state | kernels |
| `kernel/log.c` | lines of text, to the serial port and into memory | kernels |
| `kernel/build_id.c` | the number that identifies this build | kernels |
| `kernel/faults.c` | when an instruction fails: write the crash record, store it, restart | kernels |
| `kernel/events.c` | what a kernel does, as a ring of small structures for a program to count and compare | kernels |
| `kernel/layout.c` | a number computed from the headers of all structures that the monitor reads in the nucleus | kernels |
| `kernel/stop.c` | hold a processor so that somebody else can look at its registers | kernels |

| `net/` | frames, TCP and HTTP | monitor, program `http` |
| `usb/` | the USB controller, network adapters, card readers, our parts of a card (`part.c`), and blocks for the store (`blocks.c`) | monitor, program `usb` |
| `store/` | SQLite's files on numbered blocks (`files.c`), and what it wants from C (`library.c`) | monitor, program `store` |
| `program/` | the bundle of programs | nucleus, programs |

`base/` uses nothing of ours. `kernel/` uses `base/`, the processor's code in
`arch/x86_64/`, and the boot and crash records in `boot/`.

A kernel that uses `kernel/` says who it is. Its lines in the log begin with this
name:

```c
const char kernel_name[] = "nucleus";
```

## Names that are read from outside

The monitor finds these variables in the nucleus's file by their names, and reads
them in the nucleus's memory:

| Variable | Declared in | What the monitor does with it |
|---|---|---|
| `the_log` | `kernel/log.h` | copies new lines into its own log |
| `the_events` | `kernel/events.h` | copies new events into its history |
| `the_layout` | `kernel/layout.h` | refuses a nucleus with another number than its own |
| `the_crash` | `kernel/faults.h` | notices a crash and shows the report |
| `the_stop` | `kernel/stop.h` | holds the processors and reads their registers |

If you change the layout of one, both kernels have to be new. Replacing only the
nucleus is not enough, and `the_layout` makes the monitor refuse it. Restart the
machine then.

## What belongs in here

Code that a second user needs in the same form. What only one kernel uses stays
with that kernel, and what depends on this kind of processor is in `arch/`. There
is no C library.

Labs [1](../handbook/01-the-first-line.md),
[3](../handbook/03-when-an-instruction-fails.md),
[4](../handbook/04-a-record-that-survives.md) and
[6](../handbook/06-when-a-kernel-hangs.md) explain these files.
