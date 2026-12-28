---
Title: One nucleus on x86-64 and AArch64
Ticket: GLIM-TWO-ARCHES
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Pull request 1 reviewed, repaired and merged. The same nucleus and the same programs run on both processors, AArch64 in the simulator only.
LastUpdated: 2026-12-28T20:30:00-05:00
WhatFor: The second track beside the milestones, for AArch64.
WhenToUse: When something depends on the processor, or when somebody has an Arm computer.
---

# One nucleus on x86-64 and AArch64

Pull request 1 brought a first kernel for AArch64. It is merged, and what the review found is
repaired. Programs, messages, replacement, several processors and JavaScript run there from the same
source as on x86-64. So far only a simulator without caches has seen it.

- **[The guide](design-doc/01-one-nucleus-on-two-processors.md)** explains the system to somebody
  who is new, the review, the design and what is open. Begin here.
- [The agreement between both processors](../../../../../arch/README.md)
- [Programs on Arm](../../../../../handbook/aarch64/programs.md), a chapter to try out
- [The diary](reference/01-diary.md)
- Report 10: `reports/10-the-same-kernel-on-another-processor.md`
- [Tasks](tasks.md) · [Changelog](changelog.md)
- Before the merge: [GLIM-ARM64](../GLIM-ARM64--run-glimmung-on-aarch64/index.md)

## Evidence

| File in `sources/` | What it is |
|---|---|
| `review-*.txt` | DeepSeek 4.1 Flash on the pull request. Section 4 of the guide says what was right |
| `newcomer-*.txt` | the same model, reading the guide and the report as a newcomer |
| `arm-labs.txt` | 28 machines with the merged kernel |
| `arm-programs.txt` | programs on AArch64, with one and with four processors |
| `x86-tests.txt` | all tests on x86-64 |
