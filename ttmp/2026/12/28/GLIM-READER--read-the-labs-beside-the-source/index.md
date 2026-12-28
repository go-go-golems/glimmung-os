---
Title: Read the labs beside the source
Ticket: GLIM-READER
Status: active
Topics:
    - reader
DocType: index
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://reader/check.sh
      Note: all tests
    - Path: repo://monitor/page/colors.css
      Note: the colours, shared with the monitor's page
    - Path: repo://reader/names.py
      Note: what a name means, from clang
    - Path: repo://reader/server.py
      Note: the addresses and what each one answers
    - Path: repo://reader/text.js
      Note: text to HTML, and links from words
ExternalSources: []
Summary: The local site at 127.0.0.1:8767 that shows labs beside their source, with names from clang, tickets, diaries, comments and notes.
LastUpdated: 2026-12-28T11:16:05.256308833-05:00
WhatFor: Find how the reading site works and why.
WhenToUse: Before changing reader/ or the form of the labs.
---

# Read the labs beside the source

A reader of the labs needs the text and the program at the same time. This
site shows them side by side at <http://127.0.0.1:8767/>, and a name in either
one leads to the other.

```sh
python3 reader/server.py                     # in tmux: glimmung-reader
SHORT=1 tools/careful.sh reader/check.sh     # its tests
```

- [Design](design-doc/01-labs-source-and-diaries-on-one-local-page.md), with
  the rules for links in a lab
- [Diary](reference/01-diary.md)
- [Tasks](tasks.md)
- [Changelog](changelog.md)
