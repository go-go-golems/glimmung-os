---
Title: Diary
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "Source investigation, dependency measurement and receiver replacement model."
LastUpdated: 2026-12-27T20:16:15.779083977-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Step 1: Follow the life of a request

The question was what to keep when starting over. I followed a request across a
change of server because it exercises scheduling, isolation and the ability to
edit a live system. The queue and the running server already have different
lifetimes. The kernel also knows who shipped the desktop.

### Prompt context

**User prompt (verbatim)**

> Ok, we've made a big bunch of progress on our kernel book/kern/devloop , but it's turned into a complete pile of stuff added on to pof each other and i don't fully understand what's going on anyway.
>
> I want to start fresh in ~/code/wesen/go-go-golems/glimmung , and keep the entire project very educational
>
> The first thing I want to do is for you to study the kernel slop and tell me how you would structure the nucleus, based on all we learned.
>
> Think hard and long, do experiments if you want (create a docmgr ticket in ~/code/wesen/go-go-golems/glimmung/ and store them there along with writeups, or any other scripts), then answer concisely here so I can confirm.

**Correction (verbatim)**

> glimmung-os sorry

**Interpretation and intent** • Give Manuel an understandable design to approve.
Keep implementation pending.

### What I did

Read the F12 roadmap first and checked HANDOFF.md, the code and the G2
replacement log. F12 git rev-parse HEAD gave
`c15741831b4f8e0f562c3bff176eade029c7f06f`. Read kernel/kmain.c,
bench.c, loop.c, proc.c, service.c, ucall.c, message.c, names.c and devices.c
along the paths in the guide. Checked user/kit/counter.c for a stateful example.

### Why

A file inventory alone would hide the difference between changing the receiver
and losing a request it has taken.

### What worked

`docmgr status --summary-only` in glimmung-os showed zero tickets and an
initialized root. Created GLIM-NUCLEUS there. `nm -A -g -P
book/kern/devloop/out/k/message.o` showed service_name and loop_did imports.
The short careful.sh probe read both kernel-symbols.elf and loop.o with nm.

### What didn't work

Before the correction, `docmgr status` in the empty glimmung directory said
`Error: root directory does not exist: /home/manuel/code/wesen/go-go-golems/glimmung/ttmp`.
Removed only that newly created empty directory with rmdir. A search under
25 December gave `zsh:1: no matches found: ttmp/2026/12/25/F12-SERVICES*`.
Searching all dates found the ticket under 24 December.

### What I learned

Only a current running instance can collect requests. The original test had
two clients, each with 169 correct answers, across 100 replacements.

### What was tricky to build

Existing object output includes optional test objects. Selecting all objects
blindly could misrepresent the linked image.

### What warrants a second pair of eyes

Check that changing who can acknowledge a picture still excludes an arbitrary
upload that claims the same name.

### What should be done in the future

Measure dependency reach before deciding if copying message.c intact helps.
If resolving its imports pulls in the device and desktop code, prefer to carry
over the rules and tests. Check removing the service name lookup in isolation.

### Code review instructions

Compare message.c msg_take and msg_drop, then service.c service_of and
names.c s_ready_view. See the design for line references.

### Technical details

The local build output has its own provenance. Treat it as a separate sample
from the source snapshot and from the G2 laptop run.

## Step 2: Can we keep the message implementation intact?

The object graph reached every represented object even after omitting the
service name lookup. A path through the idle loop alone takes messaging into
window management. This argues against using unchanged object files.

### Prompt context

See Step 1. This is a dependency experiment for the design decision.

### What I did

Ran the following from the F12 repository. T stands for the absolute path
of this ticket.

```sh
SHORT=1 tools/careful.sh python3 -I "$T/scripts/01-dependencies.py" \
    book/kern/devloop/out "$T/sources/edges.txt"
```

### Why

The local out directory had linked symbols and individual objects together.
Using them avoided rebuilding or disturbing the laptop. The recorded edges
are sufficient for replay if the original objects change.

### What worked

nm in POSIX format exposed definitions and references. After filtering, the
graph had 152 objects. From message, 152 were reachable and 138 could reach
message as well. Omitting service_name changed the direct provider count
from seven to six. Both reachability counts stayed the same.

### What didn't work

