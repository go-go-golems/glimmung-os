I reviewed the draft as a design document; I did not inspect the repository, so “exists” below means “the draft says it exists.”

## The problem in my words

Today the nucleus can start, manage memory frames, take traps, log events, and then stop. It has no idea what a program is. M3 is the step where it becomes the core of a multi-program system.

It has to provide four things without knowing what the programs mean:

1. **Isolation:** each program has its own address space and runs at level 3, so a program can only touch its own memory.
2. **Time sharing:** a timer takes the processor back from a program that does not stop, and a small scheduler gives turns fairly.
3. **Named communication:** a client sends to an endpoint, not to a particular counter program, so the program behind the endpoint can change.
4. **Safe failure:** if a program disappears while handling a request, the client learns whether the request was never seen or might have had an effect.

The important design choice is that the nucleus is mostly a **mechanism**, not a policy engine. It owns memory, time, endpoints, handles, and request states. It does not contain a list of programs or know what a “counter” is. An ordinary program called `init` starts other programs and decides when to replace one.

The second important choice is the thread record. Instead of giving every program a kernel stack on which a system call can block, the processor and `traps.S` save the program’s registers directly into a `struct thread`, and the nucleus uses one kernel stack per processor. A blocked thread is therefore just a record with a `WAITING` state; the reason it waits is visible in a field instead of hidden in a call stack.

## What exists, what is proposed, and what I would build first

According to the draft, these already exist:

- the nucleus boot path and its crash reporting,
- `frame_take()` / `frame_give()` in `nucleus/memory/frames.c`,
- `map()` in `boot/image.c`,
- the 256 trap entry points and the path into `trap()`,
- the event log used by the monitor,
- the separate monitor.

Everything in sections 3 through 10 is proposed: spaces, user-mode entry and exit, per-thread register records, the TSS setup, syscalls, faults as process deaths, the timer and scheduler, the bundle, `init`, processes, handles, endpoints, requests, ending rules, and the new events and live tables.

I would not start with messages. The riskiest and most foundational piece is the user/kernel boundary: can we actually enter level 3, take a call or fault, save the registers in the thread record, and return to the same or another thread without leaving anything on the kernel stack?

My build order would be:

1. **Write down the missing ABI contracts first:** error returns, right bits, process states, handle/request generations, and endpoint lifetime. These affect almost every later module.
2. **Build `space` and prove it:** allocate page tables and frames, map user pages, copy through the direct map, validate user and writable bits, free everything. Test frame counts before and after.
3. **Build the ring-3 slice:** TSS, thread record, `int $0x80`, `log_line`, `end`, and a fault that kills only the program. Get one program from the bundle to say hello; get a second program to touch a supervisor address and die.
4. Then add the timer and scheduler.
5. Then add `init`, process handles, `grant`, and reports of ended children.
6. Only then add endpoints, requests, and the ending rules for replacement.

The guide’s numbered steps have roughly this order, but steps 1–3 of the guide contain several independent hard pieces; I would separate memory and ring-3 entry as their own checkpoints.

## A normal trace

The client has a handle `3` to endpoint `E` with send rights. It calls:

```c
send(3, "add 1", ..., until)
```

The nucleus looks up handle `3` in the client’s handle table, checks that it names an endpoint and has the send right, copies the question into a frame charged to the client, creates a request record, puts it in `E`’s queue in state `QUEUED`, and returns a request number such as `7`.

The client then calls `wait(until, ...)`. It is not ready to run until a request of its own changes state, so the nucleus marks its thread `WAITING` and schedules somebody else.

The counter is the current receiver of `E` and has a handle `5` with take rights. Its `wait()` says that an endpoint it can take from has something. It calls `take(5, ...)`. The nucleus checks that the counter is both allowed to take from `E` and is the current receiver, copies the question into the counter’s memory, changes request `7` from `QUEUED` to `TAKEN`, and returns a reply right `R7`.

The counter calls `reply(R7, "41")`. The nucleus checks that `R7` is valid and belongs to this counter, copies the answer into the request’s frame, changes the request to `ANSWERED`, and wakes the client.

The client’s `wait()` returns “request 7 has an answer.” It calls `collect(7, ...)`, which copies the answer into the client’s memory, frees the request and its frame, and returns the number of bytes collected.

The normal replacement in section 7 is then:

