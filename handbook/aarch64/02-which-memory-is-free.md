# Lab 2 · Which memory is free?

[Arm handbook](README.md) · [Main lab 2](../02-which-memory-is-free.md) · [Previous](01-the-first-line.md) · [Next](03-when-an-instruction-fails.md)

The guest owns 256 MiB. Why does the nucleus report 327,680 frame indices
and only 64,789 free frames? A second question is more important. Who
will notice if the boot record promises the allocator our current stack?

## What you will see

```text
trial memory: 64789 of 64789 frames kept what was written, 64789 are free again
nucleus: arm walk: live frame marked free at 0x40160000. I stop here.
```

Those lines are from different boots. The second one must stop before
the first trial write.

## What you need to know

[Main lab 2](../02-which-memory-is-free.md) asks the allocator and the
page tables the same question independently. The allocator reads the
boot record. The Arm walker starts at the actual `TTBR1_EL1` register
and checks the addresses used by the running kernel.

| Quantity in the recorded build | Calculation | Pages |
|---|---|---:|
| RAM | 256 MiB divided by 4 KiB | 65,536 |
| Device tree exclusion | one 2 MiB block | 512 |
| Linked image, boot data, tables and stacks | `0xe1000 / 4096` | 225 |
| Bitmap | one bit per index through `0x50000000 / 4096` | 10 |
| Free | `65536 − 512 − 225 − 10` | 64,789 |

Frames are indexed from physical address zero. RAM ends at `0x50000000`.
That gives 327,680 indices, including the hole below RAM. At 32,768 bits
per bitmap page the bitmap takes ten pages beginning at `0x40000000`.
The first free frame is `0x4000a000`.

## Building it

1. Read [the physical reservations](../../boot/virt/main.c) and
   [the shared allocator](../../nucleus/memory/frames.c). The single free
   range describes the whole virtual RAM bank. The record excludes the
   linked image, handoff, translation tables, both stacks and DTB block.
2. Inspect [the mapper](../../boot/virt/map.c). Each table has 512
   entries. Shifts 39, 30, 21 and 12 select nine bits at a time. A block
   at shift 21 covers 2 MiB. The first block needs 4 KiB pages so the
   writable data and read-only code can have different permissions.
3. Follow [frames_agree](../../nucleus/aarch64/walk.c). It bounds every
   child table to the linked table pool before following a descriptor.
   It rejects cycles, wrong attributes, mapped guard pages, missing
   coverage and incorrect physical targets. Each live kernel or stack
   frame must be marked taken. Free RAM may still have a direct alias.
4. The total mapping count is **65,253** pages on the one-CPU board.
   There are 65,024 direct RAM pages, 225 high image and stack aliases,
   and four device pages. PL011 and the interrupt distributor take one
   page each. Two more hold the local controls for CPU 0. Adding CPU 1
   adds two such controls, bringing the total to **65,255**. Both stacks
   were already reserved. The free frame count stays the same.

### What does the second kernel cost?

In a two-kernel boot the loader gives CPU 1 and the final 2 MiB to the
monitor. The nucleus sees one CPU, four device pages and 512 fewer
direct RAM pages. Its walker checks every excluded bitmap bit. It must
count `65,253 − 512 = 64,741` mapped pages and `64,789 − 512 = 64,277`
free frames. The same `trial_memory` runs in both cases.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test memory
python3 tools/aarch64/run.py --accel tcg --test watch-memory
python3 tools/aarch64/run.py --accel tcg --test missing
python3 tools/aarch64/run.py --accel tcg --test badalias
python3 tools/aarch64/run.py --accel tcg --test double
python3 tools/aarch64/walk.py out/session/smp 0xffffffffbffef000
python3 tools/aarch64/walk.py out/session/smp 0xffffffffbffde000
```

The two walks should end in `unmapped`. These are the guards below
the two separate 64 KiB stacks. We can also test a guard by actually
[trying to write there](03-when-an-instruction-fails.md).

In `missing` the loader shortens the stack reservation by one page but
keeps the translation. The last physical page is
`0x40080000 + 0xe1000 − 0x1000 = 0x40160000`. The runner requires the
relevant refusal and the absence of trial output. A timeout fails.

## Questions

1. What would happen if all direct-map frames had to be marked taken?
2. Why refuse a writable direct alias even if the kernel text is read-only?

## How we know

The successful boot runs [trial_memory](../../nucleus/trials.c), which
writes a linked chain through the free pages and reads it back in reverse.
The [transcript](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt)
also covers a wrong block target, missing block, bad type, table cycle,
out-of-pool child pointer and a mapped stack guard.

## Answers

1. The allocator could never give away a page. Mapping a frame for the
   kernel to access is different from claiming it for a live object.
2. Both addresses reach the same physical bytes. A write through the
   second address would change code fetched through the first.
