---
Title: Diary
Ticket: GLIM-DEVICES
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://js/host.js
      Note: keep and take
    - Path: repo://nucleus/device/iommu.c
      Note: Which memory a device can reach
    - Path: repo://services/store/main.c
      Note: Settings and installed services
    - Path: repo://services/usb/main.c
      Note: The driver as a program
ExternalSources: []
Summary: How the simulated part of milestone M5 was built, with every wrong turn.
LastUpdated: 2026-12-28T15:57:38.64403664-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

The part of milestone M5 that QEMU can show: several processors, a driver outside of the nucleus, and a store that survives a loss of power.

## Step 1: Several processors behind one lock

The nucleus used one processor. Now it uses all that the boot record gives it. The whole nucleus has one lock, and whoever holds it never waits for another processor.

### Prompt Context
**User prompt (verbatim):** "Continue when ready". The whole order ("Do M3, then M4, Then M5 …") is in the diary of GLIM-EXEC, Step 1.
**Assistant interpretation:** M5 in the same way as M3 and M4, in the simulator only.
**Inferred user intent:** The whole system up to the point where only the laptop can say more.
**Commit (code):** 78f2dc1

### What I did
- Tables, trap stacks and alarm for each processor; a ticket lock; `process.on` and `process.leave`.
- Tests `many`, `services_many`, `hold_two`.

### Why
- **An order and not a wait.** To end a process that runs elsewhere, its processor is told, and does it by itself. If the holder of the lock waited for it, both could wait for ever.

### What worked
- It was prepared as a script beside the tree while the tests of M4 ran, and passed all demonstrations at the first start.

### What didn't work
- In the whole test run, `many` failed: `replace` on four processors, "no end after 20 s". Four repeats failed as well. It looked like a deadlock. See Step 3.

### What I learned
- N/A

### What was tricky to build
- A program's fractions are in the registers of the processor on which it ran. They have to be saved before another processor may take it.

### What warrants a second pair of eyes
- `put_aside()` and the end of a process in `nucleus/execution/process.c`.

### What should be done in the future
- N/A

### Code review instructions
- `nucleus_lock` in `process.c`, then `tests/run.sh many hold_two`.

### Technical details
- A request with its answer: 17.2 us with two processors, 17.6 us with four.

## Step 2: The USB driver as a program

The driver files moved to `lib/usb/`. The nucleus got devices, an IOMMU and signals. The machine now answers over the network without a monitor.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** see Step 1
**Inferred user intent:** see Step 1
**Commit (code):** 6f47b1e

### What I did
- `nucleus/device/iommu.c`, `device.c`, `services/usb/main.c`; `network=on` and `iommu=on` in `tools/qemu.sh`.

### Why
- **The device uses the driver's own addresses.** So the driver needs no function that translates.

### What worked
- The driver ended 35 times in 25 seconds: 2,685 right answers, 2 broken connections, no wrong answer.

### What didn't work
- "there is no IOMMU". The simulator lists the devices of its unit one by one and does not set the flag "all others", for which I had looked.
- The first test with foreign addresses began at physical address 0, which our own code takes for "no memory". Nothing was tested. It begins at 256 MiB now, and the log says `device 02.0 was refused the address 10002000`.

### What I learned
- Before the commit I compared the code with what the laptop's unit had reported to devloop: `cap d2008c40660462`. It has only tables of four levels, and I had demanded three. Every test in the simulator was good, and on the laptop no driver would have started.
- Reading on, I found two more cases that the plan did not have: the monitor's own controller, and a unit that is on already.

### What was tricky to build
- The order at the end of a driver: no new accesses, then the unit says that the old ones are over, then the pages go back.

### What warrants a second pair of eyes
- `devices_release()`, `all_quiet()`, `iommu_start()`.

### What should be done in the future
- Interrupt remapping. A device can still cause any interrupt.

### Code review instructions
- `nucleus/device/iommu.h`; `tests/run.sh foreign driver_ends three_levels monitor_iommu`.

### Technical details
- N/A

## Step 3: Was it a deadlock?

`replace` with four processors printed nothing for 20 seconds, five times. The desk computer had a load of 21 at that time.

### Prompt Context
**User prompt (verbatim):** "you can offload work to 'uu' on the network, it is a powerful machine."
**Assistant interpretation:** Tests go to uu.
**Inferred user intent:** The desk computer stays free, and the work goes faster.
**Commit (code):** d157e16 (`tools/far.sh`)

### What I did
- 24 runs on uu with free processors: all good, 3 seconds each. Eight with two real processors for four simulated ones: all good, 4 seconds. Four with one: three were good after 18 seconds, and one had not finished after 20.

### Why
- A deadlock does not become rarer with more processors, but slower. A shortage does.

### What worked
- The whole suite takes under two minutes on uu. Here it had taken more than ten.

### What didn't work
- On uu, `events` failed because the fast reader lost nothing, and the test wants to see losses. It pauses now. `same_nucleus` failed because that compiler writes its command line with the folder's path into the file. `-gno-record-command-line` stops that.
- `restart` failed only there. After the first freeze and a new nucleus, "does not answer". I had already written "61 tests" into a commit message when I saw it. The next commit corrects that.

### What I learned
- An NMI keeps others back until the next IRET. The monitor replaces a nucleus while it stands in its NMI handler. On the AMD processor the block stayed, although the processor had been started anew. The nucleus now executes an IRET when a processor begins, and `restart` passes: 100 times in 4.5 seconds.
- I had cited section 7.7.1 from memory. It is 7.7.2.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The end of `traps_start()`.

