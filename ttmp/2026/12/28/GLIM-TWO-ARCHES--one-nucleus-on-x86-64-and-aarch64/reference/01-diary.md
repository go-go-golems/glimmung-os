---
Title: Diary
Ticket: GLIM-TWO-ARCHES
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://tools/aarch64/build.py
      Note: The checks that came from wrong turns
    - Path: repo://tools/aarch64/qemu.sh
      Note: Start the Arm nucleus
ExternalSources: []
Summary: How pull request 1 was reviewed, merged and extended to programs on AArch64, with every wrong turn.
LastUpdated: 2026-12-28T20:30:00-05:00
WhatFor: Find out why something is as it is, and what was tried before.
WhenToUse: Before changing arch/, boot/virt/ or the Arm tools.
---

# Diary

## Goal

Review pull request 1, repair what is wrong in it, merge it, and make a second track of it: the same nucleus on x86-64 and on AArch64, in source and in documents.

## Step 1: Read the pull request, and try the merge

The branch had 20 commits, 74 files and 6,400 lines. It starts a nucleus on QEMU's machine "virt", checks its own page tables, reports faults, and lets a second kernel look on. I read all of its source, ran its own checks, and merged it into a copy of `main` to see what happens.

It merged without a conflict and did not link. That decided the shape of all the work after it.

### Prompt Context
**User prompt (verbatim):** "We have a PR up , i would like you to review and then address the issues (our colleague has left), and then merge it into our setup, rewriting documents (or writing them!) to make a parallel x86/aarch64 track. that would be sick. Create a new docmgr ticket, Create  a detailed analysis / design / implementation guide that is for a new intern, explaining all the parts of the system needed to understand what it is, with prose paragraphs and bullet point sand pseudocode and diagrams and api references and file references. It should be very clear and technical. Store in the ticket and the nupload to remarkable. (review with deepsee). Then implement, commit at appropriate intervals and keep a detailed diary as you work (using the diary format from the skill) and then w write a detailed project report for the obsidian vault as a deep dive technical analysis blog post using a textbook writing style (no analogies, see skill). Commit and push the bsidian vault when done (go-go-parc vault).    (review with deepseek)"
**Assistant interpretation:** Review, repair and merge; both processors as equal tracks in code and documents; a guide, a diary and a report, the two texts read by DeepSeek.
**Inferred user intent:** The colleague's work must not rot in a branch, and whoever comes next must be able to go on with it.
**Commit (code):** e7b6ad4 — "Merge pull request 1: the first AArch64 kernel and its independent monitor"

### What I did
- Read `arch/aarch64`, `monitor/aarch64`, `tools/aarch64` and the shared changes, and the nucleus of `main`.
- Unpacked QEMU 8.2.2 for Arm from Ubuntu's packages into `out/arm-sim`, because this computer has none and I am not root. It is now `tools/aarch64/get-qemu.sh`.
- Ran the 28 machines and 31 checks of the branch: all passed, with `CROSS_COMPILE=llvm-` instead of GNU binutils.
- `scripts/01-review.sh`: DeepSeek 4.1 Flash read the branch in parts.

### Why
- The nucleus of `main` depends on the processor in few places: entries of page tables, the registers of a call, the alarm, the start of a processor. So I decided to bring its programs to AArch64, and not only to add empty functions until it links.

### What worked
- The separation in `main` between the nucleus and `arch/x86_64` was good enough that a list of nine headers covers it.

### What didn't work
- `ld.lld: error: undefined symbol: process_first`, and `nucleus_lock`, `processors_start`, `processes_run`.
- The first answer about the boot code broke off: `OpenAI Responses stream ended before a terminal response event`. I split that part in two and asked again.

### What I learned
- The worst mistake cannot be tested here: processor 0 waits, without caches, for a word that the monitor writes into its cache. DeepSeek found the same one independently.
- Five of its other findings were wrong. The list with reasons is in the guide, section 4.

### What was tricky to build
- N/A: nothing was built yet.

