---
Title: Diary
Ticket: GLIM-LIVE
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "How milestone M4 was built, with every wrong turn."
LastUpdated: 2026-12-28T15:46:55.567926702-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

Milestone M4 in QEMU: a machine without a screen whose services are installed, used, inspected and replaced from another computer.

## Step 1: The network and HTTP, without JavaScript

The HTTP service is an ordinary program. It is built from the same TCP files as the monitor. HTTP came before JavaScript, so that one can still look when the engine fails.

### Prompt Context
**User prompt (verbatim):** "go on" (to the question whether HTTP or JavaScript should come first; HTTP was recommended). The whole order is in the diary of GLIM-EXEC, Step 1.
**Assistant interpretation:** M4, then M5, in the same way as M3.
**Inferred user intent:** A system that can be changed while it runs.
**Commit (code):** "Give programs interrupts, lent memory, large messages and fractions", "Answer HTTP from a program: a ring to the monitor, and a supervisor in init"

### What I did
- `abi/ring.h`, `monitor/share.c`, `services/http/`, `programs/init/supervisor.c`, `nucleus/device/interrupt.c`; `net.c`, `tcp.c`, `http.c` moved to `lib/net/`.

### Why
- **The monitor sorts by TCP port.** A second hardware address would have needed the laptop's adapter to agree.

### What worked
- HTTP answered in about 5 ms.

### What didn't work
- `http` was never woken. `init` had a handle for the same interrupt, came first in the list and used the news up. An interrupt has a bit for each process now.
- `init` could not become the receiver of its own endpoint, because nobody has a handle for themself. Whoever creates an endpoint is its first receiver.
- The first review of the guide came back as a tool call in text and nothing else. I repeated it.
- I committed the helper's worktree by accident and amended the commit.

### What I learned
- N/A

### What was tricky to build
- An answer that comes later belongs to a connection that may be gone and its place used again. Each place counts its lives.

### What warrants a second pair of eyes
- `frame_for_others()` and `share_look()`: a program that may be broken writes the counters.

### What should be done in the future
- N/A

### Code review instructions
- `programs/init/supervisor.h`, then `finished()`.

### Technical details
- N/A

## Step 2: The engine, ported by a helper

A helper ported QuickJS in a worktree, with sections 5 and 6 of the guide as the contract. It took 21 minutes.

### Prompt Context
**User prompt (verbatim):** see Step 1; "in subagents if appropriate"
**Assistant interpretation:** One piece with a clear border goes to a helper.
**Inferred user intent:** see Step 1
**Commit (code):** 96d2409, merged

### What I did
- Merged it. Four files had conflicts.

### Why
- N/A

### What worked
- One evaluation takes 55 to 250 us. A process begins with 587 pages. An endless loop ends after 2.0 s.

### What didn't work
- (The helper's list.) `call to undeclared function 'JS_NewArrayFrom'`; `unknown type name 'pthread_condattr_t'`; at the end of memory the program ended with `InternalError: out of memory` while it reported that very error.
- It found a mistake in the nucleus: `memory_more()` gave out the last page before it refused, so the program could not even send a message any more (`NO_ROOM`). It refuses as a whole now.

### What I learned
- 64 KiB of stack are too little for JavaScript. It has 256.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- If the whole machine has no memory left, `memory_more()` can still add only a part.

### What should be done in the future
- A rejected promise that nobody handles is silent.

### Code review instructions
- `runtimes/quickjs/main.c`

### Technical details
- Without `-U__x86_64__`, which devloop needed for kernel addresses, the engine is faster: 58 instead of 89 ms for fib(27), one run each.

## Step 3: Services

The first real run did what section 1 of the guide promises. The test that followed found the rest.

### Prompt Context
**User prompt (verbatim):** "Continue when ready"
**Assistant interpretation:** see Step 1
**Inferred user intent:** see Step 1
**Commit (code):** 937e367 — "Run services in JavaScript, install and replace them over HTTP"

### What I did
- `js/host.js`, `services/counter`, `services/shell`, `tests/host.mjs` (20 checks under node), `tests/services.py` (145 checks).

### Why
- Grammar and generators are devloop's files, unchanged.

### What worked
- 100 replacements while another service asked 20,000 questions.

### What didn't work
- `counter.increment: interrupted`, now and then under load. I had written `native.limit(0)` for "no limit", and it means "now". It is `Infinity`.
- All processes that sleep much seemed to have used 1,978 ms. The scheduler raises the account of whoever wakes, and I had shown that account as time. These are two numbers now.
- A service that had failed too often could not be removed.
- The services' key was in the history of each run, and so in every file that somebody fetches. The test `history` showed it, because it compares the settings word by word.
- My first two ways to make a service crash did not work: the engine interrupts them.

### What I learned
- N/A

### What was tricky to build
- The old process lives until the new one is ready. If the new one fails in `start`, the old one is started again with its own state.

### What warrants a second pair of eyes
- `process_with()`: who may install and evaluate.

### What should be done in the future
- A warning on the monitor's page about lost events.
- A page for the browser at port 8080 that is more than a sentence.

### Code review instructions
- `tests/run.sh services host js`

### Technical details
- A service that lifts its own limit and hangs is replaced after 1 s. Its state is lost.
