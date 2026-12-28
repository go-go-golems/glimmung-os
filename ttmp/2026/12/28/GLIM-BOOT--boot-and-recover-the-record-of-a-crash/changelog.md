# Changelog

## 2026-12-28

- Initial workspace created

## 2026-12-28

Wrote the design and six steps for milestone M1. Nothing is built yet.

## 2026-12-28

Step 1: our loader starts a nucleus that prints its build ID in QEMU. Damaged kernel files are refused with a reason. Lab 1 of the handbook explains it.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/boot/uefi/main.c — The loader
- /home/manuel/code/wesen/go-go-golems/glimmung-os/handbook/01-the-first-line.md — The lab for this step

## 2026-12-28

Step 2: the nucleus sets its own control registers, lists the free frames and compares the list with its page tables. A missing reservation is named. Lab 2.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/nucleus/memory/frames.c — Free frames and the comparison
- /home/manuel/code/wesen/go-go-golems/glimmung-os/tests/memory.c — Workstation test with one reservation missing at a time

## 2026-12-28

Steps 3 to 5: every exception is reported with its line; the crash record survives the restart and the loader prints it; tools/make-card prepares a card, tried as an image. M1 works in QEMU. Labs 3 and 4.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/boot/crash.c — The record both programs share
- /home/manuel/code/wesen/go-go-golems/glimmung-os/nucleus/faults.c — Report and storing
- /home/manuel/code/wesen/go-go-golems/glimmung-os/tools/make-card — Partitions and refusals

## 2026-12-28

Milestone M1's report is in the vault: Projects/2026/12/28, "How a stopped kernel names its own line after the restart". A model's reading as a newcomer is in sources/. The step on the laptop is still open.

## 2026-12-28

A report on labs 1 to 4 is in the vault and in `reports/`: "From the first instruction to memory that can be trusted". The model's reading is in sources/.
