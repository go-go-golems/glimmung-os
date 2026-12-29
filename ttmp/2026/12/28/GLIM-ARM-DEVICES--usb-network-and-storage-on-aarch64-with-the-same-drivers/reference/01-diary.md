---
Title: Diary
Ticket: GLIM-ARM-DEVICES
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://arch/aarch64/gic.c
      Note: the late alarm
    - Path: repo://nucleus/aarch64/its.c
      Note: interrupts of devices
    - Path: repo://nucleus/aarch64/smmu.c
      Note: memory of devices
    - Path: repo://tools/aarch64/far.sh
      Note: tests on an Arm computer
ExternalSources: []
Summary: How USB, network and storage came to AArch64, and two mistakes that only a real processor showed.
LastUpdated: 2026-12-28T19:48:26.205657639-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

USB, network and storage on AArch64 with the programs of x86-64, first in the simulator and then
on a real Arm processor under KVM. The design is in `design-doc/01-…`.

## Step 1: The design, and what its reader found

The design describes the two units that Arm has where Intel has one: the SMMU decides which memory
a device reaches, and the ITS turns a device's write into an interrupt. DeepSeek read it before any
code existed.

### Prompt Context

**User prompt (verbatim):** "build all the arm stuff you can, we're still waiting on the f12." and,
while that was going on: "Create tickets + design doc (+ review), then implement (diary + commit),
then vaullt report (+review)"

**Assistant interpretation:** Close the gaps of AArch64 in the order UEFI, network, storage. Each
gets a ticket, a design that is reviewed, commits and a diary. One report at the end.

**Inferred user intent:** Use the waiting time before the first run on the laptop.

### What I did

- Wrote the design, had it read (`sources/design-review.txt`), and corrected it.

### What worked

- Right in the review: LPIs need tables in memory for their settings and their waiting bits; the
  SMMU has to refuse everything while it is off (`GBPA`); the ACPI table IORT maps device numbers;
  x86-64 needs a barrier for the compiler.

### What didn't work

- Wrong in the review: that the address for interrupts shares a page with the registers that control
  the ITS. They are 64 KiB apart.

### What I learned

- N/A beyond the points above.

### What was tricky to build

- Nothing yet.

### What warrants a second pair of eyes

- `find_smmu` in `boot/uefi/aarch64.c` accepts only a table in which a device's number is the same
  for the SMMU and the ITS.

### What should be done in the future

- N/A

### Code review instructions

- Read the design's section 1 and 2, then `nucleus/device/iommu.h`.

### Technical details

- The interface did not change: `iommu_start`, `domain_add`, `interrupt_allow`, `iommu_refused`.

## Step 2: Both units, in the simulator

The registers of all devices go through `arch/device.h` now. With `smmu.c` and `its.c` the USB driver
found its network adapter in QEMU without a change to the driver, and `tools/glim` got answers.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Implement the design's steps, a commit for each.

**Inferred user intent:** See Step 1.

**Commit (code):** 91a2ab5 — "Reach every register of a device through arch/device.h";
8f8bdcd — "Give AArch64 USB, network and storage, with the same drivers"

### What I did

- `nucleus/aarch64/smmu.c`, `nucleus/aarch64/its.c`, the reading of IORT in `boot/uefi/aarch64.c`,
  HTTP, USB and the store in `tools/aarch64/build.py`, `network=on` and `DISK=` in `qemu.sh`.

### Why

- A second driver for QEMU's virtio-net would have been shorter, and useless on a real computer.

### What worked

- `usb=foreign`: "nucleus: device 00:01.0 was refused the address 10002000".
- `usb=count`: woken 15 to 16 times in 5 seconds.

### What didn't work

- That count has every reason to wake up in it. In the simulator 10 of the 15 were interrupts, as we
  know now. In step 4 the same counter said 50 on the real processor, and none of them was one.

### What I learned

- A number that is supposed to prove something has to be able to come out differently if it is false.

### What was tricky to build

- The SMMU translates the address of an interrupt like any other. So the page with the register for
  interrupts has to be in the device's tables (`fee00000`, as on x86-64).

