# Lab 2 · Which memory is free?

[Arm handbook](README.md) · [Main lab 2](../02-which-memory-is-free.md) · [Previous](01-the-first-line.md) · [Next](03-when-an-instruction-fails.md)

The guest owns 256 MiB. Why does the nucleus report 327,680 frame indices
and only 64,921 free frames? A second question is more important. Who
will notice if the boot record promises the allocator our current stack?

## What you will see

```text
trial memory: 64921 of 64921 frames kept what was written, 64921 are free again
nucleus: arm walk: live frame marked free at 0x400dc000. I stop here.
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
| Linked image, boot data, tables and stack | `0x5d000 / 4096` | 93 |
| Bitmap | one bit per index through `0x50000000 / 4096` | 10 |
| Free | `65536 − 512 − 93 − 10` | 64,921 |

Frames are indexed from physical address zero. RAM ends at `0x50000000`.
That gives 327,680 indices, including the hole below RAM. At 32,768 bits
per bitmap page the bitmap takes ten pages beginning at `0x40000000`.
The first free frame is `0x4000a000`.

## Building it

1. Read [the physical reservations](../../arch/aarch64/main.c) and
   [the shared allocator](../../nucleus/memory/frames.c). The single free
   range describes the whole virtual RAM bank. The record excludes the
   linked image, handoff, translation tables, stack and device-tree block.
2. Inspect [the mapper](../../arch/aarch64/map.c). Each table has 512
   entries. Shifts 39, 30, 21 and 12 select nine bits at a time. A block
   at shift 21 covers 2 MiB. The first block needs 4 KiB pages so the
   writable data and read-only code can have different permissions.
3. Follow [frames_agree](../../arch/aarch64/walk.c). It bounds every
   child table to the linked table pool before following a descriptor.
   It rejects cycles, wrong attributes, mapped guard pages, missing
   coverage and incorrect physical targets. Each live kernel or stack
   frame must be marked taken. Free RAM may still have a direct alias.
4. The total mapping count is **65,118** pages. There are 65,024 direct
   RAM pages, 93 high image and stack aliases, and one device page.
   Counting translations is different from counting owned frames.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test memory
python3 tools/aarch64/run.py --accel tcg --test missing
python3 tools/aarch64/run.py --accel tcg --test badalias
python3 tools/aarch64/run.py --accel tcg --test double
```

In `missing` the loader shortens the stack reservation by one page but
keeps the translation. The last physical page is
`0x40080000 + 0x5d000 − 0x1000 = 0x400dc000`. The runner requires the
relevant refusal and the absence of trial output. A timeout fails.

## Questions

1. What would happen if all direct-map frames had to be marked taken?
2. Why refuse a writable direct alias even if the kernel text is read-only?

## How we know

The successful boot runs [trial_memory](../../nucleus/trials.c), which
writes a linked chain through the free pages and reads it back in reverse.
The [transcript](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/nucleus-tcg.txt)
also covers a wrong block target, missing block, bad type, table cycle,
out-of-pool child pointer and a mapped stack guard.

## Answers

1. The allocator could never give away a page. Mapping a frame for the
   kernel to access is different from claiming it for a live object.
2. Both addresses reach the same physical bytes. A write through the
   second address would change code fetched through the first.
