---
Title: One request through Glimmung
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/scripts/01-dependencies.py
      Note: Replays object reachability
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/scripts/02-at-the-cut.py
      Note: Tests receiver loss around a surviving effect
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/edges.txt
      Note: Recorded imports in the local sample
ExternalSources: []
Summary: A small privileged core, a user-mode supervisor and a live replacement lesson.
LastUpdated: 2026-12-27T20:16:15.696094971-05:00
WhatFor: Choose the nucleus boundary before implementing Glimmung.
WhenToUse: Review the first lessons and the evidence behind each decision.
---

# One request through Glimmung

This is the original nucleus study. Use the [system roadmap](02-glimmung-os-roadmap-and-implementation-guide.md) for the current design, implementation order and milestones.

## What should still run when a service fails?

Suppose a client asks a counter to add one. Stop the counter while the client
waits. Can the replacement take the request? Who wakes the client? Can we
see which happened on the laptop, even if the network is down?

I would build Glimmung around this experiment. The **nucleus** is the
privileged code that gives each program private memory, a share of the CPU
and a way to wait for messages. It can take those resources back. A small
ordinary program, `init`, decides which program answers for the counter and
when to replace it. A client keeps the same destination across that change.

**Proposal for review.** Start from an empty source tree. The first target is
the Framework Laptop 12, x86-64, UEFI cold boot, one logical CPU, one thread
per isolated program, and small statically linked C programs supplied in the
boot image. The example uses bounded copied requests and replies with finite
deadlines. Programs can fault, spin and submit bad calls. Firmware and the
boot image are trusted. No arbitrary uploads, device access from programs or
persistent state in the first demonstration. Use C and a little assembly so
the reader can follow the actual register saves and page tables.

## Where devloop helps

Paths here are relative to `book/kern/devloop` at F12 revision
`c15741831b4f8e0f562c3bff176eade029c7f06f` unless marked otherwise.
These are places to study, not dependencies of the new build.

1. **Enter.** `loader.c:329–433` collects boot facts and leaves firmware boot
   services. `kernel/start.S:1–20` takes the boot record to `kmain`.
   `kernel/kmain.c:567–630` establishes traps, memory, a clock and user mode.
   It then brings up PCI and USB before the normal bench loop
   (`kmain.c:644–736`). I would stop that sequence at the first user program.
2. **Run.** `kernel/bench.c:518–557` services network, keys, devices and
   programs in one pass. `kernel/loop.c:19–41,67–104` consults 18 sources of
   deadlines beside program waits. Adding a window can change how the CPU
   goes idle. Even the choice of clock matters. `devloop_now_ns` can service
   the watchdog and advance sleep work (`kmain.c:288–306`). The simple
   `clock_ns` in `kernel/timer.c:1–21` reads time without doing that.
3. **Ask.** In `user/glim.c:83–108`, `ask` sends and waits for the returned
   number. `kernel/ucall.c:161–195` checks the request and looks up a name.
   `kernel/message.c:133–174,207–231` keeps the caller, deadline and service
   number. The receiving process becomes responsible only after a successful
   copy (`ucall.c:226–260`, `message.c:261–279`). That distinction is worth
   keeping even if every line changes.
4. **End.** `kernel/proc.c:755–797` releases an address space and calls
   `program_ended`. Follow `kernel/ucall.c:444–456` to `names_drop` in
   `kernel/names.c:3092–3108`. It knows about sockets, canvases, fans and
   more. `message.c:380–398` separately settles calls taken by a dying
   receiver. A reader should be able to explain process death without first
   learning every application.

A practical consequence is visible in F12 `HANDOFF.md:21–22`. An uploaded
desk cannot acknowledge a picture. `names.c:936–940` asks whether the
caller is the built-in desk. `kernel/service.c:178–182` withholds the
name for sent code. Keep the protection. When a display service exists,
give the chosen desk an explicit right to acknowledge a picture. A program
claiming the name alone gets nothing.

### Why start fresh even for messaging?

