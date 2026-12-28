---
Title: Diary
Ticket: GLIM-MONITOR
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: How the monitor was built beside the nucleus in QEMU, with every wrong turn.
LastUpdated: 2026-12-28T11:57:03.21661643-05:00
WhatFor: Reconstruct why the monitor is as it is.
WhenToUse: Before changing the monitor or the way in which it starts the nucleus.
---

# Diary

## Goal

Build milestone M2 in QEMU: a second kernel on the first processor that holds, inspects and replaces the nucleus, over the network
and without restarting the machine. The laptop is busy, so step 7 waits. The prompts that started this work are in the diary of
GLIM-BOOT, Step 1.

## Step 1: The monitor starts the nucleus on another processor

With `monitor=on` two kernels run side by side. The nucleus is the same file as without a monitor. The monitor reads its log out
of its memory. It worked at the first attempt, and most of the time went into tests that could show the opposite.

### Prompt Context
**User prompt (verbatim):** "Implement, commit at appropriate intervals and keep a detailed diary as you work (using the diary format from the skill)"
**Assistant interpretation:** Step 1 of design 01: two kernels in QEMU.
**Inferred user intent:** A development tool that survives whatever happens to the nucleus.
**Commit (code):** 6c8a992 — "Start the nucleus from a monitor that runs beside it", tag `lab-05`

### What I did
- `boot/acpi.c` finds the processors. `boot/image.c` got `place_kernel()`, which the loader and the monitor both use.
- `arch/x86_64/apic.c` (messages) and `launch.S`, `launch.c` (from 16 to 64 bits).
- `monitor/look.c` reads the nucleus's memory through its own page tables, `boot/symbols.c` finds its variables, `monitor/nucleus.c` describes and starts it.
- `log`, `build_id` and `faults` moved to `lib/kernel/`, with `start.c` for what both kernels do first.
- Five new tests, and `tests/memory.c` checks that memory kept back is not in the page tables.

### Why
- **Different from the design: the loader does not write two boot records.** It gives the file to the monitor, which writes the record at the first start as at every later one. So there is one way of starting a nucleus, and it is used often.
- **The nucleus gets neither the serial port nor the firmware.** Two writers mix their letters, and UEFI does not allow two callers at once. Both are fields in the boot record, so the nucleus needs no special case. If it must not call the firmware, a crash leaves the record in memory.
- **x2APIC only.** One register write for each message, and no page to map. Devloop's logs show that the laptop's firmware leaves the older mode on, in more than 500 runs, and that the processor knows the newer one.
- **The kernels on the card keep their symbols.** 3 KiB more. The line numbers stay on the workstation.

### What worked
- The first start of two kernels.
- With kept-back memory mapped by mistake, `memory` and `neighbour` fail. The nucleus then writes into the monitor, and the run ends normally: nobody would have noticed.

### What didn't work
- My first attempt at that experiment inverted the condition instead of removing it. Both tests failed, but because the *monitor* had lost its memory. I repeated it.
- `error: comparison of integers of different signs: 'const u32' and 'enum use'`, and an `#include "log.h"` that had moved.
- `tests/run.sh none` failed because the loader's message had changed.

### What I learned
- The processor sets the "used" bit in the start page's segments. So one can see afterwards how far a processor came.

### What was tricky to build
- **The code in `launch.S` runs at another address than the one it was linked for.** It finds its page from CS and uses distances from there on.
- **CR3 has 32 bits in 32-bit mode.** A copy of the first table goes to the second start page.

### What warrants a second pair of eyes
- `look_up()` in `monitor/look.c`: every number in it comes from a kernel that may be broken.
- `describe` in `monitor/nucleus.c` (now `facts_for_it`): what it forgets to keep back, the nucleus may overwrite.

### What should be done in the future
- The laptop has to show that INIT and start messages in x2APIC mode reach processors that the firmware left in the older mode.

### Code review instructions
- `monitor/main.c`, then `nucleus_start()`, then `processor_launch()` with `launch.S` beside it.
- `tests/run.sh two two_frames two_crash neighbour alone memory`

