---
Title: Watch and restart the nucleus from another computer
Ticket: GLIM-MONITOR
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Milestone M2. A development kernel that watches, stops and restarts the nucleus.
LastUpdated: 2026-12-28T10:59:47.004614612-05:00
WhatFor: ""
WhenToUse: ""
---

# Watch and restart the nucleus from another computer

Milestone M2 of the [roadmap](../../27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/index.md).
At the end another computer can find out where a stopped nucleus stands,
start a corrected one without a reboot, and compare the runs in SQL.

- [Design of the monitor](design-doc/01-a-second-kernel-that-watches-the-first.md)
- [Keeping debug history on the card](design-doc/02-keeping-debug-history-on-the-card.md)
- [A history of every run, in SQLite](design-doc/03-a-history-of-every-run-in-sqlite.md), a guide for a newcomer
- [Diary](reference/01-diary.md) · [Tasks](tasks.md) · [Changelog](changelog.md)

Steps 1 to 6 run in QEMU. Step 7, the laptop, is open. It needs the F12 and a
card of at least 16 GB.