1. `init` binds `E` to nobody, so new requests queue.
2. The old counter finishes requests it already took and answers them.
3. `init` asks it to hand over its count and receives `41`.
4. `init` stops the old counter.
5. `init` starts a new counter with the count.
6. `init` binds `E` to the new counter, which takes the queued requests.

That is the intended trick: the client never names the counter program. It names a queue, and the queue’s receiver is changed.

## A failure trace

Suppose the counter faults after `take` but before `reply`. The nucleus is in its own code at that point; the fault is a fault from level 3, so it ends the process, not the nucleus.

The ending rules say:

1. the thread no longer runs;
2. the endpoint it was receiving for now has no receiver, but queued requests stay;
3. requests it has taken and not answered become `UNKNOWN`, and their clients wake up;
4. requests it sent itself disappear with their frames;
5. its handles close and its space is returned;
6. whoever started it receives a report.

The client therefore sees that request 7 is `UNKNOWN`, not `EXPIRED`. That distinction is the whole point: nobody knows whether “add 1” happened before the fault, so the nucleus must not give the same request to the new counter. If the request had still been `QUEUED`, the counter had never seen it, so it could safely remain in the queue for the next receiver. If the counter died after `take`, the safe answer is “somebody took it; its effect is unknown.”

The draft’s replacement procedure avoids this uncertainty only when the old counter is still healthy enough to answer a handover.

## Where I had to guess or jump ahead

These are the passages where a reader without kernel experience has to supply missing context.

### 1. The TSS and the thread record

> “We let that field point to the end of the thread's `registers`.”

My reading: when the processor changes from level 3 to level 0, it pushes the five return values directly at the end of the thread’s register area, and `traps.S` pushes the remaining registers below them. To resume a thread, the nucleus sets the TSS field to the end of that thread’s register area, restores the page tables, restores the stack pointer to the saved register area, pops the registers, and executes `iretq`.

That interpretation matches the diagram, but I needed the wording to say explicitly what happens to the pointer to the record when `traps.S` switches to the kernel stack, and how exceptions that already push an error code are made to look like the same layout as a call or timer interrupt. The diagram says “number, error” but does not show the branch between exceptions with and without an error code.

### 2. The scheduler account

> “When somebody wakes, their account is raised to at least the lowest one among those that are ready, less one turn.”

My reading: the account is cumulative processor time used. Sleeping must not let a process accumulate a large credit, so when it wakes its account is moved forward to just below the minimum account among ready processes. It then gets approximately one turn before it becomes the most-used process.

I had to guess several details: what happens if nobody else is ready, whether the comparison includes the woken process itself, what happens if subtraction underflows, and what the initial account of a new process is. These matter because “least used” is the only fairness rule in M3.

### 3. “At most one receiver” versus the `take` call

> “At any time at most one process may take messages out of it, its *receiver*.”

My reading: `take(endpoint_handle, ...)` must require both a valid handle with take rights and that the calling process is the currently bound receiver. Having a take handle alone is not enough.

That is not stated directly. I needed to know whether `endpoint_bind` is itself what grants the ability to take, whether a bound process without a take handle is legal, and what happens to the receiver relation when the process closes or loses its take handle.

### 4. The reply right

> “R7 is a right to answer once. It contains the number of the request, and the nucleus notes which process has taken it.”

My reading: `R7` is not a handle in the process’s handle table. It is a one-use capability tied to a particular request and a particular taking process. The nucleus rejects it if another process presents it or if the taker presents it twice.

The problem is that the right “contains the number of the request,” and requests live in a fixed table that will be reused. Suppose request slot 7 is taken by process A, expires or is collected, and later a new request occupies slot 7 and is also taken by A. An old `R7` contains the same number and notes the same process. Unless the right also contains a generation, it can answer the new request. The draft emphasizes generation for handles but never says that reply rights have it.

### 5. The request frame and the client’s quota

> “So each request gets one frame when it is *sent*. It holds the question first and the answer later, and it is counted as the client's.”

My reading: sending a request consumes a frame from the client’s memory allowance, not merely from the global free list. This prevents a client from using the request table to hold memory it could not otherwise allocate.

I still had to guess whether “counted as the client’s” means against `most` in `struct space`, whether that frame is returned when the request is `EXPIRED`, `UNKNOWN`, or `ANSWERED`, and what happens if the client ends while an answer is still uncollected. The rule “a client that has no frames left cannot send” is clear in spirit but not defined precisely enough to implement.