### Technical details
- Start page `9c000`: code at 0, values at 0x100, first page table at `9d000`.
- From devloop at `1dfb6179049a`: `kernel/trampoline.S`, `kernel/smp.c:222-246`.

## Step 2: Hold a nucleus that hangs and name the line

A nucleus that loops with interrupts off is held after 3 to 8 microseconds. The monitor prints the function and its callers.

### Prompt Context
**User prompt (verbatim):** see Step 1. During this step: "where are we at, how are things going, and is the site up for me to look at?"
**Assistant interpretation:** Step 2 of the design, and a short report in between.
**Inferred user intent:** Know where a kernel is that does not say anything.
**Commit (code):** 3c62c69 — "Hold a nucleus that hangs, say where it stands, and replace it", tag `lab-06`

### What I did
- `lib/kernel/stop.c`: the handler, one word for the request, a state and registers for each processor.
- `nucleus_freeze`, `nucleus_continue`, `nucleus_describe` in `monitor/nucleus.c`, and `trial=hang`.

### Why
- **A processor announces itself (`RUNNING`) before it may be interrupted.** One that still waits in the firmware's loop may have no table of traps any more. The NMI would restart the machine.
- **The monitor follows the chain of callers, not the nucleus's handler.** Its reads cannot fault.

### What worked
- The first look named `trial_hang` and all its callers.

### What didn't work
- `tools/where` said `trial_hang, nucleus/trials.c:0`. The compiler had seen that nobody writes to `answer` and had replaced the loop by `jmp` to itself, which belongs to no line. `answer` is `volatile` now, and `where` takes the nearest line before and says `near`.
- `qemu.sh` ended at `end of run` although `UNTIL` asked for something else. A healthy nucleus was therefore never looked at. `UNTIL` now replaces the usual end.

### What I learned
- A healthy nucleus also stands still, in `hlt`. One look does not show that something hangs.

### What was tricky to build
- The order of the writes on both sides. See `stop.h`.

### What warrants a second pair of eyes
- The NMI has a single stack in the nucleus. With more running processors, each needs its own (M3).

### What should be done in the future
- Hold more than one processor, as soon as the nucleus starts its others.

### Code review instructions
- `lib/kernel/stop.h` first. `tests/run.sh hang`

### Technical details
- In 101 looks the most frequent values were 4 us (44 times) and 5 us (35 times); the rest lay between 3 and 8 us, as far as I listed them.

## Step 3: Replace the nucleus 100 times

`restarts=100` puts 100 nuclei one after the other into the same place, each in about 4 ms. My first version restarted the whole
machine instead, because I had left out a step that the design contains.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** Step 3 of the design.
**Inferred user intent:** Try a changed kernel within a second, not within a minute.
**Commit (code):** 3c62c69, together with Step 2

### What I did
- `processor_park()`: INIT and a start message into a loop in the monitor's code. `nucleus_start()` parks all other processors before it writes the new nucleus.

### Why
- **All of them, not only those that have announced themselves.** The states lie in the memory of a kernel that may be broken.
- **Different from the design: the nucleus's memory is not cleared.** Its room is written anew, and a frame's contents are undefined anyway. A real start gives no zeros either.

### What worked
- 101 starts report the same number of free frames.

### What didn't work
- `qemu.sh: the machine restarted without a crash record` after the first restart. I had sent INIT only at the end, after `place_kernel()` had overwritten the memory in which processor 1 was still running. The design says: INIT first, waiting loop, then load.
- The test then demanded exactly 100 looks. There were 101, because the last nucleus may be looked at before the simulator ends. The code was right and the test wrong.

### What I learned
- I had read the step in the design an hour before and still left it out, because nothing in the code asked for it. The experiment is now in lab 6.

### What was tricky to build
- Nothing beyond the order.

### What warrants a second pair of eyes
- From M5 on devices write to memory by themselves. They have to be stopped before the room is written.

### What should be done in the future
- Replace the nucleus by a *different* file. That needs the upload of step 4.

### Code review instructions
- `nucleus_start()` in `monitor/nucleus.c`. `tests/run.sh restart`

### Technical details
- Start 2 reports 41 ms after the loader began, start 101 reports 461 ms, with 1 ms of waiting in each round.
