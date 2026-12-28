---
Title: Diary
Ticket: GLIM-BOOT
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: How the loader, the first nucleus and the crash record were built in QEMU, with every wrong turn.
LastUpdated: 2026-12-28T11:12:25.072174811-05:00
WhatFor: Reconstruct why the boot code is as it is.
WhenToUse: Before changing the loader, the boot record or the fault handler.
---

# Diary

## Goal

Build milestone M1 in QEMU: our own loader starts our own nucleus, the nucleus crashes on purpose, and the next start says
which build crashed at which instruction. The laptop is busy, so step 6 waits.

## Step 1: A loader that starts a nucleus, and a handbook that explains it

I wrote the loader and a nucleus that prints its build ID. They ran on the first attempt, which is the reason to be careful:
nothing in that run showed what happens when a file is damaged, when the firmware refuses to leave, or when a page is
missing in the tables. So the rest of this step went into making these cases visible, and into the first lab of the handbook.

Two things that I believed turned out to be wrong. I had remembered a table number of the UEFI specification incorrectly, and
while looking it up I found a rule that the loader broke: after the first call of `ExitBootServices` it may use only the
firmware's memory functions, and mine would have printed a message.

### Prompt Context
**User prompt (verbatim):** "ok, the f12 is currently busy, so for now work on qemu. Keep a detailed diary, after each milestone,  write a detailed project report for the obsidian vault as a deep dive technical analysis blog post using a textbook writing style (no analogies, see skill). Commit and push the bsidian vault when done (go-go-parc vault). And as you go, keep a "lab handbook" so that we can turn this into a high quality course script later on where I go through things and architecture and design and implementation and how it all works step by step and in detail (since I'm new to the system as well, make it pedagogical from the start, and have a deepseek "new developer student" review it (see skill)) in order to make sure things are clear and well explained. At the end, we'll have a small student model go through the whole lab by themselves, rebuilding what we did, to further increase the quality of it all. Once the HTTP is in, also make a great looking minimalist but effective, nice subtle palette, for the developer UI."

**Second prompt, during this step (verbatim):** "Implement, commit at appropriate intervals and keep a detailed diary as you work (using the diary format from the skill)"

**Third prompt, during this step (verbatim):** "also make a web UI / the webUI running locally that allows me to browse the source code of the driver, I think I'm not sure if in the f12-os repo we even have static analysis and all kinds of features for browsing the textbooks and diaries and sourcecode and links? we could start from there to build up the lab part of this as we go."

**Assistant interpretation:** Implement GLIM-BOOT in QEMU step by step, write a lab for each step while it is fresh, and have a reading site for source, labs and diaries next to it. The site became the ticket GLIM-READER and is built in parallel.

**Inferred user intent:** Understand the whole system while it grows, and keep the explanation good enough to teach others.

**Commit (code):** 3fbf134 — "Start a nucleus of our own from a loader of our own"

### What I did
- `lib/base/base.{h,c}`: number types, `memcpy` and its relatives, CRC-32, formatted text into a buffer, `setting()` for lines of `key=value`.
- `boot/bootinfo.h`: the boot record. `boot/image.{h,c}`: check an ELF file, copy it, build page tables. `boot/uefi/{efi.h,main.c}`: the loader.
- `arch/x86_64/`: single instructions, the serial port, the entry in assembly and the linker script. `nucleus/{main,log,build_id}.c`.
- `tools/build.sh`, `tools/qemu.sh`, `tools/ask-qemu` and `tests/run.sh`.
- `handbook/README.md` and `handbook/01-the-first-line.md`.

### Why
- **The kernel's own page tables contain no low addresses.** The loader needs them for the one instruction between loading CR3 and the jump, so there are two sets of tables with the same upper half. A null pointer in the nucleus then faults. Devloop had one set.
- **`boot/image.c` knows no firmware.** It works in a region of memory that the caller provides. The monitor of M2 will load a nucleus with the same code.
- **Every part of the image gets its own rights** from the ELF file. That costs nothing now and is hard to add later.
- **2 MiB is the largest page.** Pages of 1 GiB would need a second case for processors without them. The tables for 64 GiB take 64 pages more.
- **The tests boot real machines.** Each case is a function of three lines, and they run at the same time.

