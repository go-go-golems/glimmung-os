---
Title: Diary
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Arm guest experiments, observed errors, decisions and retests.
LastUpdated: 2026-12-28T15:45:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Diary

## 28 December 2026 · Why start outside the guest?

The first question was how much can run while Linux still owns the
physical computer. I read the roadmap, the nine main labs and the build,
startup, memory and monitor paths at `143948a91`. The version 4 handoff
carries an x86 port and APIC numbers. The image check assumes machine 62.
Even the two byte-copy routines use x86 instructions. I chose a raw Image
for the first test. EFI and a real boot record come later.

## The first fault arrived before the first character

A prototype built with Clang 19 stopped without output. QEMU's
`-d int,guest_errors` reported a data abort at EL1. In that earlier build
ESR was `0x96000021`, FAR `0x48000174` and ELR `0x40081c40`. Disassembly
of `pair` showed `ldr x8, [x0]`. I had expected two cell loads. The
compiler combined them into one unaligned 64-bit access. Strict alignment
fixed it. I kept `-mstrict-align` for the early translation unit as well
as the rest of this tiny program.

The next trace reported `PL011 data written to disabled UART` even though
QEMU had printed the characters. I enabled the UART and transmitter
explicitly. The next normal run showed the intended breakpoint,
exception return and PSCI call.

## The observer

The first QMP socket reported `Failed to create Unix socket: Operation
not permitted` in the isolated test environment. QEMU is already a child
of the observer. Two private pipes suffice. When QMP stops the VM, save
its PC and PSTATE, a short ring prefix, and exactly as much log as the
UART printed. DWARF diagnostics in the mixed assembly and C build led to
using DWARF 4 line tables for C and no debug lines for the entry assembly.
`addr2line` then located the three instructions of the wait loop.

## Moving the experiment into the tree

An early standalone build adapted staged source copies. The reviewed
tree compiles the shared C files directly. I moved the memory balance
trials into `nucleus/memory/balance.c`. The first comparison timed out
with `FAILED: waiting for guest marker`. The log contained a literal
backslash and n. Fixing the newline in the test protocol let all four
runs finish.

I used the x86 flags and the shared and nucleus object lists from
`tools/build.sh` to compile and link the F12 nucleus. The ELF contained
`kernel_main`, `frames_agree` and both balance trials. I did not run the
x86 KVM suite. The Arm evidence came from one QEMU 10.0.13 TCG vCPU on
a separate x86-64 Linux worker, one VM at a time at low priority.
Clang and LLD were 19.1.7 and binutils was 2.44.

## Evidence and limits

- [Four boots](../sources/qemu-tcg.txt) and [ten checks](../sources/tests.txt).
  Guest Image SHA-256 was
  `e18cbbc25440ca3b29be21030a7467dec84985df4da6f212840598e32e410dcc`.
- The stalled PC was `0x400816c0`. The independently read PSTATE had the
  masks set. The host replayed 206 and 207 events for the two trials.
  Only allocation 41 remained in the first run.
- I ran the shell examples from the nine companion chapters. The device
  tree contained 32 transport strings with no NIC attached. The tidy
  return of `0x40103000` was event 148.
- The ACPI tests use constructed bytes. There is no physical-machine dump
  in this ticket. Forced KVM was rejected on this x86 host as intended.
  Native boot, real Arm KVM and guest firmware persistence remain open.
