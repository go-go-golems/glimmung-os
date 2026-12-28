# Lab 5 · Two kernels in one machine

[Arm handbook](README.md) · [Main lab 5](../05-two-kernels.md) · [Previous](04-a-record-that-survives.md) · [Next](06-when-a-kernel-hangs.md)

A CPU tells us that `kernel_main` is at `0xffffffff80003394`. Asking QEMU
for that physical address would read past all the RAM in the machine.
How can an observer check what lies there without running guest code?

## What you will see

```text
table 0x400c3000 slot 511  0x00000000400c9003
table 0x400c9000 slot 510  0x00000000400ca003
table 0x400ca000 slot   0  0x00000000400cb003
table 0x400cb000 slot   3  0x0040000040083787
0xffffffff80003394 -> 0x40083394
```

## What you need to know

In [main lab 5](../05-two-kernels.md) the monitor reads the nucleus.
Here Linux is the independent observer. Only one guest CPU runs. A
physical address inside this VM describes guest RAM, never a pointer
to dereference in the Python process.

The image's load address and linked address give one way to predict
where its symbols should land. Use that relationship to locate the
contiguous table pool. Once QEMU has stopped the machine, read the
pool into `tables.bin`. The host can now compare the prediction with
the mappings that actually exist.

## Building it

Open [walk.py](../../tools/aarch64/walk.py). In the example, bits
47 through 39 select index 511. Read eight little-endian bytes at
`0x400c3000 + 511 × 8`. The low two bits are both set. At this level
that means descend to `0x400c9000`. The next two indices are 510 and 0.

At the final level, index 3 names a 4 KiB page. Keep the address bits,
drop the attributes and add the original offset `0x394`. The result is
`0x40083394`. A level 2 block would finish one step earlier, keeping
21 offset bits. The log and event array can span several pages, so
`check_span` checks the translation of each one before coalescing a read.

## Try it

```sh
python3 tools/aarch64/walk.py out/session/hang kernel_main
python3 tools/aarch64/walk.py out/session/hang the_events
python3 tools/aarch64/walk.py out/session/hang 0xffff800040200123
python3 tools/aarch64/walk.py out/session/hang 0xffffffffbffef000
```

The third query ends at a block and returns `0x40200123`. The last one
asks for the guard page below the high stack. Expect `unmapped`.

## Questions

1. Why restrict child pointers to the table dump?
2. Does this pair of walkers give Glimmung two independent kernels?

## How we know

Compare the C [ownership check](../../arch/aarch64/walk.c) with the
Python translation. The [tests](../../tools/aarch64/test.py) damage
a second page, introduce a cycle and redirect a pointer outside the dump.
The main [look.c](../../monitor/look.c) still walks x86 tables.

## Answers

1. A bad entry can name an arbitrary physical address, including device
   registers. It is safe to reject a child outside the captured pool.
2. No. The independent observer still lives on Linux. The next Arm
   version needs a second CPU, separate stacks and address spaces, a PSCI
   launch and a release/acquire acknowledgement before reading the other
   CPU's state. Keep the monitor's pages out of the nucleus direct map.