### What warrants a second pair of eyes
- The list of findings that I rejected.

### What should be done in the future
- N/A

### Code review instructions
- `sources/review-*.txt`, then section 4 of the guide.

### Technical details
- Merge base 143948a, branch 4a0c7cd, `main` 260e1c1.

## Step 2: One agreement, with x86-64 alone behind it

Before any Arm code changed, all shared source went behind `arch/*.h`, and only x86-64 was compiled. Whatever failed now had to be the new headers.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Repair the structure before adding to it.
**Inferred user intent:** Two tracks that do not drift apart.
**Commit (code):** 59bb7d9 — "Run programs on AArch64: one contract for the processor, and no #if elsewhere"

### What I did
- Nine headers in `arch/`; `page_entry()` and `entry_rights()` instead of bits; `call_value()` instead of RDI; `processor_begin()` instead of the launch code in `process.c`.
- `nucleus/x86_64/` for the trials and the check of the page tables.
- The text of a crash is divided: `boot/crash.c` is shared, `traps_text.c` knows the registers.

### Why
- See the guide, section 6.

### What worked
- All x86-64 tests on `uu` except `history` and `page`, which need programs that `uu` lacks. Both passed here.

### What didn't work
- N/A

### What I learned
- The nucleus recognized a waiting program by the number of its call in RAX. That only works if the number and the answer share a register and are never equal. `wait_look()` returns it now.

### What was tricky to build
- `table_entry()` first gave every table the right "programs may come here", also those of the nucleus. No page would have been open, because the last entry decides, but one protection of two would have been gone. It has an argument for that now.

### What warrants a second pair of eyes
- `nucleus/memory/space.c`: is each entry the same as before on x86-64?

### What should be done in the future
- `lib/usb`, `lib/net` and `monitor/` include `arch/cpu.h` or `arch/x86_64/…`. The monitor for x86-64 stays that way on purpose.

### Code review instructions
- `git diff e7b6ad4 59bb7d9 -- nucleus lib arch/x86_64`, then `tools/far.sh tests/run.sh`.

### Technical details
- N/A

## Step 3: AArch64 starts, after five wrong turns

The processor's half was written in one go: traps from programs, the second root for their addresses, the alarm, up to four processors. It compiled soon and then said nothing at all for a while.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** The merged nucleus has to run on Arm.
**Inferred user intent:** (see Step 1)
**Commit (code):** 59bb7d9

### What I did
- `arch/aarch64/*`, `boot/virt/*`, `nucleus/aarch64/*`, and `tools/aarch64/qemu.sh`, the counterpart of `tools/qemu.sh`.

### Why
- `boot/virt` is a folder of its own because it is a loader. It only lies in the same file as the nucleus.

### What worked
- After the last of the five, `trial=memory` ran. Then `trouble`, `turns`, `fates`, `wrong`, `thousand` and `replace` each passed at their first start.

### What didn't work
1. **Silence.** QEMU's `-d int` showed `Prefetch Abort … ELR 0x40080038`. The linker had put `tables.S` before the header of the file, because both used the section `.text.boot`. `kernel.ld` now asserts that `_start` is the beginning.
2. **The simulator could not be ended.** A guest that faults in a loop keeps it from hearing TERM, and with `-serial stdio` it waited for my terminal. `qemu.sh` uses a file, and KILL.
3. **`ESR 0x7`, a trap for fractions, in `put()`.** The programs and the kernel were compiled into the same folder under the same names, so the kernel got the `base.o` of the programs. The names say now whose they are.
4. **The build took more than 40 seconds and looked as if it hung.** `llvm-addr2line` asked Ubuntu's server `DEBUGINFOD_URLS` about our kernel, once for each address. `tools/where` has a comment about exactly this. I had read it earlier on the same day. Now 1.4 s.
5. **`Data Abort … FAR 0xffffffff800b5000` in `put_char()`.** `struct text t = { settings, … }` took the address from a constant that the linker had filled in, before that address is valid. The comment at the top of the same file warns of it. `check_early()` in `build.py` refuses such files now.

