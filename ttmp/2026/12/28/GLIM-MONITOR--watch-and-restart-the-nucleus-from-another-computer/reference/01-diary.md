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

## Step 4: Find the USB network adapter

The monitor finds the USB controller, asks every device what it is, also behind hubs, and opens the adapter that speaks the
Ethernet Control Model. A pulled plug is noticed within two seconds. This is the state of lab 7.

### Prompt Context
**User prompt (verbatim):** "ok, anyway, lte's go back to the lab, and leave the browser qmeu / CTK self-compile for now". Later during this step: "what happens when I "Resolve" a thread, does it still stay in the page collapsed?"
**Assistant interpretation:** Finish step 4 of the design, and split its lab in two, because USB and TCP together are too much for one.
**Inferred user intent:** Follow the system lab by lab.
**Commit (code):** 551b119 — "Find the USB network adapter and show what arrives at it", tag `lab-07`

### What I did
- `boot/acpi.c` reads the table `MCFG`; the boot record has the new field `pci` (version 3).
- `monitor/pci.c`, `monitor/usb/xhci.c`, `device.c`, `ethernet.c`: new files. The order of the steps at the hardware is from devloop, `kernel/xhci18.c` at 51b1b4a.
- `ethernet_check()` asks the adapter once a second whether it is there.
- The loader measures the processor's clock ten times 2 ms and takes the smallest value.

### Why
- **New files and no port.** devloop's driver serves sound, cameras and storage. The monitor needs one kind of device, and the result should be readable.
- **One recovery for everything: reset the controller and begin again.** This costs 111 ms, or 461 ms behind a hub, and it needs no code for single failures.
- **PCI registers through memory, not through the two I/O ports.** Two kernels would mix up their addresses at those ports.

### What worked
- The first run found the adapter in its second configuration.
- A trace of every order and event gave lab 7 its bytes.

### What didn't work
- Pulling the plug was not noticed at all. QEMU does not report the transfers that were under way.
- `plug` passed for hours and then failed: `monitor: the network adapter is gone` did not come within 5 s. Three machines side by side needed 1.42 s, 3.40 s and 1.06 s for the same thing. The loader had measured its clock once, over 20 ms. Another program had the processor during that time, and all waiting times of that machine were 2.4 times too long. After the change, four machines at once took between 1.02 and 1.43 s.
- My new tests `frame` and `plug` read the log of the previous run and asked before the new machine existed. They now delete it first.
- `restart` of lab 6 demanded 100 looks at `trial_hang`. When the computer was busy, one look came while the nucleus counted its frames, and one before it had announced its processor.
- I wrote `kernel/xhci.c` into the commit message from memory. That file does not exist. Corrected before anything was built on the commit.

### What I learned
- A measurement of time can be too long but never too short. So the smallest of several is right, and the average is wrong.
- `tools/where` took 19 s for one crash report at 1 % processor time. Ubuntu sets `DEBUGINFOD_URLS`, and `llvm-symbolizer` asked `debuginfod.ubuntu.com` about our kernels. Their build IDs left this computer. `tools/where` removes the variable now and takes 0.12 s.

### What was tricky to build
- The mark in the rings, and the context structures that the controller reads. A wrong size gives only "no network adapter is plugged in".

### What warrants a second pair of eyes
- `introduce()` and `look_behind()` in `monitor/usb/device.c`: USB 3 hubs have never been tried.
- `understand()`: it reads what a device says about itself.

### What should be done in the future
- The laptop. Open there: USB 3 hubs, the controller's power state, an IOMMU that the firmware may have left switched on, and USB 3 links that need a warm reset.
- A log line for each device that is not an adapter.

### Code review instructions
- `monitor/usb/xhci.h` first, then `device_ask()`. `tests/run.sh frame plug` at `lab-07`.

### Technical details
- QEMU: configuration registers at `e0000000`, controller at 2.0, its registers at `7000000000`, 8 sockets, contexts of 32 bytes.
- Laptop, from devloop: controller 00:0d.0 `8086:a71e`, 5 sockets, 34 pages of its own; adapters with RTL8153 and RTL8156.

## Step 5: Ask over the network

`tools/glim` asks what runs, holds the nucleus, reads its memory and sends a new one. A changed nucleus runs 2.1 s after saving:
2.0 s for the build and 0.09 s for the replacement. This is the state of lab 8.

