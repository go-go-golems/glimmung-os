---
Title: Start on AArch64 by UEFI
Ticket: GLIM-ARM-UEFI
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: A second half for the loader, so that the Arm nucleus starts from a card, uses all memory, and reports a crash after the restart.
LastUpdated: 2026-12-28T21:00:00-05:00
WhatFor: Know what is built, in which steps, and why.
WhenToUse: Before and while implementing the ticket.
---

# Start on AArch64 by UEFI

## What will work at the end

```sh
python3 tools/aarch64/build.py
UEFI=1 tools/aarch64/qemu.sh trial=null
```

The simulated Arm computer starts its own firmware. The firmware starts our loader from a disk, and
the loader starts the nucleus. The nucleus writes to address 0x10 on purpose, stores a report and
restarts the machine. The next start prints the report:

```text
loader: the run before this one crashed
loader: page fault at ffffffff8000....: writing to 10, where nothing is mapped
```

Today the Arm nucleus is started by the simulator itself, on a board with exactly 256 MiB whose
layout is partly written into our source. It has nowhere to keep a report. No real computer starts
in this way.

## Words

| Word | Meaning |
|---|---|
| UEFI | the firmware of PCs and of many Arm computers. It loads a file from a disk and offers it functions, for example "write this text" or "keep this variable" |
| ACPI | tables that the firmware leaves in memory. They say what the computer consists of |
| boot record | `struct boot_info`: all that the loader tells the nucleus |
| EL1, EL2 | levels of an Arm processor. Kernels run at EL1. EL2 is for something below the kernel, a hypervisor |
| GIC | Arm's interrupt controller |
| PSCI | the interface for starting processors and restarting the machine |
| `firmware_tables` | page tables that **our loader** builds, in our format, *for* moments in which the firmware's functions or our own low code run. They map identically. They are not the firmware's own tables, which we never use again |
| `trial=null` | a setting. The nucleus writes to address 0x10 on purpose |
| identity mapping | page tables that show each address of memory at the same number |

## What is there, and what is missing

The loader for x86-64 (`boot/uefi/main.c`) reads files, counts starts, prints the report of the last
crash, builds the first page tables with `boot/image.c` and jumps. Of its 330 lines, about 30 depend
on the processor. The rest speaks UEFI, which is the same on both.

| Task | x86-64 | AArch64 needs |
|---|---|---|
| Read files, print, keep variables | done | the same code |
| Find processors | ACPI table `APIC`, local APIC numbers | the same table, other entries: affinity numbers of 40 bits |
| Find the GIC and the timer | always at the same place | `APIC` and `GTDT` |
| Restart, start processors | reset by a fault; INIT | PSCI; `FACP` says by which instruction |
| Serial port | 0x3f8 | `SPCR` |
| Page tables | `boot/image.c` | the same code, with entries from `arch/paging.h` |
| Change to our tables | one write to CR3 | see below |
| Store the crash | call the firmware with its own mapping | the same, with a mapping for the registers it uses |

## Design

### 1. One loader, two files for the processor

`boot/uefi/main.c` stays. `boot/uefi/x86_64.c` and `boot/uefi/aarch64.c` each have three functions,
declared in `boot/uefi/machine.h`:

```c
void machine_describe(struct boot_info *draft);   /* processors, devices, serial port */
void machine_reserve(struct boot_info *draft);    /* memory at a special place, or nothing */
_Noreturn void machine_enter(const struct boot_info *boot, u64 record, u64 entry,
                             u64 from, u64 to);   /* the firmware is gone: jump */
```

### 2. The boot record gets the board

The nucleus has `struct board` (`arch/aarch64/board.h`) with the addresses of the GIC, the number of
the timer's interrupt and the affinities. So far the start without firmware fills it from a device
tree. Now the loader can fill it from ACPI as well. It travels as a block that only AArch64 looks
into (`board`, `board_bytes`). A second new field, `registers`, lists up to four ranges of device
registers that the first page tables must show, because the nucleus needs a serial port and a GIC
before it can map anything by itself.

### 3. The change of page tables

When the firmware lets go, *its own* page tables are in use, and our code runs with them. Our tables have
another meaning for some of their bits (the list `MAIR_EL1`), and another size of addresses. Changing
all of that while it is in use is not allowed by the architecture. So the loader does it like Linux:

