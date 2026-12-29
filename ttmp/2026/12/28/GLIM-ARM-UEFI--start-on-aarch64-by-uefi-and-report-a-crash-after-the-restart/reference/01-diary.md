---
Title: Diary
Ticket: GLIM-ARM-UEFI
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: How the loader got its Arm half, from the design to a crash that is reported after the restart.
LastUpdated: 2026-12-28T19:48:26.013852626-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

Start the Arm nucleus as a real computer does: firmware, our loader from a disk, all of the memory, and a report of a crash after the restart.

## Step 1: The design, and what its reviewer could not know

Two tickets came out of the wish for "all the arm stuff": this one for the start, GLIM-ARM-DEVICES for everything that needs a device. I had begun to divide the loader before the order for a design came, and kept that change aside until the review was read.

### Prompt Context
**User prompt (verbatim):** "build all the arm stuff you can, we're still waiting on the f12." and then "Create tickets + design doc (+ review), then implement (diary + commit), then vaullt report (+review)"
**Assistant interpretation:** Close the gaps of AArch64 in the order start, network, storage; each with a ticket, a reviewed design, a diary and commits, and one report at the end.
**Inferred user intent:** Use the time until the laptop has been tried.
**Commit (code):** the one that adds this step

### What I did
- `design-doc/01-start-on-aarch64-by-uefi.md`; DeepSeek looked for mistakes (`sources/design-review.txt`).

### Why
- The start comes first, because PCI and the IOMMU are described by tables that only the firmware has.

### What worked
- N/A

### What didn't work
- The review took ten minutes. I wrote the code meanwhile and committed nothing before I had read it.

### What I learned
- Three of its seven "certain" mistakes had one cause: the name `firmware_tables`. They are tables that we build *for* the firmware, and the reviewer took them for those *of* the firmware. The design says so now.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- N/A

### What should be done in the future
- N/A

### Code review instructions
- `sources/design-review.txt` beside the design.

### Technical details
- N/A

## Step 2: It starts

The loader found the processors and the GIC in the ACPI tables, and the nucleus ran `trial=memory` with 1,016 MiB at the first attempt that reached the firmware. So did four processors, programs, and the crash. The same file ran on n16 under KVM.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Steps 1 to 6 of the design.
**Inferred user intent:** (see Step 1)
**Commit (code):** the one that adds this step

### What I did
- `boot/uefi/main.c` has what both processors share, `x86_64.c` and `aarch64.c` the rest. `boot/image.c` speaks of rights and not of bits.
- `boot/uefi/aarch64/`: `enter.S` (from the firmware's tables to ours), `start.S`, `launch.c`.
- `arch/kernel.ld` and `nucleus/memory/agree.c` serve both processors.
- `UEFI=1 tools/aarch64/qemu.sh`, and the tests `arm_uefi`, `arm_crash`, `arm_repeat`.

### Why
- The objects of the nucleus are the same for the `Image` of the labs and for `nucleus.elf`. Only the first instructions and the check of the tables differ.

### What worked
- `faults.c` stored the crash without a change. Only `processor_for_firmware()` was new.

### What didn't work
- `lld-link: error: undefined symbol: stop_here`: on AArch64 this is a function of the kernel, and the loader needed its own.
- `device requires 67108864 bytes, block backend provides 540672 bytes`: the folder `u1` had the firmware variables of an old run on x86-64. The file is called `arm-variables.fd` now.

### What I learned
- N/A

### What was tricky to build
- `SYSTEM_CONTROL` forbids to run what can be written. The loader and the firmware lie on such pages. There is a looser value for these two moments.

### What warrants a second pair of eyes
- `enter.S`, and what `machine_enter()` cleans from the caches. Neither QEMU nor KVM on n16 shows a mistake there.

### What should be done in the future
- A start at EL2, which some computers do. The loader refuses it with a clear line.

### Code review instructions
- `SHORT=1 tools/careful.sh tests/run.sh arm_uefi arm_crash arm_repeat` (a minute and a half).

### Technical details
- n16, KVM: `memory`, `null` with 4 processors, `null repeat=yes`, `replace` with 4 processors, `js`: all good.