### What should be done in the future
- N/A

### Code review instructions
- `tools/far.sh tests/run.sh restart`

### Technical details
- With one real processor for four, a lock is slow because its holder may be asleep while the others spin.

## Step 4: Settings and services that survive

A third part of the card, blocks at a desk in shared memory, the program `store` with SQLite, and the host's half: which variables are settings, and when a call may be answered.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** see Step 1
**Inferred user intent:** see Step 1
**Commit (code):** d157e16

### What I did
- `lib/usb/part.c`, `blocks.c`, `abi/blocks.h`, `services/store/`, the store's half of `supervisor.c`, `keep()` and `take()` in `js/host.js`, `tests/keeps.py`.

### Why
- **init adds the name of the service.** A service cannot write into another one's settings, because it is not asked who it is.
- **The store ends after any error.** Then there is one way to begin and none to repair.

### What worked
- All 19 checks of `keeps`, with and without the monitor. The power goes away four times.

### What didn't work
- The test's second machine did not start: `Failed to get "write" lock`. A killed simulator holds the image for some moments. I waited until its name was gone from the list of processes, and that was too early. Now the test asks for the lock itself.
- The store looked for a card every 200 ms. So the nucleus always had something to wait for, and "end of run" never came: `start`, `two` and `repeat` failed. The driver sends a signal now. Then the same three failed again, because init's question "are you open?" had an end in 49 days.

### What I learned
- "Newer wins" needs a note for each variable. My first rule compared the value with the one at the start. If somebody changes 50 to 60 and back to 50 while the card is away, that rule loses the change.

### What was tricky to build
- A version that was installed before the store opened is newer than the one in the store. It is marked as unsaved, and is written instead of replaced.

### What warrants a second pair of eyes
- `source_came()`, `serves_now()` and `take()`.

### What should be done in the future
- A removed service from the bundle comes back at the next start.

### Code review instructions
- `services/store/main.c`, then `tools/far.sh tests/run.sh keeps keeps_monitor`.

### Technical details
- 300 calls each, on uu: a call that changes a setting 2.7 to 3.5 ms with the program usb, 1.1 to 1.3 ms with the monitor. A call that changes none, or writes the same value, 0.06 to 0.13 ms.

## Step 5: Interrupts of devices

A device can no longer cause any interrupt but its own, and the USB driver has one. It wakes 3 times a second instead of 1,000 times.

### Prompt Context
**User prompt (verbatim):** "ok, continue then, and write a vault report which explains interrupt remapping in detail, with a deepseek review". And during the work: "you can also add support for MSI-X if you want, that'd be our first multi-hardware driver, right?"
**Assistant interpretation:** Close the gap, give the driver its interrupt, and explain it in a report of its own.
**Inferred user intent:** To understand it, and a driver that is safe and saves the battery.
**Commit (code):** see the changelog

### What I did
- The table and its lines in `iommu.c`, `device_interrupt` in `device.c`, a second signal for the driver, the sleeping loop in `services/usb/main.c`.
- Tests `no_interrupt`, `older_interrupts`, `quiet`, `machine_check`.

### Why
- **The attack first.** `usb=interrupt` ended the machine twice in two tries, before anything was changed.

### What worked
- MSI worked at the first start: 145 service checks.

### What didn't work
- The attack was reported as "double fault" with a stack at 0. `traps.S` treated only the NMI as a trap with its own stack when a program ran. A real machine check would have been reported wrongly, too.
- "the USB driver has ended (2 with 3)": the simulator's controller has only MSI-X, and I had built MSI. And `quiet` said "ok" although the driver never ran: `awk` had no line to refuse.
- The table of MSI-X is above 512 GiB in the simulator, where the nucleus could not show itself anything. It has a fixed place now.
- With the table on, the attack still ended the machine. QEMU passes the old form without a check. I read its source in four versions, up to 10.1.
- `devices_look()` ran without devices, during trials: "page fault … reading 318". Four tests found it.

### What I learned
- Only a write of exactly 4 bytes is an interrupt. My first idea, the ring of events, writes 16. It would have worked in the simulator only.
- `driver_ends` gave half as many answers. My first explanation, a lost first interrupt, was wrong: the change did nothing. The driver looked at its clock when a frame had woken it, so it ended with that frame each time. With an end by the clock: 3,194, 2,782 and 2,977 right answers, before the change of the driver 2,363 to 3,370.
- 172 broken connections in one run came, I think, from the test, which asked before the simulator was there. It waits now, and more than 15 are a failure.

### What was tricky to build
- The second half of a line says whose it is, the first half makes it valid. So the first is written last.

### What warrants a second pair of eyes
- `iommu_start()`, `device_interrupt()`, and the three traps in `traps.S`.

### What should be done in the future
- Count a device's interrupts. It can still cause its own as often as it wants.
- The laptop: `usb=interrupt` with reason 25.

### Code review instructions
- `interrupt_allow` in `nucleus/device/iommu.c`; `tools/far.sh tests/run.sh no_interrupt older_interrupts quiet machine_check`.

### Technical details
- An answer over HTTP: median 4.08 ms before, 4.09 ms now. Woken 15 and 16 times in 5,005 ms. The first count said 20, because it counted passes through the loop. The review of the report asked how that fits to "once a second".
- The laptop's proof is devloop's, `notes/hw-runs/2026-12-25-run34-gen31-log.txt`, lines 511 to 536.