### What I learned
- Two of the five were written down already, one by us and one by me. A comment did not prevent either. Both are checks now.

### What was tricky to build
- `SP_EL1` points to the record of the program while it runs. So the entry from EL0 needs no free register. The entry from EL1 does, and uses `TPIDRRO_EL0`, which a program can read. It is erased again at once.

### What warrants a second pair of eyes
- `arch/aarch64/traps.S`, `tables_use()`, and everything with `dc` or `ic` in it. The simulator cannot show a mistake there.

### What should be done in the future
- KVM on an Arm computer.

### Code review instructions
- `tools/aarch64/qemu.sh demo=trouble`, with `arch/aarch64/traps.S` and `arch/aarch64/traps.c` beside it.

### Technical details
- `replace` with four processors did not end within 30 s. It was slow and not stuck: QMP showed 15,769, 21,420 and 28,105 events at intervals of 1.5 s, and all processors waiting for the lock. It ended well after two minutes: 100,000 answers, 1,151 µs each.

## Step 4: The checks, and an old mistake in one of them

The harness of the pull request read the old report and a smaller structure. It was adapted, made parallel, and improved where the review had found holes.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Both tracks need tests that somebody runs.
**Inferred user intent:** (see Step 1)
**Commit (code):** cd12656 — "Test both processors with one script, and run JavaScript on Arm"

### What I did
- `tests/run.sh`: `arm_labs`, `arm_programs`, `arm_replace`, `arm_many`, `one_place`.
- `run.py` starts several machines at once and asks until the processors rest. 2 s for 28 machines.
- QuickJS for AArch64: it compiled without a change, and `demo=js` was good at its first start.

### Why
- QuickJS was not planned. It took half a minute to find out that it compiles.

### What worked
- The nucleus's file was the same, byte for byte, with and without QuickJS in the bundle.

### What didn't work
- `machine_check` (x86-64) failed in a run on `uu`. I believed at first that I had broken it. In 17 immediate repetitions it failed 8 times, and on `main` before the merge 4 times in 13. It took the log of the run before for its own. Removing the log was not enough (3 of 14): the old simulator could still be listening. Removing the folder was: 25 of 25.
- `page` failed once in five runs here, with one `ERR_EMPTY_RESPONSE`, while other simulators ran. Alone it passed three times. I did not look further.

### What I learned
- A test that fails after a change need not have been broken by it. Repeating it on the old revision answered that in a minute.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- `arm_many` leaves out `turns` and `replace`. The first measures times, the second takes two minutes.

### What should be done in the future
- A simulator for Arm on `uu`, so that `far.sh` can run these as well.

### Code review instructions
- `SHORT=1 tools/careful.sh tests/run.sh one_place arm_labs arm_programs arm_replace arm_many` (one minute).

### Technical details
- `sources/x86-tests.txt`: 66 passed. The six that failed there need the simulator for Arm, a browser or sqlite3. They passed here.

## Step 5: The documents

The nine Arm chapters quoted addresses, counts and log lines of the older kernel. A reader who compares would have found nothing equal. Everything quoted comes from a run of the merged kernel now.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Two tracks in the documents: what is shared is said once, and each processor has its own chapters.
**Inferred user intent:** (see Step 1)
**Commit (code):** see `git log -- handbook arch/README.md`

### What I did
- `arch/README.md`: the agreement. `handbook/aarch64/programs.md`: a new chapter. Both READMEs, the porting guide, `AGENTS.md`, the roadmap, GLIM-ARM64.
- The guide of this ticket, read by DeepSeek as a newcomer (`scripts/02-newcomer.sh`).

### Why
- The labs for x86-64 show the source at the end of each lab, by a tag. They stay as they are.

### What worked
- A script checked every relative link.

### What didn't work
- DeepSeek's first answer to the guide was a call of a tool that it does not have. The prompt says now that there are none.

