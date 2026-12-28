## What problem it solves, and how

Glimmung wants to replace a running service without clients knowing or retrying work incorrectly. The design separates three things: programs have private memory; clients address a kernel **endpoint**, not a program; and each request has a unique identity plus an “answer right” held by whichever program took it.

The kernel avoids per-program kernel stacks and blocking kernel functions. On trap, the CPU writes a frame into the program’s kernel-side record; the nucleus saves the rest, switches to its single stack, runs non-blocking C, then restores some program. A blocked program is just a recorded state. Scheduling, endpoint handoff, and request fates are therefore explicit state transitions rather than suspended call stacks.

## Normal use and failure

Normal path: `init` is the endpoint’s receiver; the client sends a request and waits. The kernel queues it, the current counter takes it, computes, and replies to the request identity. During replacement, `init` atomically removes the old receiver, lets it finish requests already taken, asks it for the count on a private endpoint, starts a new counter with that count, and makes the new one receiver. Queued, untaken requests remain queued. The client sees only an answer whose protocol version changed.

Failure path: a counter takes request 2 and traps. Two histories are indistinguishable to the kernel: “failed before applying” and “applied, then failed before replying.” Retrying could duplicate the effect; declaring failure is also unsafe. The request therefore gets `UNKNOWN`, not a retry. Untaken requests behind it remain unaffected. `EXPIRED` is reserved for requests not yet taken, which are safe to resend.

## What ran, what is open, what to try first

The report says QEMU 8.2.2 with KVM ran `demo=replace`, `demo=fates`, and `demo=wrong` on one processor, with monitor traces; the replacement run reports 100,000 answers, 100 replacements, and timings. It also says page counts returned to baseline after a thousand starts.

Open: bare-metal laptop execution; SMP/races; messages larger than 4096 bytes; supervision of `init`; and real-hardware timer/firmware assumptions. The “test can fail” demonstration only injects one counter bug.

First try: build, run the three demos, then perform the report’s suggested counter modification and inspect the client outcome. Also read `abi/calls.h`, `program_stopped()`, and `processes_run()` before trusting the timing/state claims. A single-request trace through the monitor would be the quickest way to learn the state machine.

## Where I had to guess or jump ahead

- “The client was not told. It noticed only that the version in the answers changed.” What is “version”? Is it kernel metadata, or a field the counter writes? I needed the request/reply ABI earlier.
- “`init` takes the receiver away from the endpoint. The old counter still answers what it has taken.” How is takeover atomic, and what happens if the old counter never replies? Is there a timeout or drain rule? I needed endpoint ownership rules before this paragraph.
- “`init` asks it for the count, at an endpoint that only the two of them know.” Who creates that endpoint? How is “only the two” enforced? Is it destroyed afterward? Introduced too late.
- “At any time, at most one program is its receiver and may take requests from it.” What about queue full, permission to send, endpoint lifetime, receiver death, and concurrent send/take ordering? The summary promises “a page of rules,” but the reader has not seen it.
- “The kernel ended the program, and in the same microsecond the request got its fate.” How does the kernel find all requests held by a dying program, and why is this same-microsecond claim observable? The monitor schema and fate transition need earlier explanation.
- “An alarm that rings too early does no harm: the kernel looks at the time and goes on.” This needs the tick/accounting rule earlier; otherwise reprogramming avoidance looks like a correctness risk.
- “Raises the account until it is at most one turn behind the others.” The accounting units and wake-up algorithm are not defined.

## Contradictions or claims beyond what was shown

- “the first program is stopped and another version of it takes its place” clashes with “The old counter still answers what it has taken.” It is a drain-and-handover, not immediate stopping. Say retired/replaced after in-flight work drains.
- “The client was not told” is too strong if the reply carries a changed version. Better: the client is not told about replacement administratively, but observes a version change.
- “who takes requests out of the queue can change at any time” needs qualification: not during an individual atomic take, and not without `init` handoff. Otherwise it suggests concurrent receivers, which the next sentence denies.
- “it knows no program by name” sits awkwardly with “It starts exactly one, `init`,” program records, and monitor process IDs. It means there are no stable service names, not that programs lack identities.
- “nothing in it ever waits” is a design rule for kernel functions, not a claim that hardware, polling, or scheduling never delays work.
- “The client learns that nobody knows what has happened” is slightly stronger than the evidence: the kernel knows the request was taken and unanswered; it does not know whether the worker applied it.
- “The test for the rules found it in its first run. No compiler warning did” is environment-dependent unless compiler, version, and flags are specified.
- “A request that nobody has taken in time gets `EXPIRED`” must explicitly exclude the taken-but-unanswered case, since the surrounding prose says those must never be mixed—and that boundary is exactly where races occur.
- “Each program has its own memory” should retain the qualification that kernel mappings are present but protected; as written it sounds like complete address-space separation.

<summary>
This turn: Reviewed the draft as a new C developer, covering mechanism, traces, evidence, ambiguities, and overclaims.
Session so far: First prompt; no tools or files changed.
Issues: Several passages assume endpoint ownership, version semantics, and failure timing before defining them; wording overstates immediate stopping, client ignorance, and “no program by name.”
Next steps: Optionally trace one request through the repo and tighten the draft around endpoint/request state definitions and caveats.
</summary>