### What warrants a second pair of eyes

- The order in `smmu.c`: every device is refused before the unit is switched on.

### What should be done in the future

- More than one interrupt for each device, if a driver needs it.

### Code review instructions

- `smmu.c` from `iommu_start` on, `its.c` from `start` on. `tests/run.sh arm_foreign arm_bell`.

### Technical details

- Stream table with 256 entries, stage 2, 39 bits with three levels. One line for each device, LPI
  8192 + number.

## Step 3: The desk computer stops, and the tests move

Eleven seconds after four device tests had started here, this computer stopped without a word in its
log. The tests run on the Arm computer n16 since then.

### Prompt Context

**User prompt (verbatim):** "we crashed, continue"

**Assistant interpretation:** Find out what is left, and go on.

**Inferred user intent:** No lost work, and no second crash.

### What I did

- Checked all changed files (complete), the repository (sound), and the log of the last start.
- Wrote `tools/aarch64/far.sh HOST`: it builds here, copies, and tests there.
- `qemu.sh` ends its simulator now when it is ended itself.

### Why

- The log shows neither missing memory nor a hardware error. After the restart the processor had
  83 °C with little to do. That heat was the reason is a guess.

### What worked

- n16 has 20 cores and nothing to do. The suite for devices takes a minute there.

### What didn't work

- `qemu.sh` had a trap for EXIT only. The shell does not run it when it gets a TERM. 14 simulators
  of mine were still running on n16 when I noticed. On this computer they may have added to the load.

### What I learned

- After a series of tests, count the processes.

### What was tricky to build

- KVM wants all virtual processors on cores of one kind, so `ON` lists the cores.

### What warrants a second pair of eyes

- N/A

### What should be done in the future

- Look at the temperature of this computer.

### Code review instructions

- `tools/aarch64/far.sh n16 arm_foreign`

### Technical details

- Boot −1 ends at 20:03:33. `systemd` had started the tests' scope at 20:03:22.

## Step 4: 600 ms for an answer, because no interrupt came

Under KVM two of the four tests failed: 4 replacements of a service instead of at least 10, and 3
right answers in 25 seconds instead of 100. One answer took 600 ms. In the simulator it took 4 ms.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** The same tests on a real processor.

**Inferred user intent:** See Step 1.

**Commit (code):** 8f8bdcd — see Step 2

### What I did

- `scripts/01-how-fast.py`: 100 questions, one after the other.
- Recorded the packets. The question arrived at 49.0219 and was read at 49.2217, together with the
  repeated message of HTTP's own clock. So nothing was lost. The driver slept.
- Changed `usb=count`: "woken 50 times in 5006 ms, 0 by the controller".
- `strace` and `gdb` on QEMU: 120 messages with address 8090040, data 0, device 8. The kernel
  answered each with 0. In its source (v7.0, `vgic-its.c`, `vgic_its_inject_msi`) that means "not
  mapped".
- `scripts/02-tables-of-kvm.py`: a stopped machine shows what the kernel's ITS knows. It knew nothing.

### Why

- Each measurement excluded one place on the way from the controller to the driver.

### What worked

- The ring of orders was at 40d61000. The register said 40d60400 when it was read back. The lowest
  bits had been dropped, so the ITS read the page in front, which held machine code of a program.
- With a block of 64 KiB, aligned to its size: 4.1 ms, and 145 of 145 checks. While the driver ended
  36 times, 3,038 right answers and no wrong one, as on x86-64.

### What didn't work

- First guess: the page with the controller's interrupt table is still in the TLB with its old
  address. A trace of the writes showed them at the right place.
- The register's value was in my own output of both runs, `40d60400` and `40d61400`. I compared them
  and wrote that they were equal.

### What I learned

- The kernel's source says it (line 1479: "Sanitise the physical address to be 64k aligned"). QEMU's
  own ITS takes any page.
- The ITS never refuses. It skips what it does not understand and reports that it has read it.

### What was tricky to build

- The machine worked without any interrupt, by the clocks of others. That is what made it hard to see.

### What warrants a second pair of eyes

