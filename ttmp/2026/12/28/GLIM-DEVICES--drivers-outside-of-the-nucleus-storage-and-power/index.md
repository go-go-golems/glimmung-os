---
Title: Drivers outside of the nucleus, storage and power
Ticket: GLIM-DEVICES
Status: active
Topics:
    - kernel
DocType: index
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "Several processors, a USB driver as a program behind an IOMMU, and a store on the card. Runs in the simulator."
LastUpdated: 2026-12-28T15:18:38.48937004-05:00
WhatFor: ""
WhenToUse: ""
---

# Drivers outside of the nucleus, storage and power

## Overview

The part of milestone M5 that a simulated computer can show. It runs: several
processors, a USB driver that is a program behind an IOMMU, and settings and installed
services that survive a loss of power. The laptop and all of its other hardware are open.

- [The guide](design-doc/01-drivers-storage-and-several-processors-a-guide.md), with a
  last section about what turned out differently
- [The diary](reference/01-diary.md)
- Report 08: `reports/08-a-driver-that-may-die-and-settings-that-may-not.md`
- Report 09: `reports/09-an-interrupt-is-a-write-to-memory.md`

## Key Links

- **Related Files**: See frontmatter RelatedFiles field
- **External Sources**: See frontmatter ExternalSources field

## Status

Current status: **active**

## Topics

- kernel

## Tasks

See [tasks.md](./tasks.md) for the current task list.

## Changelog

See [changelog.md](./changelog.md) for recent changes and decisions.

## Structure

- design/ - Architecture and design documents
- reference/ - Prompt packs, API contracts, context summaries
- playbooks/ - Command sequences and test procedures
- scripts/ - Temporary code and tooling
- various/ - Working notes and research
- archive/ - Deprecated or reference-only artifacts
