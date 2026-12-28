# Lab 1 · The first line

[Arm handbook](README.md) · [Main lab 1](../01-the-first-line.md) · [Next](02-which-memory-is-free.md)

How does the same C function start on two different processors? The F12
loader and our Arm bootstrap both leave the nucleus a physical address.
The interesting part is how the processor reaches that function while
the addresses it can use are changing.

## What you will see

```text
nucleus: build dc2dadcaf34d9974
nucleus: boot 1, start 1, 1 processors, 8 ms after the loader began
virt: PL011=0x9000000 DTB block=0x48000000 image=225 bitmap=10
arm walk: root=0x40136000 pages=65253 TTBR0=off guard=absent
nucleus: 64789 of 327680 frames are free, 253 MiB
nucleus: no program gets a device: there is no IOMMU
nucleus: the first program does not run: the bundle of programs is damaged
nucleus: 1 processors run programs
nucleus: end of run, 64789 frames are free
```

This machine gets no file with programs, so the nucleus says that it cannot
start one, and goes to rest. [Programs on Arm](programs.md) gives it one. The
build ID, elapsed time and layout can change. These are the lines
from the [recorded run](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt).

## Before you start

Follow the [build steps](README.md#how-to-work-through-a-lab). In
[the first x86 lab](../01-the-first-line.md), read how an EFI loader
and nucleus agree on their first instruction. Keep the handoff and
build-ID exercises. Our current Arm loader is part of the raw Image.

## What you need to know

The first word occupies the bytes `10 00 00 14`. In little-endian order
that is `0x14000010`, a branch forward by 16 instructions. Sixteen times
four skips the 64-byte Image header. At offset 8 the header requests a
load offset of `0x80000` above the RAM base `0x40000000`. The initial
PC is `0x40080000`. The ELF, however, names `_start` at
`0xffffffff80000000`. The processor will see the image at that second
address only after turning on translation.

## Building it

1. In [entry.S](../../boot/virt/entry.S) register `x0` initially holds
   the physical address of a flattened device tree. Install the first
   stack and vectors and clear the uninitialized data. Before the high
   branch, references relative to the current instruction reach the low
   copy. A pointer filled in by the linker may already point high.
2. [tree.c](../../boot/virt/tree.c) reads the RAM description, PL011
   serial port, CPU identities, interrupt controller, virtual timer and
   settings. [prepare](../../boot/virt/main.c)
   writes a [boot record](../../boot/bootinfo.h) and returns
   its physical address in `x0`. The register now has a different meaning.
3. [map.c](../../boot/virt/map.c) builds both views. The processor
   enables translation while fetching low instructions from a temporary
   read-only block. It branches high, selects the high stack, moves the
   vector base, disables TTBR0 walks and invalidates old translations.
4. Now `bl kernel_main` reaches [the same C function](../../nucleus/main.c)
   as the F12. [kernel_start](../../lib/kernel/start.c) adds `DIRECT`
   to the record address, validates the header and prints the linked
   build ID. The first line proves we reached shared startup. It says
   nothing yet about whether every page is safe to allocate.
5. Only CPU 0 clears the nucleus's data and calls `kernel_main`.
   In [lab 5](05-two-kernels.md) look at the two ways CPU 1 starts.
   In `smp` it receives its number, 1, and uses the existing tables. In
   `neighbour` it receives the physical address of a separate record
   and clears only the second kernel's data.

## Try it

```sh
od -An -tx1 -N64 out/arm64/Image
llvm-readelf -n out/arm64/lab.elf out/arm64/monitor.elf
llvm-nm -n out/arm64/lab.elf | grep -E 'kernel_main|frames_agree'
python3 tools/aarch64/run.py --accel tcg --test normal
```

Find `41 52 4d 64` at byte 56. Compare the first 16 hexadecimal digits
of the nucleus build ID with the serial line. The second ELF has its
own build ID. The monitor also carries the full 20-byte ID of the
nucleus it expects. [Changing one byte](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/monitor-mismatch.txt)
prevented the bootstrap from proceeding.

## Questions

1. Why give QEMU `Image` when the ELF has more information?
2. Why did one build fail reading `0xffffffff80006018` at a low PC?

## How we know

Read [QEMU's virt conventions](https://www.qemu.org/docs/master/system/arm/virt.html)
and the [Arm64 Image protocol](https://docs.kernel.org/arch/arm64/booting.html).
The [diary](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/reference/01-diary.md)
records two early faults and the instructions that caused them.

## Answers

1. Direct Image boot gives us the device tree in `x0`. ELF loading follows
   a different convention. Keep the ELF on the host to explain addresses.
2. The compiler fetched a high pointer through the global offset table.
   Translation was still off. The small static code model and direct
   PC-relative access fixed that load. An initialized structure with a
   pointer in it has the same problem even without a GOT: it happened again
   when the settings moved into the boot record. `check_early` in
   [build.py](../../tools/aarch64/build.py) now refuses both in `boot/virt`.