### Prompt Context
**User prompt (verbatim):** see Step 4. During this step: "how are things going?", and in the reader, about `serial_write` in lab 1: "where is the serial_write connected? Is the firmware doing that for us?"
**Assistant interpretation:** The rest of step 4 of the design.
**Inferred user intent:** Work on the nucleus from the desk, without restarts.
**Commit (code):** f9073e6 — "Ask the monitor over the network, and restart the nucleus from there"; the upload fix follows with lab 8, tag `lab-08`

### What I did
- `monitor/net/net.c`, `tcp.c`, `http.c`, `monitor/routes.c`, `tools/glim`.
- A key in `glimmung.cfg` for every request except `GET /`. `tools/build.sh` makes it, `tools/make-card` and `tools/qemu.sh` write it.
- The settings `look_after`, `restarts` and `restart_after` of lab 6 are gone.

### Why
- **The monitor only answers.** So it needs no table of neighbours, no router and no name service.
- **The key is in a header of our own.** A page from the internet in the developer's browser cannot add it.
- **What arrives after a gap is thrown away.** The other side sends it again. This saves the code that puts pieces together.

### What worked
- 2,067 rounds of freeze and restart, 4,134 requests, none failed, the slowest took 67 ms.
- 12 MB in both directions with every 200th message lost.

### What didn't work
- Each request took 502 ms. QEMU's main loop slept and did not see a new connection. A filter whose timer rings every millisecond brought it to 4 ms, without any other change. It is in `tools/qemu.sh`.
- `lossy` failed sometimes. The capture showed a request at 24.199 s and our RST at 34.204 s: we had given up after 10 s, while QEMU was still doubling its waiting time. Now 30 s.
- That change broke something else, which I found only while writing the answers of lab 8. An upload was forgotten after 20 s, its connection only after 30. A second upload could have been written into the same room. Now the last byte counts, and 40 s. The new test `busy` sends two at once.
- `repair` took between 9 and 46 s. `glim` asked before the network was there, and QEMU repeats a lost first message after 6 and 18 s. `glim` now asks `GET /` every second until somebody answers. Since then it takes 9 s.

### What I learned
- A number that is always the same, like 502 ms, comes from a timer.
- Two limits in two files can depend on each other. A comment that says so does not stop anybody from changing one of them.

### What was tricky to build
- The window of 0, and that SYN and FIN count as bytes.

### What warrants a second pair of eyes
- `take_confirmation()` and `send_more()` in `monitor/net/tcp.c`.
- `answer_echo()` has never run. QEMU's network passes no ping on.

### What should be done in the future
- The page at `GET /`.
- Ping and the time for a request on the laptop.

### Code review instructions
- `monitor/net/tcp.h`, then the table of routes at the end of `monitor/routes.c`.
- `tests/run.sh key busy repair restart hang plug lossy large`

### Technical details
- With every third message lost, fetching 28,680 bytes takes 1.5 s. Sending them had not ended after 12 s, because we keep nothing after a gap.

## Step 6: A page for the browser

`tools/glim open` shows the monitor's own page: a sentence that says what the nucleus does, the log, where each processor stands, and
the memory behind any name or address. Freeze, continue, start again and send a new nucleus from there. This is lab 9.

### Prompt Context
**User prompt (verbatim):** "Once the HTTP is in, also make a great looking minimalist but effective, nice subtle palette, for the developer UI." (from the long message of the first day of M2)
**Assistant interpretation:** One page, served by the monitor itself, in the reader's colours. Nothing to install and nothing to build.
**Inferred user intent:** Watch the nucleus while working on it, and enjoy looking at it.
**Commit (code):** 4cb7060 — "Serve a page for the browser: what the nucleus does, in one sentence", and 8be7630 — "Let the page restart the machine, and begin its log again", tag `lab-09`

### What I did
- `monitor/page/`: `page.html`, `page.css`, `page.js` and `colors.css`. `page.S` puts the files into the monitor as they are, with `.incbin`.
- `colors.css` moved there from `reader/`. The reader takes it from the new place, so both have one palette.
- Three more open routes, `glim open`, and `tests/page.mjs`, which goes a developer's way through the page in a browser without a window.
- `tools/browser.mjs` finds that browser for this test and the reader's.

