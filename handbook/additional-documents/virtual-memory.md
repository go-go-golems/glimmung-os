# Virtual memory

Every address that a program or our kernel uses is translated by the processor before
it reaches memory. This document explains how, for x86-64 and for AArch64 (Arm). It
belongs to [lab 1](../01-initial-boot.md), in which you write the code for it, and can be
read by itself.

The numbers are from our own runs. On another machine the physical addresses differ.

## Physical and virtual addresses

A **physical address** numbers the bytes in the memory chips. The firmware decides which
part of memory our kernel gets, so its physical address changes from run to run:
`1c1dc000` once, `1c1de000` another time.

A program that contains the addresses of its own functions and variables cannot be
moved around like that. So it uses **virtual addresses**, which are fixed when it is
linked. Our kernel is linked for `ffffffff80000000`. For every access, the processor
looks up which physical address is meant.

This gives a kernel three things:

| | How |
|---|---|
| A fixed address for code | the lookup leads to wherever the code really is |
| Protection | an address without an entry cannot be used, and an entry says what is allowed |
| Separate memory for each program | each program has a lookup of its own |

## Page tables

Memory is translated in pieces of 4096 bytes, called **pages**. A page of physical memory
is also called a **frame**. The lookup uses **page
tables**, which the kernel writes. Each table is one page with 512 entries of 8 bytes.
Four tables are used one after the other. The place inside of the page is not
translated.

This is how the processor finds the build ID of our kernel:

<!-- x86 -->

![One translation. The numbers in the tables are the contents of the entries, without the leading zeros.](../pictures/01-page-walk.svg)

The register [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281) has the physical address of the first table. Bits 48 to 63 of the
address select nothing. They have to repeat bit 47
([Intel manual, volume 3A, section 5.5.4](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3282)).

<!-- arm -->

![One translation on Arm. The numbers in the tables are the contents of the entries, with most of the leading digits left out.](../pictures/01-page-walk-arm.svg)

