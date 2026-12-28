---
Title: Glimmung OS roadmap and system design
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/02-glimmung-os-roadmap-and-implementation-guide.md
      Note: Parent design and roadmap for implementation tickets
ExternalSources: []
Summary: The educational operating system from UEFI to self-hosting, with JavaScript, headless HTTP development and Blink.
LastUpdated: 2026-12-27T20:38:32.16939449-05:00
WhatFor: Coordinate the seven implementation milestones and their child tickets.
WhenToUse: Start here to understand the design or select the next milestone.
---

# Glimmung OS roadmap and system design

Read the [roadmap and implementation guide](design-doc/02-glimmung-os-roadmap-and-implementation-guide.md)
first. Follow one service from a declaration to a remote call, through
replacement, and finally onto a Blink desktop. Sections 13 and 14 map the
source tree and the demonstrations that define each milestone.

The [seven roadmap tasks](tasks.md) remain open. Start with M1, the
first observable headless boot. Each implementation gets its own ticket.
[One request through Glimmung](design-doc/01-one-request-through-glimmung.md)
records the original investigation of the privileged boundary.

The revised guide starts with a JavaScript counter and introduces
devloop, the earlier laptop OS, before drawing conclusions from it.
The [first review](sources/first-reader.txt) and
[follow-up reading](sources/second-reader.txt) are independent
new-developer simulations by DeepSeek 4.1 Flash in Pi.

The current PDF is **Glimmung OS Roadmap and Implementation Guide
Second Edition** in `/ai/2026/12/27/GLIM-NUCLEUS` on reMarkable.
The original PDF and [unlisted Gist](https://gist.github.com/wesen/92f317e1d827a9bba4a8811dbeb7216f)
preserve the first edition.

## Repeat the experiments

Run from this directory. Supply a trusted F12 checkout to the Node script.
The third exercise executes code from that checkout in the host process.

```sh
python3 -I scripts/01-dependencies.py sources/edges.txt
python3 -I scripts/02-at-the-cut.py
node scripts/03-counter.mjs /path/to/2026-12-24--f12-os
```

- [Dependency graph](sources/dependencies.txt) shows which objects the old message code reaches.
- [Receiver loss](sources/at-the-cut.txt) shows where retry duplicates an effect.
- [Service experiment](sources/counter.txt) records the generated JS client, documentation, fragment, setting and startup checks.

[Diary](reference/01-diary.md) · [Changelog](changelog.md)
