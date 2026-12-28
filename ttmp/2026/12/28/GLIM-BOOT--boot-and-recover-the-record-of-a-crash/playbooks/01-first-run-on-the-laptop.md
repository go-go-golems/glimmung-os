---
Title: First run on the laptop
Ticket: GLIM-BOOT
Status: active
Topics:
    - kernel
DocType: playbook
Intent: short-term
Owners: []
RelatedFiles:
    - Path: repo://tools/make-card
      Note: Writes the card, with trial=null on it
ExternalSources: []
Summary: One start from a card. The nucleus crashes on purpose, and the card holds the report afterwards.
LastUpdated: 2026-12-28T19:00:00-05:00
WhatFor: Close milestone 1 on the hardware.
WhenToUse: When the laptop and a card of 10 GB or more are free.
---

# First run on the laptop

At the end, `crashes.txt` on the card names the build and the instruction of a crash that happened on
the laptop. No sleep test, and nothing is written to the laptop's own disk. The loader and nucleus
write small variables into the firmware's memory (a count of starts, and the crash until it is read).

What needs a person:

1. Put a card of 10 GB or more, **whose contents may be lost**, into this computer. `lsblk` says its name.
   Then `tools/make-card --check /dev/sdX`, and `sudo tools/make-card /dev/sdX trial=null`.
2. Put it into the laptop, and start from it with the firmware's boot menu. Secure Boot has to be off,
   because our loader is not signed.
3. Watch or film the screen. Expected: "loader: Glimmung OS", a restart by itself, then the report "the
   run before this one crashed". After that nothing changes any more: the nucleus has no screen.
   If the laptop starts its own system after the restart, choose the card once more.
4. Wait half a minute, switch it off, and bring the card back.
5. `crashes.txt` is on the card's first partition. It goes to `sources/`, also after a failure.

## What the result says

| On the screen and the card | Meaning |
|---|---|
| The card is not in the boot menu | the firmware does not start from GPT on this card, or Secure Boot is on |
| "Glimmung OS", then no restart | the nucleus did not get to its trial, or the firmware did not take the record. Photograph the last line |
| A restart, but no report | the machine restarted without a record: a fault before `kernel_start`, or the variable was not kept |
| "page fault … writing to 10" | as expected. `tools/where` has to name the line with "planted: null" |

Seen so far: the same image in QEMU with four processors, on 28 December 2026.