I followed references between whole objects in an existing local build.
Of 152 objects in the graph, `message.o` reached 152 including itself, and
138 could also reach it. Omitting its reference to `service_name` reduced
its direct dependencies from seven objects to six. Reachability stayed at
152. Here is one remaining cycle, by imported symbol.

```text
message.o  --loop_did-->  loop.o  --surface_due-->  surface.o
    ^                                                   |
    +--------------------- msg_event -------------------+
```

This measures what is joined at object granularity. It cannot tell us
which functions ran or what an optimizing linker could discard. The
local build has no verified tie to the source revision or installed image.
[Replay the measurement](../scripts/01-dependencies.py) from this ticket.

```sh
python3 -I scripts/01-dependencies.py sources/edges.txt
```

I would give the nucleus its own explicit link list and package user images
separately. Adding a service must leave the nucleus binary identical. This
is a test a newcomer can perform. Moving the files into nicer directories
would leave the cycle above intact.

## The pieces and their owners

```text
 user mode        init                     client          counter A or B
              choose and bind                |                 |
                    |                       call           wait, reply
 -------------------|------------------------|-----------------|---------
 nucleus            +------ endpoint and outstanding requests -+
                            programs, pages, CPU time, waits
 x86-64                     trap entry, mappings, alarm, return
```

A **physical frame** is a page of RAM. Each program sees addresses in
its own address space. Its page tables say which frame each address
reaches and what the program may do there. A **register frame** is the
saved set of CPU registers that lets an interrupted thread continue.

A **program** owns its address space, page budget, CPU account and local
handles. A **thread** owns the registers needed to continue and its reason
for waiting. Embed the first thread in its program. A separate thread
allocator can wait until a program actually needs siblings.

An **endpoint** is a queue with at most one current receiver. It lives
while its supervisor holds it, including gaps between receivers. A **handle**
is a small index into a program's own table. The entry says which object it
names and which operation is allowed. Only `init` can change the receiver.
Clients get send access. The kernel can compare entries without knowing
the word “counter”. For a fixed demonstration a table populated at launch
suffices. A global registry and general transfer of rights would add
operations no example needs.

| Proposed source | Owns | Why draw the line here? |
|---|---|---|
| `boot/` | UEFI loader and a short record of memory, image extents, framebuffer and clock observations | Boot once into a declared machine state. Reading service configuration here would bind firmware changes to ordinary edits. |
| `arch/x86_64/` | Entry and return frames, page-table operations, exceptions, interrupt controller, one-shot alarm and idle instruction | Teach the one machine directly. No platform framework until a second machine requires one. |
| `nucleus/` | Frame ownership, checked image loading and user copies, program lifetime, selection, waits, requests and a bounded trace | These decisions must still hold if the program involved stops at any instruction. |
| `user/init/` | Launch plan, readable grants, service names, replacement, restart decisions and state handoff | A table in the kernel is initially shorter, but then changing a restart rule changes privileged code. |
| `user/kit/` and `user/examples/` | Thin calls, message formats, client and counter | A shared header defines the machine boundary. The counter protocol belongs to the two programs that speak it. |
| `lessons/` | A question, annotated source, expected trace, a failing variant and evidence for each working revision | Use the real build at a Git revision. Maintaining a second teaching kernel invites drift. |

The loader supplies the nucleus and a separate bundle of user images.
The nucleus reserves those frames before allocating any memory. It starts
the designated first image, `init`, with the right to create endpoints,
start and stop children and bind receivers. Use one checked loader for
that first image and the children. Only `init` chooses the child image,
page limit and subset of handles in each launch. For the first lessons
this plan can be plain C in `init`. No manifest language is needed.

Keep a minimal emergency text writer to the firmware framebuffer and a way
to reset independent of `init`. A failed network cannot carry its own
diagnosis. Put the interactive bench, remote transport and command parser
outside the nucleus. That changes the old recovery arrangement. Initially a
broken supervisor means a visible record and a restart, with no remote
rescue until the bench exists.

### One path back to a program

