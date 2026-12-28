## The problem

The guide describes milestone **M4**: turning a machine that can run isolated programs into a machine whose services can be installed, called, inspected, replaced and repaired remotely. There is no screen, so deployment and debugging happen over HTTP. Services are written in JavaScript (or C behind the same protocol), yet HTTP must remain usable when JavaScript fails. A replacement must preserve state, and one service must not be able to stop another.

Today, section 2 gives a narrow foundation: a nucleus schedules isolated programs and passes up to 64 KiB messages through endpoints; `init` launches programs from a bundle; a monitor on another processor drives the network adapter and serves TCP port 80; and Devloop has JavaScript grammar and generator code for describing services. The rest is largely a plan. The guide says everything after section 2 is proposed “until section 12 says otherwise,” but there is no section 12. Read literally, the ring, supervisor, HTTP service, QuickJS runtime, JavaScript host, installation, replacement, shell and generated documents are all still designs.

## A normal use

Suppose I send `counter.js` to `/services/counter`. The request must carry `Glimmung-Key`, distinct from the monitor’s kernel key. The HTTP service passes the source to `init` with an `install counter` line. `init` starts a fresh `js` process, asks it to `load` the source, and receives a description. It checks that every call offered by the old version is still present. It then removes the old process from the clients’ endpoint so new calls queue, asks the old process to `stop`, receives its state, asks the new process to `start` with that state, makes the new process the receiver, and ends the old one.

A client then asks `init` for a handle, reads the description, and generates a small client object. `c.increment(1)` becomes a JSON call at the service endpoint. The host validates the arguments, invokes the JavaScript function, and returns `{"value": ...}`. If the function is `async` and calls another service, the host continues serving other requests while it waits.

## A failure

If the new source does not parse, or its description is invalid, `load` fails. `init` ends the new process and leaves the old one serving. If the old process will not stop within one second, it is forcibly ended and the new one starts from the default state in its description — losing the old state. If the new one fails to `start`, the plan is to restart the old source with the captured state.

If a service later crashes, `init` restarts its source, at most three times per minute, but the state is gone. If a JavaScript request loops, the engine’s interrupt callback stops it after two seconds; a separate memory limit constrains allocation.

## First guesses

The first real guess came at the network boundary. Section 3 says port 80 belongs to the monitor and all other TCP messages go to programs. Section 8 then presents `/services/...` as HTTP routes, and section 1 uses `curl` without a port. I assumed either the monitor forwards those paths to the HTTP program or the monitor itself serves them; the document does not say. I also had to guess what “section 12” means and what “state that its description says” actually contains.

## Contradictions and open cases

**Replacement.** “Every old call must still be there” checks names, not argument types, return types or semantics. The state exchange has no schema or size limit. In-flight calls are not addressed: detaching the receiver makes new requests wait, but what happens to a call already running, or an async function with an outstanding request, is unstated. Stopping may save state while work is still mutating it. Concurrent installs, removals or controls of the same name are not serialized. If the old process was killed after a stop timeout, “restart the old source with the same state” is impossible. A crash between stop and swap leaves no stated recovery point.

**State.** It seems to be a JSON value returned by `stop` and passed to `start`, but it is not limited to that, validated, versioned or migrated. A new version may reject the old state. Crash recovery deliberately discards it. It is unclear whether pending promises, timers or partially completed calls belong to state, and `remove` says only “end it and forget it.”

**Rights.** Any program may apparently ask `init` for a handle to any service, while only `http` and `shell` receive management rights. That is not least privilege for service-to-service calls, and a service that can call `shell` might borrow its management authority. The guide says only `init` may send to a control endpoint, but also says `http` and `shell` may control services; I assume “control” means indirectly through `init`. It does not say whether handles can be forwarded, how rights are represented, or whether a replacement inherits the old service’s rights.

**Time limits.** The two-second limit is described both as time per request and as “how long the code may run from now on.” It is unclear whether awaiting another service counts, whether a service can reset its own limit, whether `load`, `start`, `stop` and generated documents have limits, and whether a timeout returns an error, kills the process, or triggers supervised restart. Circular service calls are admitted to wait until “time is over,” but the result is unspecified. The one-second stop limit is separate and can destroy state.

**Failure.** A crash is not defined precisely, nor is whether a crash during startup counts toward the three restarts. What happens after the fourth crash? What error do queued clients receive when a service is dead or removed? A busy service can occupy a shared ring or hold a client’s request indefinitely. The promise that one bad service harms nobody else therefore depends on backpressure, queue limits and timeout effects that are not specified. HTTP may remain alive when JavaScript fails, but if the engine cannot load at all, an operator can inspect or remove services but cannot validate and install a working replacement.

<summary>
This turn: Analyzed the M4 guide from a newcomer’s perspective, tracing normal and failure paths and identifying contradictions and unspecified cases.
Session so far: Single document-analysis request; no files or tickets were changed.
Issues: Unclear port-80 routing, absent section 12, state loss on stop timeout/crash, privilege propagation, time-limit scope, and replacement atomicity.
Next steps: Resolve routing, state schema/rollback, capability rules, timeout semantics, and crash/recovery behavior before implementing M4.
</summary>