### Why
- **The biggest thing on the page is a sentence**: "The nucleus is held in trial_hang". That is the question with which somebody opens it.
- **Green, amber and red say only what the nucleus does.** Nothing else on the page uses them as decoration.
- **The key comes behind the `#` of the address.** A browser does not send that part. The page removes it from the address and keeps the key in the browser's storage.
- **The log is text, never HTML.** A nucleus that prints `<script>` must not be able to press "Restart machine". A Content-Security-Policy is the second barrier.

### What worked
- All 20 checks of the first version passed in the first run. There are 23 now.

### What didn't work
- The page said `ffffffff80010790 build_id_note + 48308` for the variable `the_log`. `symbol_at()` had only looked at functions and at labels without a kind. A label has no size, so it gave its name to all data behind it. Now variables count, and a label counts only inside its own section and only for code. None of the tests before had asked for the name of a variable.
- The first pictures had a light head on a dark page. The browser had been photographed in the middle of a transition of 0.2 s. The transition had no purpose, so it is gone.
- The crash report stood in a box of its own. Its reason was also in the head, its callers at the processors and all of it in the log. The box is gone.

- After a restart of the machine the new log stood below the old one, 18 lines instead of 7. The page expected a shorter running time than before. In a trial for lab 9 the old machine had been on for 3.6 s and the new one for 3.7 when the page reached it. Now the boot number counts.
- "Restart machine" switched the simulated machine off. `tools/qemu.sh` ends a machine that restarts without a crash record, because that is how a silent crash looks. The monitor now writes `somebody asks for a restart of the machine`, and the script counts these lines.

### What I learned
- The checks could not see the first three. I found them by looking at the pictures. The last two came out when I ran the experiments of lab 9 myself, before writing down their answers.

### What was tricky to build
- An address in the log belongs to the build that wrote the line. The page notes the build of each start and refuses to name an address of another one.

### What warrants a second pair of eyes
- `line()` and `explain()` in `monitor/page/page.js`: the way of foreign text into the page.
- `may_name()` in `boot/symbols.c`.

### What should be done in the future
- The history of step 5 belongs on this page.
- The link to the reader has a fixed address, `127.0.0.1:8767`.

### Code review instructions
- `tests/run.sh page`, with `PICTURES=FOLDER` for pictures.

### Technical details
- The four files have 22,981 bytes. The monitor grew from 65,528 to 86,424.

## Step 7: Two reports, and what writing them found

Two reports for the vault describe the monitor: how it is built and what it does with a nucleus. Their authors ran the examples again and compared our texts with the code. Five of our statements were wrong.

### Prompt Context
**User prompt (verbatim):** "write a vault report on the first part (lab 1-4 I think), then one about the new debug / http kernel, then a third about the monitor. Do a single deepseek review cycle. Launch subagents."
**Assistant interpretation:** Three reports by three helpers at the same time, each read once by the newcomer model and revised once.
**Inferred user intent:** Understand what was built without reading the diaries.
**Commit (docs):** `ea26525` in the vault. Copies are in `reports/`, the model's readings in `sources/`.

### What I did
- I read each report completely and compared its numbers with the diary and the source before the commit.

### Why
- N/A

### What worked
- The model saw a contradiction: a processor without its trap table "never answers", and an NMI without a handler resets the machine. A trial decided it.

### What didn't work
- **With an empty trap table, `freeze` restarts the whole machine.** Lab 6 and `monitor/nucleus.h` said that such a processor does not answer. That is true only if entry 2 still leads somewhere. Replacing the nucleus without `freeze` works in both cases. The texts are corrected. Looking at entry 2 before the NMI is a task now.
- Lab 8 explained the 10 seconds with a lost first message. The committed code never drops that one. QEMU's pauses of 1.35, 2.7, 5.4 and 10.8 s are the reason; the first was seen in a recording, the others are calculated by doubling.
- `tcp.h` said that every n-th message *in each direction* is lost. There is one counter for both.
- `build.sh` said that line numbers are ten times as large as the rest. It is twice.
- Lab 2 gave 15,852 bytes for the bits. They are kept in groups of 64, so it is 15,856.

### What I learned
- Two of our documents contradicted each other for hours, and each was convincing alone. A reader who sees both in one text notices it.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- With `lose=7`, the monitor answers repeated FINs after the end of a connection with several RSTs. The files arrived complete.

### What should be done in the future
- Check entry 2 before the NMI.

### Code review instructions
- `reports/03-…` and `reports/04-…`, beside `sources/newcomer-vault-report-*.md`.

### Technical details
- Only comments changed in the code. All tests ran once more.
