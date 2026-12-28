---
Title: Run Glimmung on AArch64
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: A second architecture for the bootstrap and debugging labs.
LastUpdated: 2026-12-28T17:19:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Run Glimmung on AArch64

**This was pull request 1. It is merged.** The work goes on in
[GLIM-TWO-ARCHES](../GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/index.md). The
designs, diary and logs here describe the branch as it was: its files have moved since,
and its numbers are those of an older kernel.

Can a Linux workstation explain a stopped Glimmung guest on Arm? Begin
with one simulated CPU and the event records we already know how to read.
Now follow a failed store to its source line and ask an independent
Arm monitor for the evidence after a nucleus crash. The [design](design-doc/01-first-guest.md) defines the first check. Keep
the [roadmap](../../27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/index.md)
and the order of its milestones. This is a second way to study M1 and M2.

- [Tasks](tasks.md)
- [Changelog](changelog.md)
- [Diary](reference/01-diary.md)
- [Arm handbook](../../../../../handbook/aarch64/README.md)
- [Porting guide](../../../../../handbook/aarch64/porting.md)
- [Shared nucleus and TTBR1](design-doc/02-shared-nucleus.md)
- [First shared nucleus, fifteen boots](sources/nucleus-tcg.txt)
- [Earlier checks](sources/nucleus-tests.txt)
- [Exception and second CPU design](design-doc/03-exceptions-and-a-second-cpu.md)
- [24 boots including timer, smp and masked](sources/irq-tcg.txt)
- [24 offline checks](sources/irq-tests.txt)
- [x86 link, hosted memory and event tests](sources/irq-x86.txt)
- [Two-kernel design](design-doc/04-an-independent-arm-monitor.md)
- [28 boots including the four paired trials](sources/monitor-tcg.txt)
- [31 offline checks](sources/monitor-tests.txt)
- [Mismatched build control](sources/monitor-mismatch.txt)
- [x86 checks with the shared neighbour trial](sources/monitor-x86.txt)