```text
 machine_enter:
   for all memory that we have written, and for this code: clean the caches to memory
   mask all interrupts
   put all five values that are needed into registers
   page tables and caches off                      SCTLR_EL1: M = 0, C = 0
     (from here on: physical addresses, no caches. The code goes on at the
      same address, because UEFI maps memory identically.)
   TTBR0 = boot->firmware_tables   identity, so that this code stays visible
   TTBR1 = boot->tables            the kernel
   MAIR, TCR = ours
   forget all translations and all instructions in caches; barriers
   page tables and caches on
   jump to the nucleus at 0xffffffff8…, x0 = record
 nucleus, start.S:
   low addresses off: TTBR0 = 0. From here on address 0x10 is not mapped.
```

The instructions between "off" and "on" use no stack and no memory.

### 4. Two ELF files from one source

The start without firmware stays. The labs need it, it takes 50 ms, and the tests damage its page
tables on purpose. It is linked as a raw `Image` at a fixed address. For UEFI the same objects are linked as
`nucleus.elf`, with `arch/kernel.ld`, which both processors use. Two things differ:

| | `Image` | `nucleus.elf` |
|---|---|---|
| First instructions | `boot/virt/entry.S` | `boot/uefi/aarch64/start.S`: stack, traps, then `kernel_main` |
| Check of the page tables | `nucleus/aarch64/walk.c` | `nucleus/memory/agree.c`, the one of x86-64 |
| Another processor starts at | a fixed physical address | the image's address, which the boot record has |

### 5. Another processor

PSCI starts it at a physical address without page tables. It gets the address of one record of
56 bytes in x0: both roots, the translation control value, stack, function, its number, and a word that it sets
when it has read the others. `MAIR` is a constant in the code. The first
processor cleans this record from its cache to memory, because the new one reads it with its caches off.

### 6. Storing a crash

`lib/kernel/faults.c` already does it: change to `firmware_tables`, call the firmware's
`set_variable()`, restart. Two things are needed on AArch64:

- The firmware's functions use registers, for example those of the flash memory. The map marks such
  ranges (type 11, with the bit "runtime"). `boot/image.c` maps them in `firmware_tables`, as devices. The firmware's
  code and data are memory, which is mapped there already.
- Our processor setting forbids running a page that can be written. The firmware's code lies on such
  pages. `processor_for_firmware()` switches that rule off. Only the restart comes afterwards.

### 7. EL2

Some computers start UEFI at EL2. If the loader finds itself there, it has two ways: go down to EL1,
or let the kernel run at EL2 with the "virtualization host extensions" (VHE), where the names of the
EL1 registers mean those of EL2. After going down, the firmware's functions could not be called any
more, so a crash could not be stored. **Decision: EL2 is refused with a clear message in this
ticket.** QEMU and KVM start at EL1. A first start on a real computer will need it, and gets its own
step then.

## Steps

| # | Afterwards | Test |
|---|---|---|
| 1 | the loader is divided, x86-64 as before | all x86-64 tests |
| 2 | the loader starts on Arm, prints ACPI facts, and stops | by eye |
| 3 | `nucleus.elf` runs `trial=memory` with 1 GiB, and `demo=trouble` | `arm_uefi` |
| 4 | four processors | `arm_uefi_many` |
| 5 | a crash is reported after the restart, and repeated crashes stop the machine | `arm_crash` |
| 6 | the same under KVM on n16 | by hand |

## Decisions

- **ACPI and not the device tree.** QEMU's firmware offers both. Arm computers with UEFI have ACPI, and
  the loader reads it already.
- **At most four processors** stay the limit. Each has 16 KiB of stacks in the kernel's file. More are ignored
  with a line in the log.
- **Physical addresses up to 48 bits.** The nucleus sets the size that the processor reports. So far it was
  fixed to 32 bits.

## Risks

- The firmware's own page tables may forbid to run our loader's jump code. It is part of the loader's `.text`,
  which the firmware has mapped for running.
- The redistributors of the GIC can lie in several ranges. We read the first. A processor that is not in it does not start.
- Everything about caches: neither the emulator nor KVM on n16 shows a mistake there.
