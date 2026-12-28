---
Title: Boot and recover the record of a crash
Ticket: GLIM-BOOT
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/02-glimmung-os-roadmap-and-implementation-guide.md
      Note: Sections 3 and 14 explain the boot record and the demonstration
ExternalSources: []
Summary: A loader and a tiny nucleus that survive a deliberate crash with a readable record.
LastUpdated: 2026-12-28T10:59:47.092606957-05:00
WhatFor: Fix the scope and order of milestone M1.
WhenToUse: Read before writing or reviewing boot code.
---

# Boot and recover the record of a crash

## What should work at the end?

We start the laptop with no display attached to our software. Our loader
starts our nucleus, the nucleus runs into a fault on purpose, and the
machine resets. On the next boot the loader prints which build crashed and
at which instruction. We look the address up in that build's symbols and
find the line we planted.

Everything runs in QEMU first, with a serial log on the workstation. The
laptop then boots the same files once from a microSD card.

## The pieces

```text
 boot/uefi/main.c      firmware starts this
      print the record of the last crash, if there is one
      read glimmung.cfg, nucleus.elf and the program bundle
      reserve memory for each of them, build first page tables
      get the final memory map, leave the firmware
            |
            v  boot record (boot/bootinfo.h)
 nucleus/main.c
      set every control register it relies on
      install fault handlers
      check the record, take free memory from the map
      calibrate the clock, log its arrival
      run the test selected in glimmung.cfg
```

### The boot record

Guide 02, section 3 lists its contents. Two fields matter for the next
milestone and belong in the first version: the processors this kernel may
start and the devices it must not touch. In M1 the record allows every
processor and keeps back no device.

### Control registers

The nucleus sets each bit it depends on and assumes nothing about the
state it was started in. There are two reasons. Devloop once relied on a
bit that QEMU's firmware sets and the laptop's does not
(`kernel/kmain.c:602–609`). And in M2 the nucleus starts on a different
processor, which the firmware has prepared differently.

### The crash record

A firmware variable named `GlimmungCrash` with a fixed layout. Keep it
below 512 bytes.

```text
 magic, version, checksum
 build ID (hash of nucleus.elf)     boot number
 vector, error code                 instruction address
 registers, fault address           clock reading
 the last 16 trace events
```

The fault handler fills in a structure that was reserved at the start. It
then switches to page tables that map the firmware's functions, stores the
variable and resets. Devloop does the same with its whole log
(`kernel/kmain.c:312–333`), and the laptop kept it
(`notes/hw-runs/2026-12-24-cycle11-driver.txt:293`). The loader erases the
record only after printing it and writing it to a file on the card.

If the machine hangs instead of faulting, nothing is saved. That is the
subject of GLIM-MONITOR.

## Steps

Each step is one commit that can be tried on its own.

1. **It starts.** `tools/build.sh` and `tools/qemu.sh`. The loader starts a
   nucleus that prints its build ID on the serial port and stops.
2. **It knows its memory.** The boot record and a list of free frames. The
   same C code runs as a test on the workstation, where a wrong map with
   one missing reservation must be caught.
3. **It notices a fault.** Handlers for all exceptions. A deliberate fault
   prints an address, and the build's symbols name the planted line.
4. **It remembers.** The record is stored, the machine resets and the
   loader prints it. `tools/qemu.sh` keeps the firmware variables between
   runs.
5. **It runs on the laptop.** The same files on a card.

For step 5 prepare the card with the partitions from GLIM-MONITOR, design
02. That design chooses the modern partition table (GPT). Devloop's card
used the older kind (MBR), so this start also shows whether the laptop's
firmware accepts GPT on a card. If it does not, use MBR.

## What to take from devloop

Read these before writing the new file. Write the new one from the
beginning, because each of them also serves later features.

| Devloop | What it shows |
|---|---|
| `loader.c:329–433` | leaving the firmware, with the retry when the memory map changed |
| `boot.h` | a boot record and a kernel address layout |
| `kernel/start.S:1–20` | the first instructions |
| `kernel/kmain.c:567–630` | the order of the first steps |
| `build.sh:70–78,106–108` | compiler and linker options for both files |
| `run.sh` | QEMU with UEFI firmware and a USB card reader |

## Left for later

User programs, interrupts other than the timer's, more processors, every
device driver and the screen.
