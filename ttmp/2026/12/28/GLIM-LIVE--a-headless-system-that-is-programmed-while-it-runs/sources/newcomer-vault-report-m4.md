## What problem it solves

The report is about replacing a running service without losing its data or letting a broken replacement remove the service. For a C or JavaScript developer, the novel idea is that the program’s **description** is data: the eleven JavaScript lines build objects and defer functions. Glimmung can therefore inspect the description before executing the service. Each JavaScript service runs in a separate process, so the operating system can kill a looping or memory-exhausting service without killing the others. A kernel queue called an endpoint has one active consumer, the “receiver”; changing that consumer redirects future calls.

## Normal use

A developer sends `counter.js` over HTTP to `init`. `init` starts a new JavaScript process and asks it to load the text and return its description. It compares old and new descriptions—new code must still provide old calls. While comparing, the old counter still serves. `init` then tells the old counter to *stop*: the old process stops receiving calls but is retained. Requests accumulate in the endpoint because it has no receiver. `init` gets the old state, starts the new process with that state, and waits for “ready.” Only then does the new process become receiver, and only then is the old process ended. A later `increment(1)` sees 41 and returns 42. The sequence is therefore: validate, reserve the new version, stop the old receiver, transfer state, start, switch, destroy.

## A failure

If the new description has a syntax error, wrong service name, or lacks `increment`, it is rejected before the old process is stopped. If the new process passes description checks but throws during `start`, the old process still exists with its state. `init` gives the state back and makes it receiver again. This is why the old process is destroyed last.

## What ran, and what remains open

The evidence comes from QEMU 8.2.2 with KVM, not a physical laptop. It includes HTTP requests, JavaScript services, six deliberately bad replacements, 100 replacements during 20,000 increment calls, and a “rogue” service exercising infinite loops, recursion, memory growth, self-imposed hangs, and process death. One test ran under Node with a kernel stand-in. Not shown: hardware deployment, persistence across power loss, service-to-service authorization, detection of a process that merely leaks memory while answering, or protection of the key in transit. A malicious new version can also lie during comparison; the report admits this.

## Where I first had to guess, and confusing passages

Early terms—“endpoint,” “receiver,” “interrupt,” and “the kernel’s list”—are used before their mechanism is explained. My first real guess was what `stop` means. I assumed it killed the process. Then:

> “It fails in `start`, after the old one has been stopped. The old process is still there, though, with its memory.”

So `stop` must mean “stop serving but retain,” while `end` means “destroy.” That distinction is central but arrives late.

Other passages needing interpretation:

> “`init` never waits for a service”

It plainly waits for answers; the intended meaning is that it does not block its event loop.

> “It never looks into what services say.”

It reads control lines such as `ready` and receives state. The narrower claim is that it does not parse or interpret JSON call/results.

> “Everything that can go wrong with a text goes wrong in the first half.”

False if “everything” includes runtime behavior: a version can start successfully and still calculate wrongly or corrupt the transferred state.

## Contradictions and overclaims

- “Nothing was restarted” conflicts with the old process being ended and a new process started. The machine and HTTP path were not restarted; the service was.
- “A bad version cannot take a service away” is stronger than the evidence. One observed start failure was rolled back; a failed rollback, lost state, or altered state is not covered.
- “The old one is ended only after the new one has said that it is ready” is true for *end*, but the diagram shows it is *stopped* before readiness. The two verbs are not defined.
- “Nobody else has less memory” is asserted without a shown measurement.
- A valid description does not imply a correct service. The report later concedes that a new version “could lie,” which limits the earlier safety claim.

## What I would try first

Build, start the VM, increment the counter, then replace it with a version that increments by ten. Confirm that 41 becomes 51. Next remove `increment` and verify that the old service remains. Only then try the `.stop(() => { throw Error('no') })` question, which probes the least-explained boundary: whether a failed `stop` still yields recoverable state and where that decision is made.

<summary>
This turn: Explained the report, traced success and failure paths, assessed evidence and overclaims, and proposed first experiments.
Session so far: Single analysis response; no files or commands changed.
Issues: Stop/end semantics and several absolute claims are unclear or stronger than demonstrated.
Next steps: Validate behavior with the suggested counter replacement and failing-stop experiment.
</summary>