- `start()` in `its.c`: every address that is written should be read back. The tables for devices and
  processors only have the size of their pages checked.

### What should be done in the future

- Find the rule in Arm's specification of the GIC. So far it is read in Linux only.

### Code review instructions

- `ALIGNED` in `nucleus/aarch64/its.c`. `tools/aarch64/far.sh n16 arm_services arm_driver_ends`

### Technical details

- Before: middle 601.9 ms, longest 2,036.7 ms. After: middle 4.1 ms, longest 7.5 ms.

## Step 5: One start of 40 sleeps for ever

The storage test failed once: in its second machine the USB driver never said a word. 4 of 160 starts
did that. The nucleus had switched off an alarm that it still relied on.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Find the cause of a rare failure.

**Inferred user intent:** A system that starts each time.

**Commit (code):** 86cfa88 — "Keep an alarm that is set while the last one is still on its way"

### What I did

- `scripts/03-many-starts.sh`, eight machines at a time. `scripts/04-look-inside.gdb` for the process
  table of a silent one: the driver waited for tick 5,593,443,535, all three processors had their
  alarm set for that time, it was over, and all timers were off.
- Recorded each alarm and each timer interrupt with the clock. In a silent machine, processor 0:
  alarm set at −2,882,479 (ticks of 1 ns before the driver's time), an interrupt of the timer 368
  ticks later with the time not over, timer switched off, and from then on "it is set already".
- `trial=late` does this on purpose.

### Why

- A failure of 1 in 40 cannot be tested by starting once more.

### What worked

- With the old code `trial=late` failed 3 of 3 times, with the new one it passed 3 of 3 times. 161
  starts of the new nucleus without a silent one.

### What didn't work

- I had this theory early and refuted it by mistake. Both versions started from a card that I had made
  before the change, so both were the old nucleus. The build number in the log showed it, after two
  more theories.
- One silent machine of the version that reports late alarms had reported none. I cannot explain it.
  The two recordings show late alarms on all three processors.

### What I learned

- Check the build number in the log before comparing two versions.
- "An alarm that comes too early does no harm" was true for x86-64, where the interrupt does not
  switch off the timer. The agreement in `arch/alarm.h` did not say so.

### What was tricky to build

- The timer's interrupt stays as long as its time is over. So it has to be made quiet, but only then.
  Bit 2 of `CNTV_CTL` says whether the time is over.

### What warrants a second pair of eyes

- `gic_take` in `arch/aarch64/gic.c`, with `alarm_before` in `nucleus/execution/process.c`.

### What should be done in the future

- N/A

### Code review instructions

- `tools/aarch64/far.sh n16 arm_late`, and the same with `CPU=cortex-a72`: 1 late interrupt, and 0.

### Technical details

- With the simulated processor there are no late interrupts. A guess why: it takes the interrupt back
  when the next alarm is set, and under KVM it has been handed to the virtual processor by then.

## Step 6: Restarts that take long, an open point

On n16 `arm_crash` and `arm_repeat` fail, because a part of the restarts takes 20 seconds and more.
They pass on this computer. I know where it does not come from.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Two tests that had passed there before fail now.

**Inferred user intent:** See Step 1.

### What I did

- Counted: 22 of 60 restarts after a crash were not back in time. 24 of 24 resets from outside were.
- `scripts/06-restarts-as-events.py`: QEMU reports no finished reset for a slow machine, while its
  processor is reset already (all registers 0).

### Why

- If our report of a crash caused it, it would matter on every computer.

### What worked

- Excluded: the new control socket (12 of 30 without it, 10 of 30 with it), the stored record (12 of 12
  fresh machines start with it), and the disk of n16 (14 of 45 slow in memory, 5 of 45 on disk).

### What didn't work

- Each of these was my explanation for a while. The first samples of the instruction pointer came
  from healthy machines in the firmware's five seconds of waiting.

### What I learned

- N/A

### What was tricky to build

- N/A

### What warrants a second pair of eyes

- Whether a restart that the guest asks for, without a stored record, is slow as well. That was not
  tried.

### What should be done in the future

- That experiment. Then QEMU 8.2.2 on n16.

### Code review instructions

- N/A

### Technical details

- n16: QEMU 10.2.1, firmware 2025.11. Here: QEMU 8.2.2, firmware 2024.02.

## Step 7: Storage, and the tests

A setting and an installed service survive on a card after the power is cut, on both kinds of Arm
processor. The tests are in `tests/run.sh`.

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** Finish the list of the design.

**Inferred user intent:** See Step 1.

**Commit (code):** 8f8bdcd — see Step 2

### What I did

- `arm_services`, `arm_foreign`, `arm_bell`, `arm_driver_ends`, `arm_keeps`, `arm_late`.
- `tests/services.py` takes the number of questions. The simulated processor needs 2 ms for each, the
  real one 0.06 ms, and a message may take 20 seconds.

### Why

- The same Python programs test both processors.

### What worked

- All six under KVM and with a simulated Cortex-A72 on n16. On x86-64: 67 tests on `uu`, `history` and
  `page` here, and `alone_services` again after the change of `services.py`.

### What didn't work

- With 20,000 and with 8,000 questions the simulated processor ran into the 20 seconds. I first took
  that for a hang. `scripts/05-questions.py` showed a straight line.

### What I learned

- N/A

### What was tricky to build

- N/A

### What warrants a second pair of eyes

- N/A

### What should be done in the future

- The monitor on AArch64 can still not hold or replace the nucleus (GLIM-TWO-ARCHES, 56ch).

### Code review instructions

- `tools/aarch64/far.sh n16`, about two minutes.

### Technical details

- `CARD=out/arm64/card tools/make-card FILE`, then `DISK=FILE`.

## Step 8: The report

Report 11 covers this ticket and GLIM-ARM-UEFI. DeepSeek read the draft without any other knowledge
(`sources/report-review.txt`).

### Prompt Context

**User prompt (verbatim):** (see Step 1)

**Assistant interpretation:** One report for the vault, reviewed, with a copy in `reports/`.

**Inferred user intent:** See Step 1.

### Evidence and commits

- The experiment in "Try it" was done: with the ring in a single page, the real processor says "the
  ITS reads its orders elsewhere", and the simulated one shows no difference (16 and 10).

### Noteworthy decisions or failures

- The draft said that "woken 15 times" would have been the same without interrupts. The logs say 5 to
  6 for a quiet machine without them. The sentence and the title were wrong and are changed.
- From the review: what the ring's two positions mean, that Intel's timer asks once and Arm's as long as
  its time is over, the conditions of each count, and `trial=late` with its output.

### Remaining requirements and next action

- Task 9pdt, the slow restarts.

## Step 9: The slow restarts were a sleeping QEMU

The open point of step 6 is explained as far as our side goes. The order to reset arrives, and the main
loop of QEMU 10.2.1 sleeps through it until something else wakes it.

### Prompt Context

**User prompt (verbatim):** "what could be the issue tho?"

**Assistant interpretation:** Why some restarts after a crash take 20 seconds and more.

**Inferred user intent:** An explanation, not a list of what it is not.

### What I did

- Watched slow machines: each reset came at the moment in which I asked QEMU for the registers. So
  every look at a slow machine had ended what I wanted to see.
- `scripts/08-who-wakes-qemu.py`: asked for QEMU's version instead, which has nothing to do with the
  processor. 12 of 50 restarts were slow, and each was reset within 10 ms of that question.
- A timer that wakes the main loop every 100 ms: 0 of 50 slow. It is in `tools/aarch64/qemu.sh` now.

### What worked

- `arm_crash` and `arm_repeat` pass on n16, 3 of 3 times each.
- It explains step 6: resets from outside come through the main loop, so it is awake. The disk, the
  stored record and the control socket have nothing to do with it.

### What didn't work

- Step 6 says that QEMU was "in the middle of" its reset. It had not begun.

### What should be done in the future

- Why the wake-up is lost is not known. QEMU 10.2 changed its main loop to io_uring, and there are
  reports of lost wake-ups since (gitlab.com/qemu-project/qemu/-/work_items/4581). That it is the same
  is a guess. A test would be QEMU without io_uring.