### 6. The endpoint outliving its receiver

> “Where it was the receiver, there is none now. Requests that wait there stay.”

My reading: killing or stopping the receiver does not destroy the endpoint. The endpoint keeps its queued requests, and a later `bind` can give it a new receiver.

But a later rule says:

> “Its handles are closed and its space is given back.”

If the endpoint existed only because the dead process held a handle to it, closing that handle could destroy the endpoint. Then “requests that wait there stay” is impossible because there is no endpoint left. I needed an explicit endpoint lifetime rule: what keeps an endpoint alive, whether it is reference-counted by handles, and what happens to queued requests when the last handle disappears.

### 7. “Whoever has started it”

> “Whoever has started it is told, and can read how it ended.”

My reading: the process that called `process_start` gets a report when the child ends, and later calls `process_ask`.

But the API separates `process_create` from `process_start`. It is not stated whether the “starter” is the creator, the caller of `process_start`, or both. Nor is it stated what happens if the starter ends first, whether a report is stored until somebody asks, and whether a report can be read twice. This is important for the “start and stop a program 1000 times” test: if reports are not consumed, old process records cannot be reused.

### 8. Where `init` finds the bundle

> “The program finds the bundle in its own space, read-only, and starts the others from it.”

My reading: the loader maps the whole bundle into `init`’s address space at a known address, and `init` parses the `GLIMPROG` header and the ELF files from there.

But the draft never says what that address is, how `init` learns it, or how it is passed in `process_start(handle process, u64 entry, u64 stack, u64 argument)`. I also needed the initial argument convention: is `argument` in a register, on the stack, or in a known memory location? The bundle format also says “name (24 bytes), offset, bytes” without widths or byte order.

### 9. The call ABI contradicts itself at the start

The calls section says:

> “result < 0: refused, and the number says why”

but then declares:

```c
u64 send(handle endpoint, const void *from, u64 bytes, u64 until);
handle endpoint_create(void);
handle grant(handle process, handle mine, u32 rights);
```

My reading: either errors are negative values cast into `u64`/`handle`, or zero means failure, or there is an out-parameter. I needed that settled before writing any caller. A failed `send` for “no frame” or a full request table, a failed `endpoint_create` when 64 endpoints exist, and a failed `grant` all need an unambiguous result. Zero is also used as “nobody” in `endpoint_bind`, so it cannot casually double as failure without a rule.

### 10. The event query uses a field that was not introduced

> “Each event gets the number of the process that caused it, and `a` is the number of the request.”

Then the example query filters on `run = 13`, although the selected column is `process`:

```sql
select ns, process, event from events where run = 13 and a = 7
```

My reading: this is probably a typo for `process = 13`, or `run` is an undocumented run identifier. I also needed to know which process “caused” an event that happens because of a timer: the process that was running, the client whose request expired, or the receiver whose request was marked `UNKNOWN`.

## Rules that contradict each other or leave cases open

### Contradictions and ABI holes

- **Unsigned return values versus negative errors** is a direct API contradiction, as described above. It affects `send`, `clock_now`, `endpoint_create`, `process_create`, and `grant`.
- **Process numbers versus the event history:** the fixed process table reuses slots, but the event history is supposed to answer questions about past runs. If “the number of the process” is just a slot number, process 13 from one run and process 13 from another run are indistinguishable. The draft gives handles a generation counter but never says process IDs have one.
- **`run = 13` versus `process`** in the event query is an internal inconsistency or an undocumented schema field.
- **Section 14:** the introduction says “section 14 will say what came out differently,” but section 14 is titled “Where to look” and contains a table of references. That is probably a planned post-implementation section, but as written it is inconsistent.
- **No-work idle case:** the scheduler says “set the alarm, `sti; hlt; cli`, and look again,” but the alarm is defined as the earlier of the turn end and the first waking thread. If no thread is ready and no thread is waiting, there is no such time. The behavior of the idle processor, and how a timer interrupt is acknowledged, need to be stated.

### Requests

