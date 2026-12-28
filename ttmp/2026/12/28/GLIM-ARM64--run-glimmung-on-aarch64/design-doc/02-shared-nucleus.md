---
Title: Start the same nucleus on Arm
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Enter kernel_main and verify active Arm translations against ownership.
LastUpdated: 2026-12-28T15:45:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Start the same nucleus on Arm

Can the same C function on both machines refuse to give away a page of
its own stack? The finished exercise will call the real kernel_main after
turning off low translations. It must reject a boot record with one stack
page missing before a memory trial writes anything to a free frame.

1. Link a raw virt Image at the nucleus address. Build a physical boot
   record from the trusted virtual board. Install separate kernel and
   direct mappings and a guarded high stack. Turn off TTBR0 walks.
2. Check the active TTBR1 tree independently of the mapping routine.
   Bound the walk to known table pages, check permissions, addresses and
   coverage, then compare live pages with the shared allocator.
3. Run the common memory, leak and tidy trials. Use QMP to inspect the
   stopped high-address guest. Deliberately corrupt isolated mappings
   and reservations and require specific refusals.
4. Rework the nine companion chapters from the same run. Keep the first
   experiment's evidence separately for comparison.

This is still a one-CPU QEMU target. Firmware boot, a separate monitor
and hardware trials remain open.
