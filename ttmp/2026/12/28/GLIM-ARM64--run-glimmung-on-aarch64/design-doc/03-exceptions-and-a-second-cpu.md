---
Title: Keep the interrupted computation on Arm
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: From a saved exception frame to a reply from a second CPU.
LastUpdated: 2026-12-28T16:21:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Keep the interrupted computation on Arm

Can we identify the failed instruction when its stack is unusable? Can an
interrupt return to the same computation? Can a second CPU answer a first
one without sharing either stack? Demonstrate each on the QEMU virt board,
using the shared nucleus and the external Linux observer.

1. Install the full vector table with a dedicated exception stack per
   processor. Record the integer registers and exception state before
   entering C. Resume the known breakpoint only. Check a translation
   fault, two permission faults, an undefined instruction and the guard.
2. Discover GICv3 and the virtual timer in the device tree. Include
   the control pages in the map and ownership check. Arm a deadline,
   acknowledge and disable the source, and return from the IRQ. Prove
   it happens only when armed and interrupts are unmasked.
3. Start a second processor through PSCI. Give it a separate guarded
   stack, vectors and redistributor. Exchange software interrupts and
   publish evidence with release/acquire ordering. Waits must be bounded.
4. Stop the VM externally. Inspect both CPUs and compare the register
   snapshots and event order. Keep all existing success and refusal
   checks, then refresh the matching handbook chapters.

The experiment gives two processors to one nucleus. Running a second
independent kernel and recovering from a permanently masked processor
on hardware remain separate problems.

## Withhold the reply

Repeat the same launch and interrupt with CPU 1 keeping IRQs masked.
It must observe SGI 1 pending in its redistributor before waiting, so a
misrouted SGI cannot pass this experiment. Have CPU 0 keep listening for
a bounded interval. Expect no handler entries, no reply and no reuse of
CPU 1's memory. Check both register sets and the two untouched snapshots
externally. Let the reader compare these boots with the same tool that
shows the memory trials. A timeout alone must never count as success.
