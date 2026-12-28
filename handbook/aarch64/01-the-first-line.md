# Lab 1 · The first line

[Arm handbook](README.md) · [Main lab 1](../01-the-first-line.md) · [Next](02-which-memory-is-free.md)

Who puts the address of the first device into our hands? In the main lab
a firmware application loads a kernel and hands it a record. Here QEMU
places one image in RAM and tells it where to find a description of the
virtual computer. Follow that address to the first printed character.

## What you will see

```text
GLIMMUNG A0 EL1 FDT=0x48000000 PL011=0x9000000 CNTFRQ=62500000
```

These are values from one run. The board description and the frequency
can change. The test requires the guest to discover them.

## Before you start

Follow the [build steps](README.md#how-to-work-through-a-lab). In
[the first x86 lab](../01-the-first-line.md), read how the loader and
kernel agree on their first instruction. Keep the idea of that agreement.

## What you need to know

An Arm64 Image begins with 64 bytes. The first word in ours occupies the
bytes `10 00 00 14`. In little-endian order this is `0x14000010`, a
branch forward by 16 instructions. Sixteen times four lands exactly
after the header. The loader can read the header. The CPU skips it.

The file starts at `0x40080000`. QEMU's virt RAM starts at `0x40000000`.
The eight bytes at file offset 8 encode the difference, `0x80000`. The
image size at offset 16 also reserves the uninitialized data, stack and
allocation pool. Merely counting the bytes in the file would miss them.

## Building it

1. Follow `_start` in [entry.S](../../arch/aarch64/entry.S). The first
   argument register, `x0`, holds the physical address of a flattened
   device tree (FDT). Leave it alone while selecting a stack, installing
   exception vectors and clearing uninitialized data.
2. In [virt.c](../../arch/aarch64/virt.c), `read_virt` walks the tree.
   It finds a UART compatible with `arm,pl011`. Its `reg` property
   contains a base and a size. Each is two big-endian 32-bit cells.
   The previous paragraph's little-endian rule described a different file.
3. In [main.c](../../arch/aarch64/main.c), `map_lab` maps that block
   as device memory. `serial_write` reads the flags register at offset
   `0x18` until the transmit FIFO has room, then writes a character at
   offset zero. This UART is a QEMU device.

## Try it

```sh
od -An -tx1 -N64 out/arm64/Image
python3 tools/aarch64/run.py --accel tcg --test normal
```

Find `41 52 4d 64` at byte 56. Read the last guest line too. The guest
asked the virtual firmware to power off with a hypervisor call. Linux
kept running.

## Questions

1. Why pass `Image` to QEMU when `lab.elf` has the symbols?
2. What could happen before the first character if the compiler reads
   two cells as one 64-bit word?

## How we know

[QEMU's virt board](https://www.qemu.org/docs/master/system/arm/virt.html)
describes the two boot conventions. The
[Arm64 boot protocol](https://docs.kernel.org/arch/arm64/booting.html)
defines the raw header and register values. Our
[diary](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/reference/01-diary.md)
records a fault at `0x48000174`.

## Answers

1. The raw kernel follows the Image convention with the FDT in `x0`.
   QEMU treats an ELF as a different boot path. We keep the ELF on Linux
   so its addresses and source lines can explain the guest.
2. That address is divisible by four and not by eight. Before enabling
   translation, the wider load took an alignment fault. It was the load
   in `pair`, before any access to the console. `-mstrict-align` fixed it.
