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