### What worked
- The first boot. Then `llvm-readelf -n` and the nucleus printed the same build ID.
- Three damaged files (half of it, a text file, none) are refused, each with its own reason.
- `info mem` in QEMU shows the layout that `bootinfo.h` promises, including the gap below the stack at `ffffffffbfff0000`.

### What didn't work
- `tests/run.sh` with four machines took 16.5 s, although one machine takes 0.8 s. The cause was neither QEMU nor our code: the firmware lets idle processors spin, `tools/careful.sh` allows 250% of a processor in total, and four machines with four processors each wanted 16. With one processor for each machine all four finish in 1.4 s, with two in 2.7 s.
- The first three failure runs waited for the full time limit, because `qemu.sh` only knew `end of run` as an end. It now also stops at `Nothing is started`.
- My comment named table 7.6 for the kinds of memory. It is table 7.10 in UEFI 2.10.

### What I learned
- UEFI 2.10, section 7.4.6: "A UEFI OS loader should not make calls to any boot service function other than Memory Allocation Services after the first call to ExitBootServices()." The loader now sets `leaving` before that call, and `say()` prints nothing afterwards.
- The firmware chooses where the kernel goes, and it differs from run to run on the same virtual machine: `1c1dc000` and `1c1de000`.
- The memory that the loader allocates is marked "free for general use" in the final map. Without the list of used ranges in the boot record the nucleus would hand out its own stack. That is the subject of step 2.

### What was tricky to build
- **The instruction after `mov %cr3`.** I left out the low addresses on purpose. The log then ends with the loader's last line and QEMU exits, because the machine wanted to reset: the fetch fails, the firmware's table of handlers is at a low address too, and the third failure in a row resets the processor. There is no message at all. The lab uses this as an experiment.
- **One memory map for two purposes.** The tables need the map, and allocating the tables changes it. This is only safe because an allocation changes how memory is divided and not where memory exists.

### What warrants a second pair of eyes
- `build_tables()` maps the first 4 GiB completely in the firmware's set, including device registers, with ordinary caching. The processor's memory type registers should overrule that for devices. On the laptop this is untested.
- `image_check()` is the only guard between a damaged file and a wild jump.

### What should be done in the future
- Try `ExitBootServices` with an outdated key. No run has needed the second attempt, so that path is untested.
- The laptop has no serial port. Until the crash record exists, a kernel there is silent.

### Code review instructions
- Read `boot/bootinfo.h`, then `efi_main()` in `boot/uefi/main.c` from top to bottom, then `map()` in `boot/image.c`.
- `tools/build.sh && tools/qemu.sh && tests/run.sh`

### Technical details
- Translation of `ffffffff80001218`, read with `tools/ask-qemu`: CR3 `1bfdd000`, entries 511, 510, 0 and 1 are `1bfde023`, `1bfdf023`, `1bfe0023` and `800000001c1dd021`; the bytes at `1c1dd218` are the build ID.
- Citations checked in the PDFs of the earlier project's `reference/manuals/`: UEFI 2.10 (7.2, 7.4.6, 8.2, 8.5.1, 9.1, 12.4, 13.4, 13.5) and Intel SDM 325462-093US, volume 3A (2.2.1, 5.5).

## Step 2: The nucleus knows which frames are free, and can tell when the list is wrong

The nucleus now takes over the processor's control registers, builds a list of free frames from the firmware's map and the boot
record, and compares the list with its own page tables. The comparison is the interesting part. The design asked for a test
that catches a missing reservation, but a list does not show what is missing from it. The page tables are a second source
that was produced in a different way.

I also drew a wrong conclusion from an experiment, for a few minutes, because my own tool reported success for a machine that
had reset itself. The tool is fixed and the mistake is part of lab 2.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** Step 2 of the design: boot record, free frames and a workstation test for a missing reservation.
**Inferred user intent:** Memory code that can be trusted and understood before anything is built on it.
**Commit (code):** the commit that adds this entry, tag `lab-02`