### What I learned
- N/A

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The claims in section 8 of the guide: what was seen, and what was not.

### What should be done in the future
- See the open tasks.

### Code review instructions
- Read `arch/README.md` first.

### Technical details
- N/A

## Step 6: The guide and the report, read by a newcomer

DeepSeek read both texts without any other knowledge. Its account of what they say was right in the main points, and it named the places where it had to guess. Each was repaired at the first place where the reader needs the word or the step.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Two texts, each read once by DeepSeek before it is published.
**Inferred user intent:** Somebody who is new can go on with this.
**Commit (code):** see `git log -- reports/10-the-same-kernel-on-another-processor.md`

### What I did
- Guide: a normal call before the mistake, a table of words, visibility and order of memory, an example with two addresses, what is true and was left.
- Report 10, also in the vault. The guide is on the reMarkable in `/ai/2026/12/28/GLIM-TWO-ARCHES`; the Second Edition is the present one.

### Why
- The first edition of the guide was uploaded before the section "True, and left as it is" existed. I did not overwrite it.

### What worked
- Trying every experiment before publishing it.

### What didn't work
- **My own experiment had another result than I had written.** Without `PTE_READ_ONLY` I expected that the program which writes to its own code goes on. In fact `init` fails at its first instruction (`trap 14 at 404970, address 404970`), because the processor refuses to run any page that can be written.

### What I learned
- The reviewer doubted that the two checks of the build work, since no text showed it. I put both mistakes back: `check_early` and `one_place` each noticed theirs.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The statement in the report that about half of DeepSeek's "certain" findings were right: 8 of 15 by my count.

### What should be done in the future
- The open tasks of this ticket. The first is KVM on an Arm computer.

### Code review instructions
- `sources/newcomer-guide.txt` and `sources/newcomer-report.txt` beside the texts.

### Technical details
- QEMU's `-d int` for `demo=trouble`: class 0x24 four times and 0x18 twice, as in the table of the report.

## Step 7: The first run on an Arm processor

Manuel has an Arm computer, `n16`, and let me use it. The kernels were built here. Only QEMU was missing there, and it was unpacked into a folder. The two-kernel trial, from which I had expected the first failure, passed at once. The start with programs did not.

### Prompt Context
**User prompt (verbatim):** "you can run ssh and do whatever over there"
**Assistant interpretation:** Run the Arm track under KVM on n16.
**Inferred user intent:** Know whether the port works outside of an emulator.
**Commit (code):** the one that adds this step

### What I did
- `~/glimmung-kvm` on n16: kernels, tools, and QEMU 10.2.1 from Ubuntu's packages. Nothing is installed.
- Pinned each machine to one kind of core, because the two kinds differ.

### Why
- Everything about interrupts, page tables and order of memory had only been seen in an emulator.

### What worked
- After one repair, all 28 lab machines, six demonstrations with 1 and 4 processors, and 340 repetitions.

### What didn't work
- `nucleus: machine check at ffffffff80000328, ESR 96000010`: `ldr w10, [x9, #0xc]!` on a register of the GIC. Repaired with `arch/aarch64/device.h`.
- 20 of 120 repetitions of the two-kernel trials: "CPU 1 outside private receive loop". The kernels were right. The harness stopped the machine while the monitor was returning from its last line. It waits for both processors now.

### What I learned
- **My prediction about the caches was wrong.** I had written that KVM would be the first test of the cache repair. Without the repair, 75 of 75 starts worked, because this processor forces the memory of guests to be cached. Taking the repair out was the only way to notice that a pass proves nothing here.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- `nucleus/device/`, `lib/usb/`: `volatile` accesses that will fail in the same way on AArch64 under KVM.

### What should be done in the future
- A start without a hypervisor.

### Code review instructions
- `python3 tools/aarch64/run.py --accel kvm` on an Arm computer.

### Technical details
- Linux 7.0.0-2027-nvidia-bos; its log says "Stage-2 Force Write-Back".
