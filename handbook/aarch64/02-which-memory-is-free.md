# Lab 2 · Which memory is free?

[Arm handbook](README.md) · [Main lab 2](../02-which-memory-is-free.md) · [Previous](01-the-first-line.md) · [Next](03-when-an-instruction-fails.md)

We gave the allocator 1,024 pages and it says only 1,014 are free.
Which ten did we lose? Answer this before asking where a leak went.

## What you will see

```text
frames pool=1024 free=1014 frame=0x400da000 double-give=rejected
```

## What you need to know

Read [the main memory lab](../02-which-memory-is-free.md) on physical
frames, the bitmap and why the page tables must independently agree.
The Arm experiment passes a single synthetic free range to the same
[frames_start](../../nucleus/memory/frames.c). Only the range between
`pool` and `pool_end` belongs to this exercise.

The bitmap uses one bit per physical page from address zero up to the
highest end. In this build the end is `0x404d0000`. Dividing by 4,096
gives `0x404d0` or 263,376 frame indices. One bitmap page holds 32,768
bits. Eight pages cover 262,144 indices, which is just short. We need nine.

## Building it

The first pool page is a reservation used to test the exclusion list.
The next nine hold the bitmap. Starting from `0x400d0000` and advancing
ten pages gives `0x400da000`. `exercise_allocator` takes that frame,
returns it and attempts a second return. If the second call succeeded,
the count could increase while no new frame became free.

The MMU translates each RAM virtual address to the same physical address.
It still matters. The hardware needs Normal memory for the ring's atomic
increment. A level 1 table selects the RAM region and a level 2 entry
maps a 2 MiB block. A frame is still 4 KiB. The two units answer different
questions about translation and ownership.

## Try it

```sh
python3 - <<'PY'
import json
s = json.load(open("out/session/manifest.json"))["symbols"]
pages = (s["pool_end"] - s["pool"]) // 4096
bits = s["pool_end"] // 4096
used = 1 + (bits + 32767) // 32768
print(pages - used, hex(s["pool"] + 4096 * used))
PY
```

Compare the two numbers to `out/session/normal/serial.log`. Then open
[balance.c](../../nucleus/memory/balance.c). Identify the first place
where the two runs can differ.

## Questions

1. Why might moving the pool change the number of free frames?
2. Does the double-return check prove that the caller owned the frame?
3. Why is the full main lab's `frames_agree` missing here?

## How we know

The ELF supplies the addresses. [The lab](../../arch/aarch64/main.c)
checks every bitmap page and the initial reservation. [The host
decoder](../../tools/aarch64/run.py) repeats the calculation independently.

## Answers

1. A higher end can require another bitmap page even if the pool size
   stays the same. Holes below RAM still consume indices.
2. No. It detects that a frame is already free. It cannot establish who
   owned a reserved or allocated page.
3. The existing walker recognizes x86 entries. This fixture leaves it
   out. A real Arm port must independently verify translation tables,
   image, stack, boot data and all exclusions before using general RAM.
