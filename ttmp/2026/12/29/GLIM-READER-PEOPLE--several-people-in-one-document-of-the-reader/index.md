---
Title: Several people in one document of the reader
Ticket: GLIM-READER-PEOPLE
Status: complete
Topics:
    - reader
DocType: index
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://reader/here.py
      Note: who is here, in memory
    - Path: repo://reader/people.js
      Note: circles, pointers and selections
    - Path: repo://reader/store.py
      Note: people, whose message it is, who is asked
    - Path: repo://reader/test_browser.mjs
      Note: the test with two people
ExternalSources: []
Summary: ""
LastUpdated: 2026-12-29T13:08:41.994141701-05:00
WhatFor: ""
WhenToUse: ""
---

# Several people in one document of the reader

## Overview

Several people read one document in the reader at the same time. Each browser has a name and a
colour. One sees who is here, their pointer and their selection, and a comment can be for the other
people only, without asking Claude.

- [Design](design-doc/01-names-pointers-and-selections.md)
- [Diary](reference/01-diary.md)
- [DeepSeek's review of the design](sources/design-review.txt)

## Key Links

- **Related Files**: See frontmatter RelatedFiles field
- **External Sources**: See frontmatter ExternalSources field

## Status

Current status: **active**

## Topics

- reader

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