- **Deadline semantics are incomplete.** Is `until` absolute or relative? What does `until = 0` mean? If `until` is already in the past, does `send` create a request that immediately expires, or refuse the call? What happens if a reply arrives at the same time as the deadline? The draft says the nucleus is never interrupted in the middle of an operation, but it does not define which event wins when the timer and a call are both pending.
- **What happens after `ANSWERED`?** The diagram shows no deadline arrow out of `ANSWERED`. That suggests an answered request can wait forever for `collect`. If the client never collects, a fixed request slot and a frame are held forever. Is that intentional? If not, what is the timeout or reclaim rule?
- **How does the client learn `EXPIRED` versus `UNKNOWN`?** `wait` says it returns when “a request of mine has come to its end,” but `struct happening` is never defined, and there is no stated API to query a request after the fact. If the client is not waiting at the moment the request expires, where is the fate retained? What does `collect` return for an expired or unknown request? Can it be called at all?
- **Buffer-size and copy semantics are undefined.** What if `send` gives more than 4096 bytes? What if `take` or `collect` provides a `room` smaller than the message? Is the message truncated, left in place, or refused? What if the user pointer is invalid or spans a page without user permission? These operations must be all-or-nothing: a failed `take` must not leave the request in `TAKEN` without delivering it, and a failed `collect` must not discard the answer.
- **Request-order semantics:** the word “queue” suggests FIFO, but it is not stated whether `take` always takes the oldest request or any queued request.
- **The request right needs an identity rule.** A generation in `R7` is necessary if request slots are reused, especially because the same process may take two different requests that occupy the same slot at different times.
- **A client that ends after sending:** rule 4 says its sent requests disappear. For a request already `TAKEN` by a receiver, the receiver still holds an `R7`. Does `reply` then return “request no longer exists”? Does the receiver get any notification? Does its side effect remain? The draft says the late answer “goes nowhere,” but the return value and the receiver’s ability to distinguish this case are not specified.
- **An endpoint that disappears with queued requests:** if the last endpoint handle closes while requests are `QUEUED`, those requests cannot stay in a queue that no longer exists. Should they immediately become `EXPIRED`, or wait until their deadlines? This directly affects clients.

### Handles, rights, and endpoints

- **The rights bit set is never defined.** The call prototypes use `u32 rights`, but the draft names only send, take, choose receiver, and give rights in prose. Which bit is required for `send`, `take`, `bind`, `grant`, and `revoke`? Can a process with send rights grant send rights? Can it grant take rights? Does `endpoint_create` return all rights?
- **What does `grant` require?** Can any holder of a handle grant it, or must the handle carry a “grant” right? The table says `init` may “give rights to others,” which sounds like a distinct right, but the API does not show it.
- **What does `revoke` require?** Can a process with a process handle revoke arbitrary handles in another process? Does it need to have created the handle or hold a stronger right? This is a capability-security hole if left undefined.
- **What rights do process handles carry?** `process_create` returns a handle, and that handle is used for `memory_add`, `process_start`, `process_stop`, `process_ask`, and as the target of `grant`. It is not stated whether possessing a process handle confers all of those powers or whether there are separate process rights. If a process handle is transferred, does the new holder become able to stop the process or read its report?
- **Receiver binding and handles:** `endpoint_bind(E, B)` takes a process handle, not a handle to `E` belonging to `B`. It is not stated whether `B` must already have a take handle, whether binding itself grants the ability to take, or what happens if `B` has no take right. The example grants `TAKE` before starting and binds afterward, which suggests both are needed, but the rule is not written.
- **Closing or revoking the receiver’s handle:** if the bound receiver calls `handle_close` on its take handle, or somebody calls `revoke` on it, does the endpoint lose its receiver? Does it become “nobody,” or does it keep a receiver that can no longer take? The draft only defines the receiver disappearing when the process ends.
- **Endpoint lifetime:** there is no `endpoint_end` call. Endpoints are created by `endpoint_create`, but the only release operation mentioned is `handle_close`. It is not stated whether the endpoint is destroyed when the last handle closes, when the creator ends, or never; fixed table limits make “never” untenable. Binding a receiver also needs to say whether it holds a reference to the endpoint or to the receiver process.
- **Handle generation is correctly described** —

  > “A place in this table will be used again after it was closed. An old number must not suddenly mean the new object.”

  — but the same argument applies to object-level references such as `R7`, process IDs in reports/history, and maybe the stored receiver reference. The draft only applies generation to handle-table slots.

### Processes that end