The first run of the command above stopped at `AssertionError: ucall`.
`nm -g -A -P book/kern/devloop/out/k/*.o` showed W entries for ucall and
program_ended in proc.o. proc.c lines 86–93 define weak hooks. Use the strong
definitions in ucall.o and exclude the linker script's section boundaries.
The rerun succeeded.

### What I learned

Even the time source is in kmain.o. The path from message via loop_did and
surface_due returns via msg_event.

### What was tricky to build

Eleven files had no global definition in the image, including optional
imitations and interpreter objects. The script filters those out and checks
that the global symbols have providers.

### What warrants a second pair of eyes

Object-level edges include data and functions unrelated to a particular
execution. Function-level elimination could greatly reduce reach. These
numbers say nothing about cost per call or the installed image.

### What should be done in the future

Keep a link test with the policy and driver objects absent from the outset.

### Code review instructions

Run `python3 -I scripts/01-dependencies.py sources/edges.txt` from the ticket.
Inspect the lines beginning message, loop and surface in sources/edges.txt.

### Technical details

Each line gives consumer, provider, symbol. Forward traversal includes the
starting object. Its intersection with reverse traversal gives the mutually
reachable set. The second traversal experiment omits only message's reference
to service_name.

## Step 3: Compare the reports and interrupt a call

The historical results changed how I would teach scheduling and how I
would present the replacement test. The original G2 interpreters still
ran inside the kernel. The workload is useful, but needs repeating with
the new programs.

### Prompt context

See Step 1. **User follow-up (verbatim)**

> remember, we're starting from scratch, so we are taking the best we can find in devloop, and all the knowledge we learned (see the project reports in ~/code/wesen/go-go-golems/go-go-parc)

**Interpretation and intent** • Use the evidence as input to a clean design.
No source import, inherited ABI, or changes to the vault.

### What I did

Listed the F12 reports under go-go-parc/Projects/2026/12, read the relevant
sections cited in the guide at b440fa66ba1d and compared them with source
and the original menu and idle records. Tried all cut points of a single
request in scripts/02-at-the-cut.py. Wrote the guide.

### Why

If automatic retry can duplicate the effect at any cut, keep only queued
work for the successor. The external counter gives a visible witness.

### What worked

`python3 -I scripts/02-at-the-cut.py` printed the four rows in
sources/at-the-cut.txt and all assertions passed. Repeated under
`SHORT=1 tools/careful.sh` on f. Replay of the dependency edges matched
the last eight lines of sources/dependencies.txt.

### What didn't work

Retry after the effect produced 2 for one increment, the intended negative
control. No new run of either OS. The historical power.tickless check
reported two network exceptions despite lower watts.

### What I learned

The later thread report corrects the earlier scheduling summary. Time
charged is actual elapsed turn time. A pending wake can also keep an
already running program from reading its own inbox.

### What was tricky to build

The teaching example must distinguish a counter held by the process from an
external effect which outlives it. Only the latter exposes the duplicate.

### What warrants a second pair of eyes

Review whether a fixed set of bundled services is enough for the first live
demonstration, given the longer-term goal of interactive replacement.

### What should be done in the future

Confirm scope with Manuel. No kernel work in this ticket pending approval.

### Code review instructions

Start with the two scripts and sources. Compare the design with the
correction at the end of the vault report “Who gets the processor next,
and how threads wait for each other” and the menu medians from run 50.

### Technical details

The model uses a single receiver death and one effect with no rollback.
The script does not simulate a kernel, a clock or a transaction.

### Review notes before revision

- The first draft introduced `init` without saying who starts it. Explain
  the initial image selection, what is trusted and who grants the handles.
- “Frame” names both memory and saved registers. Define both before use.
  Replace the stray “task record” with the program terminology.
- Explain how the receiver hears the control endpoint when detached. Make
  the same wait cover arrival, exit and deadlines, and make expiry work
  even at the instant a receiver tries to take a request.
- Show a trace the learner can predict and identify the first decision
  that changes when the server dies. State how to judge the sleep allowance.
- The old G2 test used echo with a version and a counter. Say explicitly
  how it differs from the new teaching example.

### Revision and validation

Added the initial grants, definitions, shared wait and a numbered trace.
Separated the old echo workload from the new counter example. Rechecked
the affected sections together. The two scripts and source graph are
ticket evidence only. `docmgr doctor --ticket GLIM-NUCLEUS --stale-after 30`
reported all checks passed. The scope confirmation remains open.
