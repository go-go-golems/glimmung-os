---
Title: Who answers after the nucleus stops on Arm?
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Two linked images and a serial question after a deliberate crash.
LastUpdated: 2026-12-28T17:04:00-05:00
WhatFor: Prove that the observer can run outside a failed nucleus.
WhenToUse: When testing the second kernel on QEMU virt.
---

# Who answers after the nucleus stops on Arm?

A processor sharing the nucleus's page tables can lose access to its own
stack through a mistake in the nucleus. Give the observer a private
image, stack, translation root, exception path and log. Make an actual
store through the missing translation. Ask a fresh question afterwards.

1. Keep one nucleus Image for standalone and paired runs. In the paired
   case put a separately linked raw image in the last 2 MiB of guest RAM.
   Start it on CPU 1 via PSCI in the bootstrap. Give each kernel one CPU
   and a physical boot record. Leave every monitor page out of the
   nucleus's direct map and out of the free list. Check both properties.
2. Map the nucleus's first RAM block read-only and execute-never in the
   monitor. Generate the addresses to inspect from the nucleus ELF.
   Bound every table read to the nucleus table pool and validate the
   expected physical page of each object before copying it. Publish the
   terminal state only after the log, event and trap writes are complete.
3. Wait for the writer to finish, then let the observer take the UART.
   Have the host send a question over a private serial connection after
   the fault. Compare the answer with memory, both register sets and both
   translation trees via QMP. Confirm a private word survives the store.
4. Exercise the same path for a failed stack, a masked wait and the full
   memory trial. Preserve the standalone trials and update the handbook.

This is a first part of M2. Both kernels are privileged. The missing
mappings catch stray access under the installed tables. They cannot
constrain an EL1 kernel that deliberately replaces its own tables.
Freezing, replacement, physical devices and network control remain open.