### What I did
- `arch/x86_64/processor.c`: `processor_start()` writes EFER, CR3, CR4 and CR0 completely.
- `nucleus/memory/frames.{h,c}`: one bit for each frame; `frames_start`, `frames_agree`, `frame_take`, `frame_give`.
- `nucleus/trials.c`: `trial=memory` takes every free frame, writes its address into it and reads all of them back.
- `tests/memory.c`: the same source on the workstation, with a block of 64 MiB as the machine's memory, the real `nucleus.elf` and real page tables; compiled with the address and undefined-behaviour checkers.
- Moved `build_tables()` from the loader to `boot/image.c`, because the test and later the monitor need it, and the constants of page-table entries to `arch/x86_64/paging.h`.
- `tools/ask-qemu` waits for the machine, for at most 10 seconds. `tools/qemu.sh` fails if the machine resets itself.
- `handbook/02-which-memory-is-free.md`.

### Why
- **Bits and not a chain of free frames.** A chain cannot say whether a frame is free, so it cannot notice a frame that is given back twice, and a late write destroys it.
- **Everything starts as taken.** What nobody mentions stays closed.
- **Whole registers.** Reading a register and changing one bit keeps what the firmware set, and the kernel can depend on it without anybody noticing.

### What worked
- 120,713 of 126,816 frames are free with 512 MiB and 4 processors. I read the firmware's 134 ranges out of the running machine and calculated the number by hand: 121,284 by type, minus 18 (record), 16 (stack), 512 (tables), 20 (image), 4 (the bits) and 1 (address 0).
- Each of the four missing entries is caught and named, on the workstation. With the stack's entry removed from the loader, the nucleus on the machine refuses to go on.

### What didn't work
- **I called an experiment passed that had failed.** Without the stack's reservation and without the check, I let the trial fill whole frames. The log ended with `trial memory: 120729 of 120729 frames kept what was written`, and `qemu.sh` returned 0. The line `nucleus: end of run` was missing: the trial had overwritten its own return address, and the machine reset. I noticed it only when I wanted to look at the overwritten stack and there was no machine to look into.
- That second look hung for 120 seconds, because my shell loop waited without a limit for a line that never came.
- `tests/memory.c` first failed to compile: `call to undeclared library function 'strstr'`.
- By hand I first got 120,716 and not 120,713. I had counted one page for the bits; 15,852 bytes need four.

### What I learned
- With the short version of the trial (16 bytes for each frame) the machine really does pass while its stack is free. The stack is used from the end of a page and the trial writes at its beginning. A test that covers all frames can still not touch the mistake.
- A run that ends without its last line has failed, whatever the lines before it say.
- The number of free frames depends on the number of processors: 120,738 with one, 120,713 with four. The firmware reserves memory for each.

### What was tricky to build
- **The place for the bits.** They are written before anything is marked, so the search for their place has to step around the used ranges itself. `beside_used()` starts again from the first range after each step, because moving past one range can lead into another that comes earlier in the list.
- **Addresses in the upper half.** While walking the tables, bits 48 to 63 of an address have to repeat bit 47. Without that, no address is at or above `IMAGE_BASE` and the comparison silently checks only the tables.

### What warrants a second pair of eyes
- `frames_agree()` cannot see a missing entry for memory that is only reachable through the direct map. The boot record and the memory map have lines of their own; the settings page lies in the same allocation as the record.
- `processor_start()` clears bits of CR4 that the firmware had set (machine check, debugging extensions, SSE). Machine check comes back with the fault handlers in step 3.

### What should be done in the future
- Look at the laptop's memory map with this code before trusting it there.
- Frames are handed out with their old contents. Whoever gives one to a program has to clear it (M3).

### Code review instructions
- `frames_start()` and `table_agrees()` in `nucleus/memory/frames.c`, then `machine()` and `one_is_missing()` in `tests/memory.c`.
- `tools/build.sh && tests/run.sh`

