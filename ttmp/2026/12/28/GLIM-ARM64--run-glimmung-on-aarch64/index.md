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
LastUpdated: 2026-12-28T16:39:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Run Glimmung on AArch64

Can a Linux workstation explain a stopped Glimmung guest on Arm? Begin
with one simulated CPU and the event records we already know how to read.
Now follow a failed store to its source line and an interrupt from one
processor to the other. The [design](design-doc/01-first-guest.md) defines the first check. Keep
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
