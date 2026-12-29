---
Title: Start on AArch64 by UEFI, and report a crash after the restart
Ticket: GLIM-ARM-UEFI
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "The firmware of an Arm computer starts our loader, and that one the nucleus. A crash is reported after the restart. Runs in QEMU, and with KVM on a real processor."
LastUpdated: 2026-12-28T19:48:25.689973571-05:00
WhatFor: ""
WhenToUse: ""
---

# Start on AArch64 by UEFI, and report a crash after the restart

The firmware of an Arm computer starts our loader, and that one the nucleus. A crash is reported after the restart. Runs in QEMU, and with KVM on a real processor.

- [The design](design-doc/01-start-on-aarch64-by-uefi.md)
- [Its review](sources/design-review.txt) by DeepSeek. What was right is in the design now
- [The diary](reference/01-diary.md)
- [Tasks](tasks.md) · [Changelog](changelog.md)
