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
