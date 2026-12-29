---
Title: Diary
Ticket: GLIM-ARM-MONITOR
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://arch/hold.h
      Note: the signal
    - Path: repo://lib/kernel/stop.c
      Note: hold, leave, and the lost signal
    - Path: repo://monitor/aarch64/others.c
      Note: take processors away and start a kernel
ExternalSources: []
Summary: How the full monitor came to AArch64, which has no message that stops a processor.
LastUpdated: 2026-12-28T21:46:30.312832175-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

The monitor of x86-64 on AArch64: hold the nucleus, look at it, and replace it without a restart of
the machine.

## Step 1: A signal, a design, and its reader

On x86-64 two messages do everything: NMI holds a processor, INIT takes it away. AArch64 has neither.
Before writing a design I tried whether an FIQ arrives while the nucleus has its interrupts off. It
does, under KVM and simulated, and the design is built on that.

### Prompt Context

**User prompt (verbatim):** "do it", as the answer to: "The next Arm step is teaching the monitor to
stop and replace the nucleus, again starting with a ticket and a reviewed design."

**Assistant interpretation:** Ticket, design with review, implementation with diary and commits, report
with review.

**Inferred user intent:** AArch64 without gaps while the first run on the laptop waits.

### What I did

- A trial that sends itself an SGI of group 0 with bit I set: "with interrupts off, seen 1 id 9" on both.
- The design, and its review by DeepSeek (`sources/design-review.txt`).

### Why

- The full monitor and not a larger small one: the loader, the USB driver and the network are there
  since GLIM-ARM-UEFI and GLIM-ARM-DEVICES.

### What worked

- Right in the review: wait until the ITS is quiet; acknowledge the signal before leaving; holding stops
  processors and not devices; a whole table of traps does not prove that a processor hears.

### What didn't work

- Wrong in the review: that `GICR_CTLR.CES` is a command. It is a bit to read, and both of ours have it.

### What I learned

- WFI ends for an interrupt that waits, even if its kind is switched off. So a nucleus that has crashed
  can be told to leave.

### What was tricky to build

- N/A

### What warrants a second pair of eyes

- `GICD_CTLR.DS`: on a computer whose firmware keeps group 0, the monitor starts no nucleus. No such
  computer was tried.

### What should be done in the future

- Priorities instead of bit I in `interrupts_off()`, when such a computer is there.

### Code review instructions

- The design, section "The problem".

### Technical details

- PSCI: `CPU_OFF` 0x84000002, `AFFINITY_INFO` 0xc4000004, `CPU_ON` 0xc4000003.

## Step 2: It runs, holds and replaces

The monitor started a nucleus on its first try, on the real processor. Hold and replace worked on the
first try, too. The six places in the monitor that named registers of x86-64 are behind
`monitor/others.h` or functions of `arch/traps.h` now.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Steps 1 to 5 of the design.

**Inferred user intent:** See Step 1.

**Commit (code):** 5749469 — "Hold and replace the nucleus on AArch64, with the monitor of x86-64"

### What I did

- `arch/hold.h`, a third value of `the_stop.wanted`, FIQs in `traps.S` and `traps.c`.
- `monitor/x86_64/others.c`, `monitor/aarch64/others.c`, `guard.S` for both.
- `launch_start` can lead a processor into another kernel.
- The small monitor of the labs moved to `monitor/observer`.

### Why

- One monitor means that its tests can serve both processors.

### What worked

- `glim freeze` with `trial=hang`: "stands at … (trial_hang + 40)".

### What didn't work

- A search and replace for the new folder also changed three files of GLIM-TWO-ARCHES. The paths came
  without `./`, so my exclusion did not match. Restored from git at once.
- `$x.0` as the name of a function: compilers for AArch64 put such marks among the names. `symbols.c`
  leaves them out.
- The four labs with the small monitor failed. It knows nothing about the machine, and my code used
  address 0 for the GIC.

### What I learned

- Look at the list of files before a replacement in many of them.

### What was tricky to build

- An FIQ between "registers are loaded" and ERET would change the address to return to. So it is off for
  these 20 instructions, and in the traps of the nucleus itself.

### What warrants a second pair of eyes

- `program_goes_on` in `traps.S`, `stop_here` in `processor.c`, `others_stop` in `monitor/aarch64/others.c`.

### What should be done in the future

- N/A

### Code review instructions

- `tools/aarch64/far.sh n16 arm_hang arm_restart arm_deaf arm_hold_two`

### Technical details

- Order for a processor: 64 bytes, `arch/aarch64/launch.h`.

## Step 3: The tests of x86-64, and four mistakes in old code

24 tests of the monitor run on AArch64 with the same text (`on_arm` in `tests/run.sh`). They and a test
that replaces running nuclei at random moments found mistakes that had been there before.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Steps 6 and 7.

**Inferred user intent:** See Step 1.

**Commit (code):** 33a3203, fa952cb, 5749469

### What I did

- `scripts/02-many-replacements.py`: hold, continue and replace at random moments.

### Why

- A replacement that works once says little about the moment in which it comes.

### What worked

- Real processor: 2,238 replacements and 3,269 holds without a failure, 13 ms at most.
- Simulated, after the repair below: 2,401 replacements in the last four runs, none refused. 2 of 3,651
  holds were answered after more than 10 ms.

### What didn't work

- **A lost signal.** Simulated, a replacement was sometimes refused: "does not let go". A second order
  always worked. A processor that has just begun clears old signals, and ours with them. Now it looks at
  `the_stop` when it is ready. x86-64 has the same repair: there a processor that begins while the others
  are held was not held.
- **A card that filled up.** Up to 20,000 events were added with each save and 5,000 taken away. x86-64
  never brought so many.
- **"For ever" that was a date.** `clock_ticks()` recognised it by an overflow, which a counter with 62.5
  MHz does not have.
- `arm_full` compared two runs of which one was not over. With the memory of x86-64 it passes 8 of 8
  times. On the simulated processor it still fails for this reason.

### What I learned

- "Refused, and the second time it works" is a lost message and not a slow one. Waiting longer would have
  hidden it.

### What was tricky to build

- `stop_ready` and `nucleus_freeze` each write a word and read the other one's. Both need a barrier in
  between.

### What warrants a second pair of eyes

- `stop_ready` in `lib/kernel/stop.c`.

### What should be done in the future

- N/A

### Code review instructions

- `python3 …/02-many-replacements.py NAME 50` in the folder on n16.

### Technical details

- Real: 37 tests `arm_*` on n16, and `arm_page` here (29 checks). Simulated: 36 there. x86-64: 68 on `uu`,
  and `page` here.

## Step 4: The report

Report 12, read by DeepSeek without other knowledge (`sources/report-review.txt`).

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** One report for the vault, reviewed, with a copy in `reports/`.

**Inferred user intent:** See Step 1.

### Evidence and commits

- The reader's experiment was done here: with `msr daifset, #3`, `freeze` says "does not answer" and
  `start` "does not let go".

### Noteworthy decisions or failures

- From the review: what is written and what was tried for a firmware that keeps group 0; the steps in
  which bit F is set; what exactly is switched off in the interrupt controller.
- Corrected against the records: "for ever" became 584 years, and the loading of registers takes about
  25 instructions, not 20.

### Remaining requirements and next action

- None in this ticket.