Use a saved user register frame as the point of resumption. At a blocking
call store the wait details and return to the dispatcher. A sleeping
program needs no suspended chain of kernel calls. A separate kernel stack
per sleeping thread would make blocking C code easy, but hide which work
remains on resumption. Begin with the following single-CPU sketch.

```text
on entry from a program or interrupt
    save the frame and record the cause
    account for the elapsed turn
    expire outstanding calls whose deadlines have arrived
    apply the call, fault or interrupt
    check for ready work and settle waits, recording the cause
    choose a ready program and arm the next necessary alarm
    if none is ready, recheck for new work before entering idle
    otherwise complete its pending return and restore its frame
```

Serialize changes to the tables on this CPU. Recheck readiness and register
a wait together with interrupts excluded. Keep the final idle check and
interrupt-enabled halt adjacent so an interrupt cannot be consumed in the
gap. Use a monotonic clock without side effects. Arm for the earliest
outstanding deadline or running turn's end. Idle has no turn to expire.
A periodic tick is easier to start with but hides missing wakeups.

Charge actual elapsed turns to the program. Choose the least charged ready
program, rotate ties, and bound how far sleep can put a program ahead.
Compare client response time and the longest ready wait of a competing
spinner at equal work. Start with no accumulated sleep credit. Add credit
only if the gain in response justifies the measured delay to the other
program. Do not reward repeated short waits with unconditional priority.
Preemption lets a neighbour run. Whether to stop a persistent spinner
is a separate decision for `init`.

Record sequence, time, program, cause, request identity and state change
in memory. Record when a program becomes ready separately from when it
runs. Include the owner of an idle deadline and the actual wake source.
Expose overwritten records as a gap. Translate records into words outside
the scheduling path. In the first lesson dump them after the test, so
drawing each line does not decide the schedule.

## Change the receiver while a call is outstanding

Consider a counter initially at 40. The example follows the idea in
`user/kit/counter.c:12–23,43–47`, where the program changes its count
before answering and exports it on a clean stop. These are proposed
operations in pseudocode. They do not specify a wire format.

```text
init       create endpoint E, start A and bind E to A
           start client with permission to call E
client     call(E, add(1), deadline)             waits for its own answer
A          wait(until) -> request r, add(1)    becomes responsible for r
           count = count + 1
           reply(r, 41)
client     resumes with 41
```

For this synchronous example the caller can have one outstanding call.
Reserve its request and return storage together in its program record. This
bounds the queue by the number of callers and lets a reply or failure
complete without allocating a second message during memory pressure.
Use checked copies of a fixed record sized to the example's operations.
Validate user ranges, permissions, handle rights and image bounds. Do
not retain a pointer into another program for later use. Use a fresh call
identity on reuse so an old reply cannot complete a later call.

One wait checks the endpoints bound to the program and any child exit
records, with a deadline. Check available work even on a nonblocking
poll. A receiver therefore hears both ordinary and control requests.
A caller waits specifically for its reply. Both waits use the same
blocked state and alarm calculation.

The kernel links the request into E. Receiving takes it off the queue and
records which running instance may reply. Reply, expiry and receiver death
compete to finish a taken call. The dispatcher accepts a completion only
while that call is outstanding. If the client dies, remove its queued
request or retire its reply identity. If the deadline expires before
delivery, remove the request. After delivery, expiration ends the wait
but cannot undo work already done.

**Planned replacement.** Start B privately and check that it can speak the
protocol. A keeps serving during this check. Detach A from E to stop new
deliveries. An already taken call stays with A. Use a private control
endpoint to ask A to finish and return its count. Have B import that value
over its own control endpoint and signal readiness before binding E to B.
A request arriving in the gap
can now be answered by B if still live. This keeps `init` out of every
ordinary call. Forwarding each request through `init` would add a second
queue and make the supervisor responsible for matching every answer.

**Crash.** Keep queued calls. Report an unknown outcome for work the dead
receiver had taken. Never replay it automatically. The successor may start
with fresh state. There is no promise of preserving the old count after a
crash. On ordinary exit or fault, revoke handles and bindings, settle
requests, reclaim private pages and give `init` an exit record. Use the
same cleanup after both. The supervisor chooses whether to try again.