### Technical details
- With the stack's entry missing: `nucleus: the page at 1c1ef000 is in use as the kernel's stack, but the boot record calls it free. I stop here.`
- CR0 is `80010033`, EFER is `d00`. SDM volume 3A, sections 2.2.1 and 2.5.

## Step 3: The nucleus says what went wrong, and at which line

The nucleus now has its own tables for traps. A report names the exception, for a page fault also what was tried and why it
failed, the registers and the callers. `tools/where` turns the addresses into functions and lines, with the symbols of exactly
the build that crashed.

Two of the seven instructions that I had planted to fail did not behave as planned at first. Both times the compiler was the
reason, and both times the report looked harmless.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** Step 3 of the design: handlers for all exceptions, and a planted fault whose address names its line.
**Inferred user intent:** Never again a machine that restarts without a word.
**Commit (code):** 91ce907 — "Report every exception with its cause, its callers and its line", tag `lab-03`

### What I did
- `arch/x86_64/traps.{h,S,c}`: 256 entries of 16 bytes, one `struct trap`, own GDT, task state segment and IDT, and own stacks for double fault, NMI and machine check.
- `nucleus/faults.c`: the report, and the chain of callers with a check at each step.
- `nucleus/trials.c`: `null`, `constant`, `data`, `divide`, `address`, `stack`, `breakpoint`, each with a comment `planted: NAME`.
- `tools/where`, and `tools/build.sh` keeps each build's symbols as `out/symbols/BUILD.elf`.
- `handbook/03-when-an-instruction-fails.md`.

### Why
- **An own GDT before anything else.** The register dump of step 1 showed `CS=0038`, a segment of the firmware. Its table lies in memory that our list calls free, and the memory trial had already overwritten it. The processor works with a copy until the next trap.
- **All 256 entries, not only 32.** A device that interrupts us unexpectedly is reported, too.
- **The test compares line numbers.** It looks for `planted: null` in the source and for the same line in the output of `tools/where`, so it stays right when the file changes.

### What worked
- All seven trials. The full stack is reported as such: a double fault whose untranslatable address lies in the page that is left out below the stack.
- I read the 22 values of `struct trap` out of the stopped machine and found each one where the structure says.

### What didn't work
- `trial=divide` went on as if nothing had happened: `nucleus: end of run`. The assembly statement was not `volatile`, its result was unused, and the compiler left it out.
- `trial=data` named the wrong caller. The compiler had replaced the call at the end of `trial_data` by a jump, and the chain of callers only knows functions that have saved RBP. Now the kernel is compiled with `-fno-optimize-sibling-calls`, and for a failed fetch the report takes the first caller from the top of the stack.
- `traps.S` and `traps.c` both became `traps.o`, and the linker said `duplicate symbol: traps_start`.
- The build went on after a compile error, because the error happened inside `$(…)` in an argument. The object lists are variables now, whose assignment ends the script.
- I had named section 8.7 for the task state segment. In 325462-093US it is 10.7.
- Twelve machines at the same time took 12 seconds, three at a time 6.

### What I learned
- A fault that is not reported looks exactly like a fault that did not happen. Every trial needs a check that expects something, not only the absence of an error.

### What was tricky to build
- **Stack alignment.** The processor aligns the stack to 16 bytes and pushes 5 values. With the error code, the number and 15 registers that makes 22, which is even, so the call of `trap()` has the alignment that the compiler expects. One value more or less would break it.
- **Loading the code segment** needs a far return with a made-up return address.

### What warrants a second pair of eyes
- `find_callers()` reads the stack of a broken program. It accepts only addresses inside the first stack; callers on one of the extra stacks are not followed.
- The task state segment and the IDT exist once. A second processor needs a task state segment of its own (M3).

### What should be done in the future
- A machine check has never been tried.

### Code review instructions
- `arch/x86_64/traps.S`, then `traps_start()`, then `trap()`.
- `tests/run.sh null constant data divide address stack breakpoint`

### Technical details
- SDM volume 3A: table 7-1, sections 5.7, 7.14.1, 7.14.2, 7.14.5, 10.7. IDT entry 14: `000800f0 80008e00 ffffffff 00000000`.

## Step 4: The record survives the restart

The nucleus stores 504 bytes in a firmware variable and restarts the machine. The loader prints them at the next start, appends
them to `crashes.txt` on the card and erases them. This is the demonstration that milestone M1 asks for, in QEMU.

It worked at the first attempt with a simple crash. The time went into the crashes that are not simple: a full stack, a kernel
that crashes at every start, a damaged record. And into my own tests, which passed and failed alternately.

### Prompt Context
**User prompt (verbatim):** see Step 1. Also, during this step: "you can look at the f12 code ofc if you have issues, since it is working pretty dang well for its naive approach" and "or linux sources too"; and "let me know when I can follow along in my browser, btw"
**Assistant interpretation:** Step 4 of the design: store the crash, reset, and have the loader print it.
**Inferred user intent:** Know why the laptop crashed although nobody was watching and it has no serial port.
**Commit (code):** 2a42952 — "Store the record of a crash in the firmware and report it after the restart", tag `lab-04`

### What I did
- `boot/crash.{h,c}`: the record, its checksum and its text, compiled into both programs.
- `nucleus/faults.c`: fills in the record, changes the stack and the page tables, calls `SetVariable` and `ResetSystem`.
- `arch/x86_64/processor.c`: `processor_for_firmware()` and `processor_reset()`.
- `boot/uefi/main.c`: `count_boots()`, `report_crash()`, and it starts nothing after three crashes in a row.
- `tests/crash.c`: each of 4,032 single wrong bits is noticed.
- `handbook/04-a-record-that-survives.md`. All answers to the experiments of labs 2 to 4 were checked with real runs.

### Why
- **The end of the log instead of 16 trace events.** The design asked for trace events, but there is no trace yet. 199 characters of log say more today. The trace comes with M2 or M3, and the record has a version number.
- **A stack of its own for storing.** The firmware may ask for 4 KiB. A page fault can happen when less than that is left.
- **Three crashes in a row, counted in the record itself.** No further variable is needed, and erasing the record starts the count again.
- **Print, then append, then erase.** If the power fails in between, a report comes twice but is never lost.

### What worked
- `trial=null`, `trial=stack` and `trial=null repeat=yes`, and a normal start after the third crash.
- An old report, looked up after the source had changed by ten lines, still names line 35, because the symbols belong to the build.

### What didn't work
- **Tests that depended on the test before.** Four trials stopped at the line `the machine restarts` to save time. That left the record in the simulated flash chip. The next run of the same test found it, skipped its trial, and waited for 20 seconds. So each test passed and failed alternately, and my first run of them was green. Now each boot in a test begins with new firmware variables.
- I had explained the longer times with the second boot of each trial and "optimized" that. The measurement showed otherwise: `21246 ms  tests/run.sh data`, against 755 ms for a start.
- `[: Illegal number:` and `arithmetic expression: expecting EOF: "0 0 + 1"` in `qemu.sh`: `grep -c` prints 0 and also fails when it finds nothing, so my `|| echo 0` added a second zero.

### What I learned
- UEFI 2.10, section 2.3.4, asks for more than page tables: the SSE state has to be enabled, with `037f` and `1f80` as control words. Devloop's kernel already ran with SSE enabled, so its code does not show this.
- With `trial=stack` the change to another stack makes no difference, because the double fault already has one. It matters for a page fault with little room left.

### What was tricky to build
- **The order in `trap()`.** The record is filled in and printed before the page tables change, because the log lies at an address that both sets have, but a fault in the firmware would end everything.
- **Which start is a silent restart?** `qemu.sh` compares how often the loader started a kernel with how often it reported a crash.

### What warrants a second pair of eyes
- `processor_for_firmware()`: on the laptop the firmware's code may touch addresses that our tables do not map. We map the first 4 GiB and all memory above.
- `count_boots()` writes the flash chip at every start. That is one small write for each start.

### What should be done in the future
- Try it on the laptop (step 6).
- Trace events in the record, when there is a trace.

### Code review instructions
- `trap()` and `store_and_restart()` in `nucleus/faults.c`, then `report_crash()` in `boot/uefi/main.c`.
- `tests/run.sh null stack repeat record`

### Technical details
- `sizeof(struct crash)` is 504. The variables are `GlimmungCrash` and `GlimmungBoots`, owner `5b454e1a-5adf-4bd5-9874-89d7525ad923`.
- From devloop: `kernel/kmain.c:185-333` at `1dfb6179049a`.

## Step 5: A card for the laptop, tried as an image

`tools/make-card` writes the partitions that GLIM-MONITOR design 02 asks for, copies the files and puts the mark into the debug
partition. An image made this way starts in QEMU from a USB card reader, crashes and reports. No real card was written, because
there is none yet.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** Step 5 of the design, as far as it goes without a card.
**Inferred user intent:** Have everything ready for the moment when the laptop is free.
**Commit (code):** 55259eb — "Prepare a memory card with a boot and a debug partition"

### What I did
- `tools/make-card IMAGE`, `tools/make-card /dev/sdX` and `tools/make-card --check /dev/sdX`; `DISK=FILE tools/qemu.sh`.
- `tests/run.sh card refuse`.

### Why
- **`--check` reads only `/sys` and `/proc`.** So the refusals can be tested with this computer's own disks, without a path that leads to writing.
- **Linux learns about the partitions at the end** (`--no-reread --no-tell-kernel`). Otherwise the desktop might mount them while we write.

### What worked
- The image starts from a GPT in a USB reader, and `crashes.txt` is on its boot partition afterwards.
- All disks of this computer, their partitions, `/dev/null` and a file that is not ours are refused.

### What didn't work
- `cp: README.md`: this repository has none. The test then created an image under that name, and `cmp` failed.
- The suite took 25 seconds. `refuse` started Python for each of 60 loop devices, and `card` prepared the card twice. The runner now prints the time of each test.

### What I learned
- The simulated firmware starts from GPT on a USB card reader. The laptop's firmware is still an open question.

### What warrants a second pair of eyes
- `objection()` in `tools/make-card`, before anybody uses it on a real card. A card reader that says `removable = 0` would be refused, which is the safe direction.

### What should be done in the future
- Step 6 on the laptop, with a new card of at least 16 GB.

### Code review instructions
- `objection()` and `confirm()` first, then `write()`.

### Technical details
- Boot partition at 1 MiB with 1 GiB, debug partition of 8 GiB behind it, an image file of 10 GiB that uses 1.2 MiB on disk.

## Step 6: A folder for each lab, and a reader who has to rebuild it

`tools/lab N FOLDER` prepares a folder in which somebody can work through a lab: the source as the lab before has left it, with the
headers, tests and tools of this one. A student model reads each new lab with exactly these headers.

### Prompt Context
**User prompt (verbatim):** see Step 1
**Assistant interpretation:** Prepare the end of the handbook, where a small model rebuilds everything alone.
**Inferred user intent:** A course that works without us.
**Commit (code):** see `git log tools/lab`

### What I did
- `tools/lab`, and `scripts/01-student-reads-a-lab.sh` gives the student the headers that changed with the lab.
- Labs 1 and 5 to 9 corrected after these readings.

### Why
- **Headers are given.** They say what the parts expect of each other. Without them everybody would have to guess the same names as we did, and the tests would not fit.

### What worked
- The same question in every reading, "could you write that code now?", finds missing contracts. A general question for clarity did not.

### What didn't work
- Labs 7 to 9 each left out in "Building it" what stood only in the answers: 30 and 40 seconds, 1.5 seconds without an answer, which adapter's address.

### What I learned
- The answers at the end of a lab are where I explained a rule for the first time. Now I look there for what the steps are missing.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The rule in `tools/lab` for which files are given.

### What should be done in the future
- The complete run of the small model through all labs.

### Code review instructions
- `tools/lab 3 /tmp/lab-3`

### Technical details
- N/A

## Step 6: The rehearsal for the laptop finds a crash that nobody had planted

The card for the first run was ready, and the whole way was tried once more with several processors, because the laptop has them. The planted crash was reported. Then every following start crashed by itself, and after the third one the loader gave up. On the laptop this would have looked like a mistake of the hardware.

### Prompt Context
**User prompt (verbatim):** "Ok, what would you do?"
**Assistant interpretation:** Choose the next step and prepare it: milestone 1 on the laptop.
**Inferred user intent:** Progress on what matters most, with as little of their own time as possible.
**Commit (code):** the one that adds this step

### What I did
- `make-card` takes settings, so that `trial=null` is on the card. `playbooks/01-first-run-on-the-laptop.md`.
- `alarm_ready()` in `nucleus/execution/process.c`, and the test `crash_many`.

### Why
- Without a trial on the card, the laptop would start a nucleus that shows nothing.

### What worked
- Afterwards, with eight processors and 4 GiB: one planted crash, its report, and "end of run".

### What didn't work
- `nucleus: general protection fault at ffffffff800011a6`, in `write_msr`, called from `processor_launch`. The first processor sent a message to the second one through an interrupt controller that it had not switched on. Only `process_first()` did that, and it is skipped after a trial and after a crash.
- `tools/qemu.sh` ended with 0, because "Nothing is started" counts as an end. I noticed the crash only by reading the log.

### What I learned
- The tests use one processor to spare this computer. So no test had a crash and several processors. The mistake is older than the merge of AArch64.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- Other paths that only programs prepare, and that a start without programs uses.

### What should be done in the future
- The run itself.

### Code review instructions
- `SHORT=1 tools/careful.sh tests/run.sh crash_many`

### Technical details
- N/A