- **There is no “created but not started” process state.** Thread states are `FREE`, `READY`, `WAITING`, and `ENDED`. `process_create` creates a process, then `memory_add` fills it, then `process_start` starts it. What state is it in between create and start? Is `FREE` the unstarted state, or does `FREE` mean “slot unused”? What does `process_stop` do to a created-but-never-started process? What does `process_ask` return for it?
- **Who owns the report?** “Whoever has started it is told” is ambiguous between the creator and the caller of `process_start`. What if those are different processes? What if the starter ends before the child? What if the child outlives its starter and later ends — is the report discarded, or is there a new owner?
- **Report storage is missing from the fixed-table discussion.** A child may end long before the parent waits or calls `process_ask`. Where is the fact “child X has ended with result/report Y” kept? How many such reports can be pending? Can one be consumed twice? If the parent never asks, can the child’s process slot be reused, or does it leak? This becomes directly relevant to the 1000 start/stop test.
- **Children of an ending process:** the rules say the process’s own handles close and its space is returned, but do its children continue, stop, or get reassigned? If `init` ends, all other processes were started by it. The draft does not define what happens to them.
- **`process_stop` semantics:** is stopping synchronous (the target is finalized before the call returns) or only a request? What is the result reported for a stopped process? What if the target is already ended, not yet started, or the caller itself? What if another process calls `stop` while the target’s starter is also waiting for a report?
- **Fault report details:** the draft says the nucleus keeps “which trap, at which instruction, and for a page fault which address.” It does not define `struct process_report`, which fields are valid for a normal `end(result)` versus a fault versus a stop, or whether the faulting instruction address comes from the saved trap frame. That is needed before implementing `process_ask`.
- **Torn-down resources:** the order matters. If the process was receiver and also the last holder of the endpoint, clearing the receiver and closing handles can destroy the endpoint while queued requests still exist. The ending list is a good summary but not yet an ordered algorithm with edge cases.

### Waiting and time

- **`wait` has multiple possible conditions but no reporting shape.** If an endpoint has a request, a child has ended, and a request has expired at the same time, which does it report? Does it report one and leave the others true for the next call? What is the type of `struct happening`? Does “an endpoint of mine has something to take” mean any endpoint for which I hold a take handle, or only one for which I am the bound receiver? The latter is the only meaning that makes `take` succeed afterward.
- **Wait and the check-then-sleep claim:** the draft says nothing can happen between looking and sleeping because the nucleus is not interrupted. That is true inside the nucleus, but the timer can be pending while `hlt` is executed. The `sti; hlt` argument handles that, but the wake conditions must be rechecked after the interrupt. That part is stated; what is missing is the no-waiting-thread alarm choice and the no-work idle behavior.
- **Initial account and accounting boundaries:** what is a new process’s account? Is time spent in the nucleus charged to the entering process? Is the timer interrupt itself charged? The draft says “charge the time since the last exit to the process that ran,” but the initial and reset values are not specified.
- **Timer and clock units:** the scheduler uses a 5 ms turn, `clock_now()` returns nanoseconds, and the APIC timer uses TSC-deadline mode. Converting between those time bases needs a defined clock source and calibration rule. The guide explicitly says simulator timing is not laptop timing; that should be reflected in the scheduler tests.

## Bottom line

The core design is coherent: spaces and copy-in/copy-out provide isolation without catching faults; thread records avoid stopped kernel call stacks; endpoints provide replacement; and the `QUEUED`/`TAKEN` split gives the right failure semantics.

I would not implement it as written yet. The main missing contracts are:

- **stable identities with generations** for handles, request IDs, reply rights, process history IDs, and receiver references;
- **explicit endpoint lifetime and receiver invalidation rules**;
- **a complete request fate/reporting API**, including who is waiting, where the fate is stored, and when frames and slots are freed;
- **a process lifecycle and report-ownership diagram**, including orphans and unstarted processes;
- **one error convention** for all calls.

Once those are written down, the first code I would build is the memory-space plus ring-3 entry/exit slice, because it proves the most unusual part of the design before any scheduler or IPC complexity is added.

<summary>
This turn: Reviewed the M3 nucleus design draft as a newcomer, tracing normal and failure paths and identifying unknowns.
Session so far: First turn; no repository changes or commands performed.
Issues: Missing ABI error rules, object generations, endpoint lifetime, request fate/reclamation, process ownership/report storage, and several lifecycle edge cases.
Next steps: Resolve those contracts, then build and test the space plus ring-3 entry/exit slice first.
</summary>