Here is an illustrative trace, with event numbers in place of timestamps.
A and B are instances. The request number stays the same throughout.

```text
1  init     detach A from E
2  client   request 7 queued on E, client blocked
3  init     bind ready B to E with count 40
4  B        take 7
5  B        reply 7 with 41, client ready
6  client   running, receives 41
```

Stop B just before event 4 and a successor can take 7. Stop it just
after event 4 and the client must hear that the outcome is unknown.
Between events 5 and 6 the answer exists but the client has yet to run.
That interval belongs to scheduling, not to the counter.

### Try the four possible interruptions

Run `python3 -I scripts/02-at-the-cut.py`. This deliberately changes one
assumption. The increment now affects an **external** count, initially
zero, that survives server death. This makes duplicate work visible.
The script tries every gap from acceptance through reply for one request.

| Receiver dies just after | Keep only queued work | Retry every unanswered call |
|---|---|---|
| Enqueue | 1, answered by B | 1, answered by B |
| Take | 0, outcome unknown | 1, answered by B |
| External increment | 1, outcome unknown | **2, answered by B** |
| Accepted reply | 1, original answer | 1, original answer |

[Recorded output](../sources/at-the-cut.txt). The middle two cases look
identical to the nucleus. To do better the service would have to remember
the request together with its effect. This is a teaching model, not a run
of either kernel. It covers neither concurrent clients nor timeouts.

## How I would teach and test it

Each row ends in a bootable revision. Put the prediction before the command
in each lesson. Ask the reader to identify the next record, then compare it
with the actual run. Keep the raw log, image identity and source revision.

| Question | What the reader can see | What to try deliberately |
|---|---|---|
| What did firmware leave us? | Local text after leaving boot services, the reserved ranges, clock observations, then a deliberate trap with its saved instruction address | Omit a reservation in an allocator fixture and catch the overlap before using a frame. |
| What keeps two programs apart? | Enter user mode, see two programs use the same virtual address backed by different frames, watch one fault and the other continue | Attempt a write to a protected page. Compare owner records before and after cleanup. |
| Who runs next? | A timer interrupts a spinner, another program wakes for its deadline, and the trace distinguishes ready time from CPU time | Arrange a wake between checking and blocking. The program must still see the work. |
| Who can answer? | Trace one call to the counter and back, including the change from queued to taken | Try a reply from the wrong program, then a late reply after reusing the caller's slot. Neither may wake the new call. |
| Can we change it live? | `init` switches between two bundled versions while clients run. The counter continues on a clean swap. Show the different trace after a fault | Kill before and after take. Use a version returning a wrong number to verify that the test notices. |

Build only the lesson at hand. Use the simulator for deterministic software
faults and orderings. Check boot, timer behaviour, local output and the
combined demonstration on the F12. Keep the existing F12 project available
as a separate reference. The new tree must build without it.

