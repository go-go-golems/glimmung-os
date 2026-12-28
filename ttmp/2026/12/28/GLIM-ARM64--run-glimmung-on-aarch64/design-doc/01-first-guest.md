---
Title: A guest that can explain a hang
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: One disposable Arm VM and one independent observer.
LastUpdated: 2026-12-28T15:45:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# A guest that can explain a hang

Can we tell which instruction stopped even when the guest can no longer
answer? At the end Linux will start a freestanding AArch64 guest in QEMU,
stop it with its interrupts masked and verify its last complete events.

1. Give QEMU an Arm64 Image. Begin at EL1, find the UART in the device tree
   and put the event ring in cacheable shareable RAM. Check the normal
   path through a deliberate BRK and a PSCI shutdown.
2. Run the same allocator, event writer and log as the F12. Reserve a small
   known pool. Return a frame twice and check the second refusal. Use the
   existing leak and tidy trials to compare two independent runs.
3. Pause the guest from outside and compare registers, RAM and serial
   output. Check event numbers and their meaning independently. A guest
   with broken interrupt delivery cannot be its own only debugger.
4. Follow the main handbook chapter by chapter. Say which outcomes require
   more code, especially the loader, persistence and independent monitor.

Keep the existing x86 commands as the default. The first lab runs on
QEMU virt. Linux keeps all physical devices. A VM result alone cannot tell
us whether the physical firmware will start a kernel or expose a console.