There are two first tables. [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) has the address of the one for addresses that begin
with ones, and [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) of the one for those that begin with zeros
([Arm, *AArch64 memory management*, chapter 5](https://documentation-service.arm.com/static/68e680a2587fd957f5efd742#page=21)).
Arm also knows pages of 16 and 64 KiB. We do not use them.

<!-- both -->

**Large pages.** An entry of the third table can end the translation and stand for 2 MiB
at once. Our direct map (see below) uses them. Without them, a machine with 32 GiB would
need 8 million entries for it, which is 64 MiB of tables.

## Entry format

An entry contains the physical address of the next table or of the page. Such an address
ends in 12 zero bits, so these bits are free for other uses. The highest bits are, too.

| Meaning | x86-64 | AArch64 |
|---|---|---|
| The entry is valid | bit 0 is 1 | bit 0 is 1 |
| 2 MiB at once | bit 7 is 1 | bit 1 is 0 |
| May be written | bit 1 is **1** | bit 7 is **0** |
| Programs may use it | bit 2 is 1, in all four entries | bit 6 is 1 |
| No instructions may run here | bit 63 is 1 | bit 53 (kernel) and 54 (programs) are 1 |
| Has been used | bit 5, set by the processor | bit 10. We set it ourselves, or the first use is an error |
| Registers of a device: no cache | bits 3 and 4 | bits 2 to 4, a number in a list (register [MAIR](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/MAIR-EL1--Memory-Attribute-Indirection-Register--EL1-)) |

The bits that protect are partly reversed. On x86-64 a forgotten bit usually takes a
right away. On AArch64 it can give one.

So the code of our kernel never names a bit. It asks for a right, for example
`page_entry(address, MAP_WRITE)`. `arch/x86_64/paging.h` and `arch/aarch64/paging.h` turn
this into bits.

## TLB

One translation costs four reads from memory. It would be needed for every instruction
and every variable. So the processor keeps the results in the **TLB**, *translation
lookaside buffer*. An entry in it has the number of a page, where that page is, and what
is allowed there.

![The TLB is asked first. The page tables are read only if the translation is missing there.](../pictures/01-tlb.svg)

**The processor does not notice when you change a page table in memory.** It may go on
using the old translation. Whoever changes or removes an entry has to say so:

<!-- x86 -->

| Instruction | What it removes from the TLB |
|---|---|
| [`invlpg ADDRESS`](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=1189) | the translation of this one page |
| [`mov ..., %cr3`](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=1321) | all translations, except for pages that are marked as global. We never mark any |

These rules are in the [Intel manual, volume 3A, section 5.10.4.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3308).
Loading CR3 with a new first table therefore also removes the old translations.

<!-- arm -->

| Instruction | What it removes from the TLB |
|---|---|
| [`tlbi vmalle1`](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Instructions/TLBI-VMALLE1--TLBI-VMALLE1NXS--TLB-Invalidate-by-VMID--All-at-stage-1--EL1) | all translations of this processor for the kernel and its programs |

There are others for a single page. We have not needed them yet. Writing a new address
into [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) or [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) removes **nothing**, so `tlbi` has to follow.

After *adding* an entry, `dsb ishst; isb` is needed as well. Otherwise the next
instruction may still find the old, empty entry (`tables_changed()`).

<!-- both -->

In the other direction nothing can be relied on either. The processor may forget a
translation at any time, and it may load one for an address that nobody has used yet.

## Address space of the kernel

This is what our kernel sees after its start in lab 1, shortened:

```text
ffff800000000000-ffff80001f000000 -rw    all of RAM once more, with some gaps
ffffffff80000000-ffffffff80002000 -r-    code and constants
ffffffff80002000-ffffffff80013000 -rw    variables
ffffffffbfff0000-ffffffffc0000000 -rw    stack
```

![Two address spaces. The lines show where each part of the kernel's memory really is. The place of the stack was not in the log, so the picture names no number for it.](../pictures/01-two-address-spaces.svg)

- **Direct map.** Entries in page tables are physical addresses, but the kernel can only
  use virtual ones. So all of RAM appears a second time, at `DIRECT` + its physical
  address. `DIRECT` is `ffff800000000000`.
- **Gap below the stack.** The page below the stack has no entry. A function that calls
  itself without end causes an error there, and does not overwrite other memory.
- **No entry for address 0.** A null pointer causes an error.

## Address spaces of programs

From milestone 3 on, the kernel runs programs. Each has page tables of its own
(`nucleus/memory/space.c`), and its code begins at `400000`. The same virtual address
leads to different memory in each program.

When a program asks the kernel for something, the kernel's code has to be visible, too:

<!-- x86 -->

There is only one first table. So its upper half, 256 entries, is the same in every
program: a copy of the kernel's. Bit 2 is missing in these entries, and the program
cannot use them.

<!-- arm -->

[TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) always has the kernel's table. Only [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) changes from program to program, and
nothing is copied.

<!-- both -->

## Changing to other page tables

The code that changes the tables is itself read through them. At the moment of the change,
its address has to mean the same place in the old and in the new tables. So our loader
builds two sets. `firmware_tables` also translates all low addresses to themselves, and
`tables` has none of them.

<!-- x86 -->

1. Write the new tables completely.
2. Load [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281).
3. Jump to the kernel's address.

<!-- arm -->

1. Write the new tables completely, and send them from the cache to memory.
2. Switch translation off. The registers for the meaning of the bits ([MAIR](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/MAIR-EL1--Memory-Attribute-Indirection-Register--EL1-)) and the size
   of addresses ([TCR](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TCR-EL1--Translation-Control-Register--EL1-)) must not change while it is on.
3. Write MAIR, TCR, TTBR0 and TTBR1.
4. `tlbi vmalle1`, then switch translation on.
5. Jump to the kernel's address.

The code is `boot/uefi/aarch64/enter.S`.

<!-- both -->

## Common mistakes

| Mistake | What happens |
|---|---|
| The running code has no entry in the new tables | the next instruction cannot be read. Without functions for errors, the machine restarts without a word (lab 1, experiment 3) |
| An entry was changed, and the TLB still has the old one | it seems to work, and fails later or elsewhere |
| A physical address is used like a virtual one | an error at a low address, once the low addresses have no entries |
| AArch64: bit 10 is missing | the first use is an error, although the entry looks right |
| AArch64: bit 7 is missing | everybody can write there, and nothing reports it |
| AArch64: tables or code are still in the cache when another processor starts without one | it reads old memory. QEMU's simulation has no caches and does not show this |

## Sources

- x86-64: *Intel 64 and IA-32 Architectures Software Developer's Manual*, volume 3A,
  [section 5.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3280)
  (tables and bits) and
  [section 5.10](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3302)
  (TLB).
- AArch64: Arm, [*AArch64 memory management*](https://documentation-service.arm.com/static/68e680a2587fd957f5efd742),
  and the "Arm Architecture Reference Manual for A-profile", "VMSAv8-64 translation table
  format descriptors".
- The translations and the map of the kernel were read from running machines: x86-64 on
  28 December 2026 in QEMU 8.2.2, AArch64 on 29 December 2026 on a Cortex-X925.
- **Not tested:** the last line of the table of mistakes. We took such an instruction out
  on the Arm computer that we use, and everything worked all the same.
