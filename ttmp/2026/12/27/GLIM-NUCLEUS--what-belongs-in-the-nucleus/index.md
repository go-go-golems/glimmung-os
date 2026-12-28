---
Title: What belongs in the nucleus
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "Review the proposed educational nucleus before implementation."
LastUpdated: 2026-12-27T20:16:15.592955162-05:00
WhatFor: ""
WhenToUse: ""
---

# What belongs in the nucleus

[One request through Glimmung](design-doc/01-one-request-through-glimmung.md)
is the design for review. The decision is whether to start with a single
CPU, isolated programs, deadline-based waits and a replaceable counter
supervised in user mode. Implementation awaits confirmation.

## Repeat the experiments

From this directory, run the following with Python 3.

```sh
python3 -I scripts/01-dependencies.py sources/edges.txt
python3 -I scripts/02-at-the-cut.py
```

The [dependency results](sources/dependencies.txt) include the objects
excluded during extraction. The [interruption results](sources/at-the-cut.txt)
show when retry duplicates an effect. The [diary](reference/01-diary.md)
records sources, commands and limits.

[Tasks](tasks.md) · [Changelog](changelog.md)