For the final row, repeat the old two-client, 100-replacement workload as
a comparison with G2. Its echo service returned the argument and a version
while counting calls. Adapt the counter to return those fields for this
test. Check per-client replies, order of versions and the final count. The old test is `ttmp/2026/12/24/F12-SERVICES…/scripts/06-replace.py`
in F12, with its [record summarized below](#evidence-that-shaped-the-design).
The count of replacements comes from that experiment. The new run need
not process the same number of requests in the interval.

## Evidence that shaped the design

The report references below use the titles after `PROJECT REPORT - F12-OS -`
in `go-go-parc/Projects/2026/12/DD/` at `b440fa66ba1d`. Dates are in
December 2026. The hardware numbers describe those runs alone.

- **24, “Glimmung, a kernel that runs JavaScript and starts its own
  successor”, lines 255–269.** A USB write corrupted page tables in QEMU.
  In a separate incident the laptop's own prompt exposed hub status `02c0`
  when the log had no network. Retain a local diagnostic path.
- **25, “Where a question waits while its service is replaced”, lines
  95–124, 163–181, 425–427, 447–466.** The G2 log
  (`F12-SERVICES…/sources/06-replace-laptop.txt:1–3`) gives 169 correct
  replies per client, 338 in total. Those interpreters were still in the
  kernel. A later comparison reported 10 versus 13 microseconds for a
  short answer inside versus outside. Keep isolation. A second unchecked
  entry path also once blocked the database with an oversized request.
  Give every sender the same checked path.
- **25, “What waits for what in the first two seconds”, lines 328–339.**
  Keep raw clock readings from entry and label the start type. Two
  services competing for another service can delay each other without
  that wait appearing in a diagram of startup dependencies.
- **25, “Documentation that a running system gives about itself”, lines
  35–43 and 260–266**, and **“What a compiled file from a stranger may
  do”, lines 198–205.** Give people and clients the same live description.
  Let a person inspect grants at launch. A program's requested list alone
  confers no rights.
- **26, “Three steps from waiting to resting, and two meters that
  disagree”, lines 95–142.** F12 `notes/hw-runs/2026-12-25-cycle49-gen1-power-idle.txt:19–24`
  reports 0.42 W less for the laptop with a longer idle interval and a
  different requested rest state. The test **failed** its timing check
  twice for the network. `kernel/loop.c:108–122` detects work earlier than
  the promised wake without an intervening interrupt. Keep the detector.
  Neither missed packets nor an isolated effect of the tick follow.
- **27, “What happens between a store and a running thread”, lines
  184–218**, including the correction to “Who gets the processor next,
  and how threads wait for each other”, lines 370–371. With six busy
  workers the menu medians changed from 972.2 and 961.9 ms to 94.6 and
  95.4 ms on one CPU (`notes/hw-runs/2026-12-26-cycle50-gen146-how-fast-is-the-desk-2.txt:143–147`).
  Use elapsed turns per program (`kernel/proc.c:866–894,909–932`). The
  old allowance for a sleeper is a separate experiment.
- **27, “When drawing the sound room interrupts audio”, lines 232–249,
  283–285.** A wake could send the browser back to painting while audio
  replies waited. See `user/browser/glimmung.cc:1520–1540`. Check the
  inbox before sleeping or returning from a poll. A wake means look
  again. It does not consume a message.
- **27, “Why seven browser builds stayed in memory”, lines 26–48.**
  Executable images accounted for 1,101,308 KiB beside 304,392 KiB in
  process rows. Count a frame once by owner and separately track who maps
  it. Start with immutable image storage and private eagerly loaded pages.
  Sharing an image can wait until there is a reason to track borrowers.
- **26, “What a device remembers when its driver has gone”, lines
  42–50 and 95–128**, and **“What a kernel has to repair when only its
  memory has slept”, lines 403–415.** Three stale completions appeared
  in a new driver's pages in a simulator. The same ownership records
  used to grant access must drive teardown. Ending a task cannot prove
  that a device has stopped writing.

## Later

- **Live programming.** Add QuickJS as an ordinary program and change the counter from C to script behind the same endpoint. Then bring up live descriptions, evaluation and a transport for uploads. The first swap needs only bundled programs.
- **Drivers.** Begin with one interrupt-driven device. The nucleus checks ownership, maps registers, counts interrupts and withholds DMA pages until device access and outstanding writes are resolved. Keep device commands in driver programs. A timer and boot framebuffer suffice for the first lessons.
- **Bulk data and storage.** Add mapped buffers for the first real bulk transfer, then block storage and SQLite. A reply alone says nothing about durability.
- **More CPUs and threads.** Keep a single writer of kernel state initially. Try lending another CPU to user code when a workload needs it, with tests for stale translations. See 25, “How a kernel for one processor lends seven more to its programs”, lines 50–58 and 277–284.
- **Kernel handover and suspend.** Reuse the boot record idea after device shutdown and retained page ownership are demonstrable. Keep the final quiesce and jump privileged.
- **Desktop, browser and guests.** Use their recorded failure cases now. Their protocols, compatibility needs and rendering work can wait for independent services.
