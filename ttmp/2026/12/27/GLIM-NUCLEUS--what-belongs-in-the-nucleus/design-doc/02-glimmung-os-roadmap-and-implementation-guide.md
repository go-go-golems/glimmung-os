---
Title: Glimmung OS roadmap and implementation guide
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/01-one-request-through-glimmung.md
      Note: Earlier nucleus study and experiments
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/scripts/03-counter.mjs
      Note: Executes the reference service grammar and generated client
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/counter.txt
      Note: Local output and limits of the JavaScript experiment
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/describetest.txt
      Note: Baseline from the F12 host description suite
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/tasks.md
      Note: Milestone outcomes
ExternalSources: []
Summary: Build Glimmung from a headless F12 boot to a self-hosted OS with programmable services and a shared Blink desktop.
LastUpdated: 2026-12-27T20:38:32.235796366-05:00
WhatFor: Explain the system boundary, reusable F12 code, developer interfaces and milestones.
WhenToUse: Start here before opening an implementation ticket or reviewing a change to the architecture.
---

# Glimmung OS roadmap and implementation guide

## 1. The first thing you should be able to do

Boot a Framework Laptop 12 with no working graphics driver. From a second
computer, ask it which programs are running. Send it a JavaScript service
that counts completed jobs. Ask the service to increment its count from
40 to 41. Replace the implementation while a client is using it. Find out
which instance answered, what it was allowed to do, and how long the
client waited.

Later, open the counter on the laptop itself. Its window is a web document.
The same call updates it. Still later, use a compiler on the laptop to build
a native implementation of the counter. Its clients should keep working.
Finally, build Glimmung from inside Glimmung and boot that build.

Those are stages of one operating system. The remote experiment exercises
many of the same mechanisms as the finished desktop. Every stage must
leave a system someone can inspect and a lesson someone else can repeat.

**Status and scope.** This is the parent design for `glimmung-os`, ticket
`GLIM-NUCLEUS`, 27 December 2026. It supersedes the proposed order in
guide 01, which remains the evidence for the original nucleus study.
At this revision the new repository contains research and a roadmap. It
has no operating system binary. Paths in the new tree, interfaces and
walkthroughs below are proposals unless explicitly identified as tested.

The first machine is the x86-64 Framework Laptop 12. The first development
setup has a host computer and a dedicated wired link through a supported
USB Ethernet adapter. The first boot artifacts are built on the host. The
long-term target includes a usable local desktop, multiple cores, persistent
applications and data, networking, power management, recovery and development
on the machine itself. Starting on one processor makes the order of events
visible. It does not define the eventual size of the system.

### What the examples assume

The exercises in section 15 take a recorded dependency graph, a small
model of one request, and a trusted checkout of the old JavaScript code.
The proposed live examples assume the machine and link above, an
authorized developer and the services identified in each example. The
counter lesson starts at 40 and accepts a finite numeric increment that
keeps the result representable. Its only caller here adds one. It teaches
delivery and replacement, not accounting for a durable sequence of jobs.
The settings example accepts whole percentages. Files, executable images,
network requests and device responses cross trust boundaries. The code
receiving them has to check their sizes, contents and authority.

### Four decisions that shape the whole project

- **JavaScript is a system primitive.** A standard installation can define,
  inspect, run and change services in JavaScript. Native programs expose
  the same service model. We can move expensive work to native code without
  asking every client to learn a new interface.
- **HTTP is the development UART.** UART usually means a serial device
  through which a developer can observe and control another machine. Here
  the developer uses HTTP from the first networked boot. The laptop needs
  neither a desktop nor a running script interpreter to report its state.
- **Blink is the common UI toolkit.** Applications supply documents,
  styles and scripts. Chromium's rendering engine, Blink, lays them out
  and paints them. A service can work before it has a window and can
  survive the loss of that window.
- **Compilation becomes a system primitive.** A program can ask for a build,
  inspect diagnostics and obtain an artifact. Running that artifact with
  particular rights is a second decision. This distinction applies equally
  to an interactive experiment and to building a new kernel.

The **nucleus** is the small part that runs with processor privilege. It
controls memory mappings, execution, communication and access to hardware.
Programs outside it implement policy. The first such program, `init`,
starts the others. A **service** is work offered through a named interface
whose implementation can be replaced.

```text
 developer workstation              local applications
 HTTP client and browser            Blink and V8
           |                              |
           v                              v
 native HTTP service               local UI bindings
           |                              |
           +-------- service calls -------+
                          |
      supervisor     registry       JS and native services
      inspector      compiler       storage and drivers
                          |
 ============ checked system calls and events ============
                          |
     nucleus: memory, execution, messages, device grants
       x86-64: traps, address translation, timers, IRQs
                          |
                  Framework Laptop 12
```

Read the drawing as a map of who may ask whom. It is not a startup
order. The web server uses an already running network stack. A local
button can reach a service without sending a packet. An early diagnostic
does not travel through Blink. Section 3 gives the boot order.

### How to read and use this ticket

Read sections 2 through 5 to understand the machine and the privileged
boundary. Sections 6 through 9 follow the counter from its declaration to
a remote request and a replacement. Sections 10 through 12 explain how
the same design supports hardware, a desktop and a compiler. Section 13
maps the proposed code. Section 14 gives the seven milestones and their
tests. Section 15 is a reading and exercise guide.

The parent fixes the architectural relationships and the demonstrations
that matter. A child ticket chooses wire layouts, algorithms, tool versions,
resource budgets and acceptance limits when it has evidence. A design
change that alters another milestone belongs back here. Nobody needs to
settle a graphics buffer format to start the loader.

## 2. What the first system taught us

The previous system is `book/kern/devloop` in the F12 repository. Its
source and the project reports in `go-go-parc` are evidence. They will
not be required to compile the new system. The most useful parts to carry
over are experiments that distinguish two apparently reasonable designs.

### A service can change while its address stays the same

In an early laptop run two clients each got 169 correct answers while an
echo service changed version 100 times. The last version had counted 338
answers. The two clients and the server agreed independently. The original
interpreters still ran in the kernel in this experiment. A later comparison
measured a short answer at about 10 microseconds inside and 13 outside.
These are different experiments. We inherit a test of replacement and a
reason to try isolation, not a performance prediction.

In the old code, `kernel/message.c` keeps a request for a service number
until an instance takes it. The process that takes it then owns the right
to answer. This lets us give the service a stable address without pretending
that a request which has already changed the world is safe to repeat.

### A small source file can depend on the whole system

In the ticket's first experiment, following the global symbol references
of `message.o` reached all 152 objects represented in one local build.
138 could also reach it. Removing the direct lookup of a service name
reduced the number of immediate providers from seven to six and left the
reachable set unchanged. One reason was this cycle.

```text
 message  -->  idle loop  -->  window surfaces
    ^                               |
    +--------- message event -------+
```

The arrows correspond to `loop_did`, `surface_due` and `msg_event`.
The measurement is about whole object files. It says nothing about how
often a particular function ran. That build is a separate sample from
the installed machine. Reproduce it from the recorded edges in section 15.

**Design consequence.** A service carries its own timeout into a common
wait operation. A window is never registered with the nucleus as a new
kind of work to poll. Link the nucleus from an explicit list and package
user programs separately. Adding a counter to the boot bundle should
leave every byte of the nucleus unchanged in a controlled build.

### A correct answer can still be too late

In run 50, generation 146, on one processor, the desk had to paint a menu
while a program with six threads repeatedly blocked and woke. The old rule
favoured threads that had given up a turn early. Each time the desk used
its whole turn it fell behind those workers again.

| Work beside the desk | Old rule | CPU share per program |
|---|---|---|
| None | 47.9, 46.9 ms | 47.8, 48.0 ms |
| Six workers | 972.2, 961.9 ms | 94.6, 95.4 ms |

These are pairs of medians from the laptop, not independent samples of
every frame. Giving a program a CPU account, shared by all its threads,
changed what a person experienced. A test with no competing work would
have missed it. We will record when a thread *became ready* and when it
*actually ran*. Those times answer different questions.

Another run changed both the depth of idle and the time before a forced
wake. The laptop used 0.42 W less, but the timing check flagged the
network twice. The log says `FAIL power.tickless`. This is not evidence
of two lost packets. The kernel detected work earlier than its previous
prediction allowed. Keep such checks alongside the power measurements.

### One rule for deciding what belongs inside

Ask what must remain true if the program making a request stops at its
next instruction. The nucleus must preserve ownership of memory, stop a
program from taking another's turn indefinitely, and prevent a new
receiver from answering a request taken by an old one. These conditions
survive any choice of JavaScript library.

Who should restart a service, which version to try, what source to show
a developer, which network to prefer and how to lay out a window are
decisions that can change while the machine runs. Keep them in programs
we can replace. A conventional kernel containing all these policies is
quicker to assemble initially. It makes a change to those policies require
a new kernel and complicates the failure experiment we started with.

## 3. From power on to the first HTTP response

At power on, firmware is running. The Unified Extensible Firmware Interface
(UEFI) defines boot services. Our loader can ask it for memory and read files
from the boot medium. Once the loader leaves boot services, the OS is
responsible for the memory it uses and for driving the devices it needs.
That transition is the first thing to make observable.

### What the loader hands over

Build a small UEFI application, a nucleus executable and a separate bundle
of initial user programs. A bundle is simply a collection of named images
and data available before any filesystem service exists. Give the nucleus
one boot record. The record describes where the objects are and which
ranges cannot be allocated. It does not describe the desktop.

```text
 Boot record, proposed contents
   format and size           how to read this record
   start kind and build      how to identify this run
   physical memory map       ranges and their firmware types
   occupied ranges           images, stack, tables, log, record
   initial program bundle    location, length, index
   firmware tables           where hardware descriptions begin
   early timestamps          readings before clock calibration
   optional framebuffer      emergency text if one is available
```

A physical address identifies a location in the machine's memory map.
A virtual address is the address a program uses. A page table tells the
processor which physical memory a virtual address refers to. The early
loader and nucleus can use different virtual addresses for the same
memory. Pass physical extents in the record and establish mappings before
following them. If a loader passes a pointer into its own address space,
the first switch of page tables can turn it into a meaningless value.

```text
 boot in firmware
     load and check the nucleus and initial bundle
     reserve the boot record, trace and initial page tables
     obtain the final memory map and leave boot services
     enter the nucleus on the prepared stack

 enter nucleus
     validate the record and establish exception handling
     reserve occupied ranges before giving out any pages
     switch to the nucleus mappings
     establish a monotonic clock and a one-shot alarm
     start init with the initial management rights
     return to the first user instruction
```

The M1 ticket owns the precise machine sequence, including the final
memory-map key, CPU control registers and exception stacks. Test what the
firmware actually leaves in the registers. F12 `kernel/kmain.c:602–609`
records a control bit that differed between firmware and simulator.

### How a headless failure becomes visible

Reserve a bounded log before the first allocator operation. Give each record
a sequence number, boot identity, timestamp, event type and small payload.
Use raw clock readings before the rate is known. Convert them using the
calibration for that boot. An overwrite must leave a detectable gap.
Avoid allocating memory or formatting long strings in the fault path.

An in-memory log helps only if someone eventually reads it. The bootstrap
must provide a way to retrieve a last failure before networking works.
The old F12 system preserves the beginning and end of a log in named
firmware variables (`kernel/kmain.c:194–224,236–258`). M1 should try
saving just the last failure record in a designated variable and
reading it back on the next boot. Check whether firmware runtime services are usable
after handoff and what storage they allow. A firmware variable is not
an appropriate destination for the regular stream of trace events.
An emergency framebuffer is useful when present. Prove retrieval
without it by triggering a deliberate trap and reading back the saved
instruction address. A successful
boot alone cannot test this path.

### The dependency order

A native program is compiled to run directly on the processor. A native
bootstrap set can run with neither JavaScript nor storage services alive.
The first networked boot should be able to answer a developer from that
set alone.

```text
 nucleus
   +-- init and native supervision
         +-- inspector reads the retained log and live counters
         +-- PCI discovery and device grants
               +-- USB host controller and hub enumeration
                     +-- USB Ethernet driver
                           +-- IP address and TCP service
                                 +-- native HTTP listener
                                       +-- system inspection
                                       +-- controlled recovery
                                       +-- JS shell when ready
```

The inspector can start while the cable is still negotiating. The web
server can report that the JS runtime has not started. The application
store may still be absent. Nothing needed to reach the machine may
require a script downloaded from that machine.

HTTP first means **the first externally interactive milestone is HTTP**.
There is no live HTTP reply before a working link, network stack and
listener. M1 and M2 establish the log, execution and communication the
network services require. They add no separate remote command protocol.
M3 includes the real device path needed for the link. The remaining
driver work belongs to M5.

## 4. The nucleus and its interface

A program needs memory for instructions and data, a way to be interrupted,
and a way to ask for work it cannot do alone. For a service that can be
replaced, there is a further requirement. Removing it must leave the
other programs with valid memory and an explanation of what happened to
their requests.

### The objects worth learning first

A **frame** is a physical page of RAM. An **address space** is a set of
mappings from virtual pages to frames, with permissions. A **process**
owns an address space, a CPU account and a set of references to resources.
A **thread** holds the registers, stack and wait state for one sequence of
instructions. Start with one thread per process. Keep what belongs to the
process separate so adding a second thread does not duplicate its memory
budget, rights or share of CPU time.

An **endpoint** is a destination for messages. It has a queue and at most
one active receiving process in the first design. A **capability** is
authority to perform specific operations on an object. A **handle** is
how a program refers to one of its capabilities. It is an index valid
in that program. Knowing the integer used by another program grants
nothing.

```text
 client handle 3  ---- call ----+
                                v
 init handle 8    ---- bind --> E  [request 7, request 8]
                                |
                         receive right
                                v
                          counter A

 after replacement: same E, receiver B
```

The numbers illustrate separate local tables. Each operation looks up
the entry in the caller's table, checks its rights and checks that it
still refers to the intended object lifetime. Recycling a slot must
never turn an old right into a right over its new occupant. The nucleus
creates the first process from the designated boot image and grants it
management rights. Thereafter a supervisor can pass only rights it holds,
restricted to the subset a child needs.

A global lookup that gives all callers the same privileges is initially
simpler. It cannot express a display service that accepts a presentation
acknowledgement only from the currently selected desktop. It also makes
a service name carry two meanings, discovery and authorization. Separate
them from the beginning.

### Memory and execution

On the first target, ordinary pages are 4 KiB. In a lesson, map virtual
address `0x400000` in two processes to different frames. Write 41 in one
and 99 in the other. Show both translations and both values. Then make
one mapping read-only and try a write. The fault should identify the
writer and address. The other process must still read its original value.

Record each allocation's owner and any mappings that borrow it. A program
can own private memory and reference shared bytes in an executable image.
Counting each mapping as an allocation overstates physical use. In a
December F12 measurement, executable images accounted for 1,101,308 KiB
and the process rows for 304,392 KiB. Killing a process need not free its
image. Ask who still holds the image before deciding there is a leak.

Begin with an eager loader for small, static x86-64 ELF programs. ELF is
the executable format whose loadable segments specify the bytes to copy,
where to place them, the extra bytes to zero and the access rights.
Check offsets, lengths, arithmetic overflow, address ranges, overlaps,
permissions, entry point and the memory budget. Never let a user image
select physical frames or writable mappings of privileged code.

As runtimes grow, separate reserving address space from committing RAM.
Allocate newly touched private pages on demand, share immutable image
pages and support mapped buffers. Large consecutive *virtual* regions
should not require equally long runs of physical memory. Make these
changes against measured startup and working-set needs, while preserving
the distinction between the owner and the borrowers.

### A proposed native API

The following reference groups operations by responsibility. Names are
sketches of calls in `lib/glimmung/`. They omit result types and calling
conventions. The binary contract, or ABI, lives in `abi/` and is shared
by the nucleus and native library. A child ticket fixes the actual register
layout and object encodings. There is no syscall for opening a browser,
running SQL or defining a JavaScript method.

```text
 space_create()                    -> space
 memory_create(bytes)              -> memory
 map(space, memory, range, rights) -> mapping
 unmap(mapping)

 process_create(space, limits)     -> process
 thread_create(process, pc, stack) -> suspended thread
 grant(child, handle, rights)      -> child handle, revocation key
 revoke(key)
 start(thread)     stop(process)     exit(result)

 port_create()                     -> endpoint
 bind(endpoint, receiver)          -> receive grant
 send(endpoint, bytes, deadline)   -> request
 wait(until)                       -> event
 take(receive_grant)               -> bytes, reply right
 reply(reply_right, bytes)
 clock_now()                       -> monotonic time
 trace_read(cursor, buffer)        -> next cursor
```

Construct a child while it is stopped. Map its image and stack, grant
handles and only then start it. For the first statically supplied
programs the library can combine these steps into a checked launch by
image. This list describes responsibilities, not a quota of separate
system calls.

Here `pc` is the first instruction address. A grant gives the child
a handle in its own table. The granting process keeps the key it can
use to withdraw that grant. A bind gives one receiver the authority to
take queued calls. A notification that E is ready does not transfer a
request. Only `take` does. For example, client and server observe
different events for request 7.

```text
 client    send(E, increment(1), deadline) -> request 7
 server    wait(deadline)                  -> E readable
 server    take(receive_grant)             -> increment(1), right R7
 server    reply(R7, 41)
 client    wait(deadline)                  -> reply to 7, value 41
```

The operation names above stand for encoded bytes. The receiver gets
a one-use right to reply. A service can call another service during a
request. A synchronous `ask` in the library
sends and waits for the corresponding reply. An asynchronous client
retains the request identity and continues handling other events. These
are two uses of the same transport. Start with one outstanding call per
client in the M2 lesson. Multiple pending requests and bounded queues
are required for the network listener and JavaScript promises.

Keep ordinary messages small and copied. Reserve room for completing
an accepted request or reporting its failure, including under memory
pressure. Give each producer a budget. A single slow receiver must not
exhaust the space needed for unrelated replies. Base limits on the
memory reserved for that purpose and demonstrated concurrent demand.
Move large payloads through separately granted buffers with checked
offsets, lengths and explicit release. A borrowed address from another
process is never a valid transport.

### One way back to user mode

A trap is the CPU's transfer into privileged code for a system call,
exception or interrupt. Entry saves enough state to resume the interrupted
thread. On the first CPU, serialize changes to runnable threads, waits
and request ownership. Use a saved register frame and an explicit pending
operation for blocked calls. Keeping a chain of sleeping kernel calls
would conceal which work is left on resumption.

```text
 on entry
     record cause and charge the elapsed turn
     retire expired requests
     handle the system call, fault or interrupt
     publish completions and update readiness
     choose among the ready threads
     arm the next required alarm
     if a thread can run
         finish its pending return and restore its registers
     otherwise
         recheck readiness and enter interruptible idle
```

The choice of thread and the choice of wake time are separate. Choose
the ready program with the least charged execution time, rotate ties
and bound any advantage left by sleeping. Charge elapsed execution to
a shared program account, even when siblings finish a turn together.
Start without accumulated credit for sleep. Compare a periodic client
with a competing calculation before giving the sleeper a measured lead.
The old desktop's allowance belongs to that workload.

Use a monotonic clock, which orders events independently of changes to
calendar time. Program a one-shot timer for the earliest deadline or the
end of a running turn. A sleeping CPU needs no turn-ending alarm.
Keep clock reads free of actions such as servicing a watchdog. Otherwise
a stuck loop that reads time can look healthy.

The basic wait rule is easy to violate. A receiver looks at an empty
queue. A producer posts a message. The receiver goes to sleep. If posting
only wakes sleepers, nobody will wake it for that message. On one CPU
the check and registration must be one protected operation. Recheck work
before entering idle with interrupts enabled. As cores are added the
same rule needs inter-CPU synchronization and a way to interrupt a remote
idle processor.

Record the reason a thread blocked, the time it became ready, its next
dispatch, the running owner in between and the alarm that ended idle.
For a program blocked until an answer, running another CPU will not
manufacture that answer. For an already ready thread, the missing fact
is who ran instead.

## 5. Programs that supervise other programs

The nucleus can end a process and recover its resources. Deciding which
image should run next requires knowledge of versions, dependencies and
operator intent. Put these decisions in native user code. Begin with one
`init` executable containing supervision and registry modules. Move a
module to a separate process when it needs a different failure boundary
or different rights. A separate server for each table would add startup
dependencies without helping the counter experiment.

### Distinguish the things that change

- An **image** is immutable executable or script content. Multiple
  launches can use one image.
- An **instance** is a running process with private state and a lifetime.
  Restarting the same image produces a new instance.
- A **service** has a stable name and a declared interface. The registry
  associates it with an endpoint and an active version.
- A **request** has its own identity and deadline. It belongs to the
  endpoint until taken and to a particular receiver thereafter.
- A **boot** gives meaning to process numbers, trace positions and other
  temporary identities. Include it in observations from another machine.

The registry answers what is available. The supervisor chooses what
runs. The inspector reports what happened. The HTTP server makes these
answers accessible remotely. No component needs to implement all four jobs.

### Starting services

Put the native boot dependencies in a small, readable launch plan. A
service description declares needs. A grant names what the supervisor
actually supplies. The supervisor checks the set before activation
and the nucleus enforces the resulting handles at use.

```text
 choose approved images and read their launch plan
 resolve required providers and check for startup cycles
 for each program whose necessary providers are ready
     prepare an isolated process with bootstrap handles
     start its thread, allowing only private setup
     receive its description and check the proposed interface
     grant approved operational handles and supply initial state
     activate the service and publish it when it reports readiness
```

There are two starts here. The CPU must be running the new program
before a JS declaration can produce a description. That process can
wait for admission before it runs its first operational callback.
The launch plan supplies initial dependencies. Check the description
against it before granting access to a provider or device.

An image can be present before the service is ready. A device can be
absent without preventing an unrelated service from starting. Express
optional devices as availability events. A network service cannot
require a settings database whose driver first needs the network.
Supply bootstrap settings with the image and let the running services
reconcile later settings.

A crash yields an exit record, including a fault location if one is
available. Remove dead bindings, retire requests, and release private
resources. A driver can have outstanding device accesses even after
all of its CPU instructions have stopped. Section 10 explains why its
memory requires separate treatment. The supervisor records repeated
failure and can delay, disable or revert a failing version. An
unconditional restart loop can consume the machine by starting programs
that immediately exit.

### Recovery has a boundary

If a counter fails, the HTTP inspector should still answer. If QuickJS
fails, native inspection and boot management should still answer. If the
USB driver fails, supervision may restart it, but a broken physical link
prevents remote observation during that interval. If the nucleus itself
hangs, no program scheduled by it can provide recovery. A separately
armed watchdog and a retained failure record are the remaining tools.

Test each failure separately. Document the last actor still able to do
useful work. Do not claim the network can diagnose its own loss while
the cable is disconnected.

## 6. The service language we already have

The strongest reason to keep the F12 JavaScript API is that a service
declaration already serves several readers. The runtime needs functions.
The supervisor needs data about dependencies. A client needs names,
arguments and results. A person needs examples. An editor needs a list
of legal words at the cursor. One declaration can supply all five.

**Reuse decision.** Bring over the proven JavaScript grammar, descriptions,
generators, fragments, examples and their tests wherever they still express
the intended behaviour. Begin with `js/grammar.js` and `js/describe.js`
from F12. Keep their source history and test fixtures traceable. Change
the bindings that reach the old kernel, particularly `js/host.js` and
`js/bench.js`, to use the new service library and explicit grants. Do
not make the old tree a build dependency. A new parser, a duplicate
grammar for native services or a second documentation database would
lose working behaviour with no gain to the nucleus.

### First, ask a service

Keep the existing `use` operation. The developer prompt below assumes
a service already installed under the name `counter`. F12
`js/bench.js:1066–1091` builds that client by supplying the generated
module with the host's functions for calls and subscriptions.

```js
const counter = await use("counter")
await counter.increment(1)
```

In Glimmung, `use` asks for an authorized binding. The result is a local
client object. Its method sends a message. The client never receives a pointer
to the remote function or the server's private state.

### Describe what answers

Here is the service declaration from the ticket's executable experiment.
It runs through the existing F12 grammar. It is a complete declaration in
a context that provides `service`.

```js
service("counter")
  .doc({ text: "Count completed jobs." })
  .state({ value: 40 })
  .call("increment", {
    doc: "Add amount and return the new count.",
    takes: { amount: "number" },
    returns: "number",
    run: ({ state, amount }) => {
      state.value += amount
      return state.value
    }
  })
```

To try the declaration in a running M4 system, let `counterSource` be
the text of that whole block. On a machine without a counter yet, an
authorized developer installs it, calls it and inspects the state.

```js
await bench.service("counter", counterSource)
const client = await use("counter")
await client.increment(1)                  // 41
await services.counter.eval("state.value") // 41
```

These are existing F12 operations. `bench.service` submits a declaration
to the supervisor. `use` produces an ordinary client. The last expression
asks for privileged evaluation inside the running service. The application
using the client need not have that permission. In F12 the destination
of the installation request was the kernel (`js/bench.js:1393–1398`).
In Glimmung it is the user-mode supervisor. The host exercise only runs
the declaration, generator and local call. It has no supervisor.

A **builder** is an object whose methods extend the description and
return a builder for the next word. `.state` supplies initial data.
`.call` describes one operation. The lambda passed as `run` is saved
until a call arrives. Evaluating this declaration must not increment
the counter.

When the declaration finishes, `done()` checks the parts together and
seals the description. The result contains plain data and a separate
list of executable functions. The plain data is an intermediate
representation, or IR. Here is a shortened view of the first call.

```json
{
  "name": "increment",
  "takes": { "amount": "number" },
  "returns": "number",
  "run": "fn 1"
}
```

The string `fn 1` identifies a function in this evaluation's function
list. It is neither the function's source nor a token another process
can invoke. Use the grammar's `call(id)` to resolve it locally. Publish
only the descriptive data needed by the recipient. A native service can
declare the same calls with `grammar({ program: true })` and implement
them in its compiled code.

### Run code at the intended time

There are three distinct moments. A lambda configuring a component runs
when the declaration is built. A handler runs in a live service after
a matching request or event. A dynamic description runs when someone
asks to read it. Executing all three at build time would make opening
documentation cause device operations and make live data stale.

The next example is a second service, not an extra copy of the counter.
It uses a **fragment**, a group of additional words attached to particular
kinds of component. The fragment lets a call expose a numeric field of
the state. It expands to the normal `returns` and `run` words.

```js
const counts = fragment("counts", {
  call: {
    count(c, key) {
      c.returns("number").run(({ state }) => state[key])
    }
  }
})

service("jobs")
  .use(counts)
  .doc({ text: "Follow a batch of jobs." })
  .doc(({ state }) => state.done + " completed.")
  .state({ done: 40 })
  .state({ target: 50 }, { until: "changed" })
  .setting("target", s => s
    .doc({ text: "Desired completion percentage." })
    .label("Goal")
    .range(0, 100, 1)
    .unit("%"))
  .call("target", {
    takes: { target: "number" },
    run: ({ state, target }) => {
      if (!Number.isInteger(target) || target < 0 || target > 100)
        throw Error("Expected a whole percentage")
      state.target = target
    }
  })
  .call("read", c => c
    .doc({ text: "Number completed." })
    .count("done"))
```

Follow `.count("done")`. The builder runs `count(c,key)` now. Its inner
function captures the name `done`. Later `read()` gets the field from
the current state. The static document says what the service does. The
live document says how many jobs it has completed. In the host experiment
it changed from “40 completed.” to “41 completed.” without changing the
declaration.

The range describes a slider. A percentage runs from zero to one hundred,
and this example takes whole percentages. The state supplies the current
value. A call with the same name changes it. Delete the `target` call
and keep the setting. The original grammar detected the omission while
finishing the description.

```text
setting "target": there is no call "target" to change it
```

A settings page can now build its control from data. The service still
checks the value because a script can call it without using the slider.
Use the same setting for the UI, interactive experimentation and saved
preferences. The M5 store gives the declared retention policy its effect
across a cold boot.

### Compose descriptions where they help

For an install plan, put a directed edge from each required provider to
the service that needs it. The result must be acyclic for dependencies
that require startup completion. A directed acyclic graph, or DAG, admits
an order with providers before consumers. The old grammar already exports
`order` for this purpose. Do not require every message sent during
execution to obey that order. A subscriber can call back after startup.

```text
                  clock
                 /     \
          recorder     jobs
                 \     /
                  report
```

The ticket script gives `order` a list that begins with `report`,
the last service that should start. It returned the following order.

```text
clock jobs recorder report
```

The two middle services could have started in either order.
Adding a requirement that `clock` wait for `report` caused the same
function to detect a cycle. This is a reason to reuse the grammar's
ordering function for service declarations. The native launch plan
must still be able to start the listener before there is a JS runtime.

A sample or shader computation can similarly benefit from an IR when
it must be examined, transformed or compiled. A direct change to the
running machine should be a direct operation. The following is an
illustrative session retaining the F12 developer vocabulary.

```js
const machine = bench.info()
const programs = bench.programs()
const jobs = await use("jobs")
await jobs.target(75)
await jobs.read()                         // 40
await services.jobs.eval("state.target")  // 75
```

The management calls require the corresponding developer grants. Supplying
a string to `eval` must not widen a user's access to the system.
Here `read` still counts completed jobs. Changing a preference has no
effect on the count. Keep inspection calls tied to the snapshot the
caller may see. Preserve the direct mutation for the agent that already
knows which target to set. A plan describing a future mutation would add
an extra step and no information to this example.

For editor assistance, start with `grammar().words()` and the service's
published shapes. The existing Proxy checks words against the current
component and the fragments in scope. Let completion and highlighting
use those same definitions, including which lambdas run when. Extend the
metadata exposed to the editor for fragment words where it is missing.
Keep static docs usable if live augmentation cannot run.

For instance, in `.call("read", c => c.… )` the component is a call.
Offer `returns` and `run` from the core, plus `count` after `.use(counts)`.
Use the word descriptions to explain those candidates on hover. In an
ordinary client, `jobs.` instead completes to `read` and `target` from
the published calls. A service editor and a client editor are answering
different questions. Neither needs to run a handler on each keystroke.

### What crosses into the new tree

| Existing F12 source | First port and check |
|---|---|
| `js/grammar.js` | Keep the builders, shape checks, fragments, diagnostics and ordering. Compare the sealed data and the location of a deliberate mistake. |
| `js/describe.js` | Keep the generators. Import a generated module and compare its calls with the typed docs. |
| `js/bench.js` | Retain `use`, client construction and the developer operations shown here. Bind them to the new registry, inspector and supervisor. |
| `js/host.js` | Retain the declaration and handler contexts, validation and lifecycle. Replace the old kernel entry points with the new native library. |
| `js/services/web/service.js` | Reuse the route vocabulary, documentation logic and test cases. Move routing and native recovery into the one early listener. |
| `js/drivers/flight.js` | Exercise the existing fragment that extends both services and calls when radio services arrive. |

The first useful migration test is already available. At F12 revision
`04c973355a6c` the host description suite reported **186 checks, 0 failed**.
It checks the service descriptions, generated functions, lifecycle
composition and driver grammar. Some hardware operations are represented
by stand-ins. This measures what we can reuse before writing a driver.

Keep the original tests with the parts they exercise. In particular,
use `host/describetest.mjs` for generator behaviour and the relevant
requests in `host/benchtest.py` for the on-machine contract. A successful
host run cannot substitute for those requests.

### Connect QuickJS to the system

Running a single interpreter inside the nucleus would give an early
prompt direct access to every device. One engine fault could also remove
the only way to investigate it. Start with the engine F12 already runs
without the graphical stack. QuickJS runs service code in an isolated
user process. The first port needs an allocator charged to its process, stack bounds, a clock, a way
to interrupt an unending computation, a module loader for the installed
bundle, and the event and message operations of the native library.
Keep its own exception records distinct from processor faults. A thrown
JavaScript error may end one request. A fault in the engine can end the
entire instance.

```text
 evaluate the declaration in a restricted context
 keep the function list and submit the description
 wait for the supervisor to admit the instance
 run start callbacks and report readiness

 while this instance is active
     take ready events and match replies to promises
     run eligible handlers and pending JavaScript jobs
     before sleeping, check for queued input again
     wait until an event arrives or a timer becomes due
```

Bound time spent draining ready jobs so a self-scheduling promise cannot
starve input. Schedule another turn when work remains. On stop, refuse
new ordinary deliveries, continue receiving replies needed to finish
existing work, and run stop callbacks in reverse installation order.
The existing grammar composes lifecycle functions. Preserve the test
that a failing cleanup does not prevent the next cleanup from running.

## 7. HTTP as the development interface

The first remote client can be a command-line tool on the workstation.
The second can be a browser showing a generated inspector. Both should
be able to ask what the system is doing before there is any display
driver on the laptop. HTTP is the external protocol. Local programs
still communicate through endpoints.

### How a request reaches a process

On the first wired configuration, the PCI bus lets us discover the
controller that operates the USB ports. Its programming interface is
called xHCI. The driver places transfer descriptions in memory. The USB
core enumerates ports and hubs and identifies the adapter. The USB
Ethernet Control Model (ECM) describes how to exchange Ethernet frames
and receive changes in cable status. F12 `kernel/cdc18.h:1–7` reports
ECM in the third configuration of the Framework RTL8156 card and the
second configuration of the simulated adapter. Read the descriptors
the device returns. Hard-coding either number would miss the other.

The network service obtains an address and implements the TCP connections
used by HTTP. Put packet processing, retransmission deadlines and link
state here. Evaluate the existing F12 stack and its loss tests first.
Retain working protocol code where its interfaces can be expressed in
terms of received frames, deadlines and outgoing frames. Remove direct
dependencies on the old kernel loop. Do not maintain a temporary TCP
stack and a second production one.

The native HTTP listener reads a bounded request, checks the caller's
authority and routes it to an operation. A client can send a header or
body in several TCP deliveries. It can also stop reading. Test both.
Bound parsing, concurrent work and buffered output. Keep recovery
requests serviceable when another client is watching a log or uploading
a large image. Native routes and routes registered later by services use
one listener and one routing policy.

### What a developer can ask

These are proposed paths for the new tree. Use one authority for the
development interface. Only the native inspection and recovery subset
is needed for the first networked boot. Every optional operation must be
discoverable along with the context in which it runs.

```text
 GET  /system                 boot ID, build, readiness
 GET  /system/log?from=N      retained records and cursor
 GET  /system/trace?from=N    ordered events and cursor
 GET  /system/memory          owners, free and held pages
 GET  /system/processes       live programs and CPU accounts
 GET  /services               service catalogue
 GET  /live?of=log,services   selected changes
 POST /system/install         stage a checked artifact
 POST /system/handover        request a new nucleus
 POST /system/reboot          request a reset
 POST /js/eval                developer shell in QuickJS
```

`/js/eval` selects the developer shell. It is not the evaluation context
of any service named in the submitted text. In the old implementation
`POST /eval` reached `shell.run` and `GET /status` returned machine state.
Use the new system-level names above. No compatibility routes are needed.
Keep the capability of the old program, image, file and screen tools in
the corresponding milestone tickets. A host tool that uploads a file in
pieces needs explicit offsets and the identity of the staged object.
It does not need to know how a kernel switches address spaces.

A long-lived client fetches a snapshot with a cursor and then follows
changes. If it misses part of the retained history, get a new snapshot.
A different boot identity invalidates a previous cursor. Events let an
observer update quickly. The snapshot is how it establishes what still
exists after a reconnect.

### The address of a service

Start at `GET /services`. For a service called `counter` the base is
`/services/counter`. In the reference below, `S` means that base and
`L` is a language name advertised by the service. A file path is relative
to its published bundle. No part of a client-supplied path names an
arbitrary file on the host or the laptop.

```text
 GET     S/                generated service overview
 GET     S/info            description, instance and interfaces
 GET     S/docs            service documentation
 GET     S/guides          available guides
 GET     S/guides/ID       a guide or published guide asset
 GET     S/ui/             UI entry or generated inspector
 GET     S/ui/PATH         scripts, styles and other assets
 GET     S/source          inventory of supplied source files
 GET     S/source/FILE     a particular supplied source file
 POST    S                 install or replace this service
 DELETE  S                 withdraw the installed version
```

The service overview is for a person. The machine-readable entry is
`/info`. It supplies the active version and instance, state of readiness,
dependencies, calls, events and optional interfaces visible to this
caller. A service can describe itself without shipping implementation
source. A compiled service that ships several source files can expose
them through `/source` even when there is no evaluator for that language.

The two service-management verbs use the same installation and
supervision machinery as the local developer API. A developer can post
a service declaration or a bundle with its UI and guides. For deletion
show whether removal exposes a bundled version or leaves no provider.
Do not equate removal with stopping one process.

### Language-specific URLs

Three choices are independent. In what language was the service
implemented? What language does its caller use? What language can
a developer evaluate at this service? Consider a database implemented
in C, called from a JavaScript client, which accepts SQL statements.
Those three answers are C, JavaScript and SQL.

```text
 /services/NAME/
   info    docs    guides/    ui/    source/
   LANGUAGE/
     import/
       src       GET    client library
       doc       GET    how to use that library
     eval        POST   evaluate submitted text
       src       GET    source defining the context, if any
       doc       GET    available names, limits and examples
```

```text
 GET  S/L/import/src     code that runs in the caller
 GET  S/L/import/doc     client signatures and usage
 POST S/L/eval           a line or program for the evaluator
 GET  S/L/eval/src       inspect the supplied evaluator context
 GET  S/L/eval/doc       how to write a line in that context
```

Use singular `doc` under both branches and plural `docs` for the service.
The `eval/src` resource describes the code behind the environment one
can evaluate in. For a scripted service this is its installed script.
It is not the last submitted expression, a history of inputs, or a copy
of its client library. Where there is no corresponding source, do not
invent one. A native service may give a JS sandbox a small set of
functions and provide just the documentation of that set.

An illustrative subset of `GET /services/db/info` follows. Field names
are provisional. Publishing the available operations avoids probing a
list of guessed languages. A capability check is still required when
the operation is used.

```json
{
  "name": "db",
  "written": "c",
  "languages": {
    "js": {
      "import": ["src", "doc"],
      "eval": { "where": "sandbox", "get": ["doc"] }
    },
    "sql": {
      "eval": { "where": "service", "get": ["doc"] }
    }
  }
}
```

The presence of `eval` in this sketch advertises POST. A language can
have only an import branch, only an evaluator, or both. The JS sandbox
for `db` can expose a read-only `query` even when a separately authorized
SQL evaluator can modify tables. Never infer SQL write rights from
permission to load the JS client.

### What is already proved by the old implementation

F12 `host/benchtest.py:1828–1836` checks all four JavaScript resources
for the battery service. To compare the two contexts, ask for the
following resources on a running machine with the JS counter installed.

```text
 GET  /services/counter/js/import/src    generated caller module
 GET  /services/counter/js/import/doc    typed caller interface
 GET  /services/counter/js/eval/src      installed declaration
 GET  /services/counter/js/eval/doc      names in the running service
 POST /services/counter/js/eval          body: state.value
```

The counter experiment in this ticket called the F12 generators
directly in Node. These excerpts show the text each path would deliver.
No HTTP server participated in the experiment.

```js
// GET /services/counter/js/import/src
export default ({ ask, listen }) => ({
  increment: (amount) => ask("increment", [amount]),
});
```

```text
 GET /services/counter/js/import/doc
 /** Add amount and return the new count. */
 increment(amount: number): Promise<number>;
```

The first is executable client code. The second is a typed description.
The generated evaluator documentation listed the local variable `value`
under `state` and the available `increment()` call.
The matching `GET /services/counter/js/eval/src` should show the
declaration from section 6. An authorized developer can then submit
`state.value` to `POST /services/counter/js/eval`.

For another language the two import representations can have the same
bytes. The F12 router serves a commented client module at both import
paths for Scheme, Common Lisp and Go. For example, the Scheme client of
a JS service can be read at `/services/counter/scheme/import/src`.
This does not give the counter a Scheme evaluator. For a future language,
add a generator to the description library and test its output in that
language. Add an evaluator only when a service actually provides one.

The F12 general evaluator route accepts a language and optional `/doc`.
Its `/eval/src` handler is specifically for JS. The new scheme generalizes
the source resource wherever meaningful. For SQL, use
`GET /services/db/sql/eval/doc` for the current schema and facilities
and `POST /services/db/sql/eval` to submit a statement. SQL has no
corresponding service script in this example. The C implementation goes
in the optional source inventory.

### Who is allowed to use the listener?

Treat the network as untrusted input even on the development link.
The first deployment is an explicitly enabled development interface
on the dedicated link. Before enabling control operations, the M3
ticket must establish authenticated, protected access for the host.
Use an established secure transport and provisioning mechanism. Keep
enrollment material independent of the optional database and out of
logs. The precise enrollment ceremony belongs to that ticket.

Separate read access from the right to evaluate, install, inspect private
source, change the boot image or reset the machine. Check authorization
at the receiving service as well as at the HTTP boundary. A developer
session must not become an ambient credential available to arbitrary
pages. Constrain browser origins, prevent cross-site submissions and
serve untrusted source as data. Test from an unrelated page as well as
from an authorized host. A cable and knowledge of the URL are not
credentials.

## 8. Follow one request from the workstation

We now have enough parts to explain the first interaction in section 1.
Assume the native listener is reachable, QuickJS is running, the host is
authorized, and the counter in section 6 is installed as instance A.
The command examples describe the proposed interface. The host tool
in section 13 supplies the authenticated connection. The lines below
show the method, path and body inside it.

```text
 GET /services/counter/info
 GET /services/counter/js/import/doc

 POST /js/eval

 const c = await use("counter")
 await c.increment(1)
```

The last expression should give 41. There are two requests at different
levels. The outer request asks the developer shell to evaluate code.
The inner request is an ordinary call from the shell to the counter.
Confusing these is how an evaluator accidentally becomes the only API
that native clients can use.

```text
 host          HTTP         JS shell        E         counter A
   |            |              |            |            |
   |-- eval --->|-- run ------>|            |            |
   |            |              |-- ask 7 -->|            |
   |            |              |            |-- take 7 ->|
   |            |              |            |            | 40 + 1
   |            |              |<--------- reply 7, 41 --|
   |            |<-- value ----|            |            |
   |<-- 41 -----|              |            |            |
```

1. The HTTP service validates the request and selects the shell associated
   with the developer's authority. It tracks this request independently
   of other connections. A slow shell cannot occupy the entire listener.
2. The shell asks the registry for `counter`. It obtains a client binding
   with an authorized handle. A generated library is code executed in
   the client. Generate it from the checked declaration or take it from
   an approved package. Do not grant arbitrary service-supplied code the
   privileges of the developer shell just because its name resolved.
3. `increment(1)` produces the operation name and argument list `[1]`.
   The native runtime sends the bounded representation to endpoint E.
   The nucleus sees handles, message bytes and deadlines. Only the
   service library needs to understand the argument names.
4. The shell registers a pending promise. Counter A receives the request
   and a right to reply to request 7. The runtime checks the declared
   arguments, prepares the handler context and invokes the stored lambda.
   The counter changes its own state from 40 to 41.
5. The nucleus matches the reply to the waiting request and makes the
   shell ready. When it gets CPU time the shell resolves the promise.
   The result goes back to the HTTP service and then the host.

Here is a proposed trace for the inner operation. Sequence numbers are
illustrative. In a real log, include the boot identity and timestamps.

```text
  91   shell       submit 7 to E
  92   counter A   ready because E has work
  93   counter A   running
  94   counter A   take 7
  95   counter A   reply 7
  96   shell       ready because reply 7 arrived
  97   shell       running
  98   HTTP        response prepared
```

A large gap from 92 to 93 indicates scheduling delay. A gap from 94 to
95 is time inside the service operation, which may include a wait for
another service. A gap after 98 could be transport delay. “Response
prepared” does not establish that the host received it. Record transitions
and identities by default. Avoid putting submitted expressions, message
contents and credentials in the diagnostic log.

### Where time can be lost

The web request has a time budget. A nested request should receive the
remaining budget, bounded by its own policy. Pass absolute deadlines in
the machine's monotonic time after converting the host's requested
duration at entry. Machines do not share a monotonic clock origin.
Exhausting the outer budget ends the host's wait. Work already taken by
a service can still have an effect.

A useful test delays the counter deliberately while a second connection
reads `/system/processes`. Check that inspection completes independently.
Then wake the shell just as the reply arrives. The wake means “look at
the queue again.” It must not cause the shell to return to unrelated
work without checking for the reply.

## 9. Replacing a service without restarting its clients

Suppose we reimplement the counter to keep a history. A client has a
handle for E and a typed method called `increment`. It should not need
the process number of either version. A stopped service, a failed
upgrade and an unresponsive handler are different cases.

### Planned change

A developer with installation authority posts a candidate to
`/services/counter`. The supervisor assigns the candidate a new image
identity. It validates the package and grants only the rights approved
for that service. The candidate describes itself privately while the old
process remains active. Compare its operation names, argument and result
shapes, declared needs and state expectations with the active contract.
For an incompatible change, publish a distinct interface explicitly or
reject the proposed replacement. A new implementation alone should not
invalidate clients.

```text
                active       queued work         candidate
 validate       A serves     A can take it       B describes
 detach         A drains     stays on E          B waits
 hand over      A stops      stays on E          B imports
 publish        retired      B can take it       B serves
```

Detach stops new deliveries to A. A private control endpoint remains
available. A finishes requests it has taken, including replies needed from
other services, and returns explicitly declared state. B imports that
state and reports readiness. Publish the new binding and its description
as one visible version. A reader of the registry must not see B's source
labelled as the implementation answering a call to A.

There is a real interval without a receiver. A request may arrive in
that interval and wait on E until B takes it or its deadline expires.
This approach costs queueing time during replacement. It avoids both a
permanent forwarding process and concurrent ownership of a device.

A candidate rejected during validation never needs possession of E.
If the candidate cannot start after A has stopped, supervision can try the
previous image with a compatible, cleanly exported state. Report the
attempt and the actual active version. Do not announce success just
because the package was received. A failed trial must not cause unbounded
restart attempts.

### An unexpected end

A does the increment and fails before replying. What should the
supervisor do? The client has no answer. The nucleus records whether
A took the request. Neither the nucleus nor the supervisor can generally
know whether A changed something outside its process.

The ticket's second experiment replaces the in-memory count with an
external count that survives A. Start at zero, submit one increment and
end A at each possible gap. The numbers are observed final values from
a small model, not a run of an OS.

| Last event before failure | Keep queued work | Retry unanswered work |
|---|---|---|
| Enqueued | 1, answered | 1, answered |
| Taken | 0, unknown | 1, answered |
| Incremented | 1, unknown | 2, answered |
| Reply accepted | 1, answered | 1, answered |

The middle rows are indistinguishable to the nucleus. Never replay a
taken request automatically. Settle the original caller with an unknown
outcome. Discard late replies by checking the request lifetime and the
receiver that took it. If the caller exits, remove its undelivered work
and retire its outstanding reply rights.

When a service needs safe retries across crashes, the service can store
an operation identity and the result in the same durable transaction
as its change. A unique number in volatile kernel memory cannot do that.
And a new process should not automatically import arbitrary state from
a crashed predecessor. The state might itself be the reason for the
failure.

### What lives how long

- A local variable normally ends with its instance.
- Declared handoff state can survive an orderly replacement. The next
  instance needs to understand its format.
- A setting marked `until: "changed"` expresses the user's intention
  that it persist. It survives power loss only after the storage service
  has actually committed it.
- Hardware handles, process identifiers, queued replies and memory
  pointers do not become persistent just because someone serialized
  their numerical values. Obtain fresh bindings on each new boot.

A new **kernel** is a separate operation. Stage and validate the new
image while the old system can still report a problem. Stop clients
before providers, drain external work, revoke device access, stop the
other CPUs, preserve explicitly retained ranges and then transfer control.
The next kernel must reserve those ranges before allocating. A successful
HTTP acknowledgement of a handover request is not proof of the new boot.
Reconnect and compare the boot identity and expected build.

## 10. Hardware, persistence and power

A driver understands a device's registers and command format. The
nucleus knows who owns the right to access them. That division is what
lets us experiment with a driver as a service without giving it all
physical memory. Putting a driver in user mode alone does not achieve
this.

### A device can outlive its driver

A USB controller can read and write memory on its own. This is direct
memory access, or DMA. The CPU's process page tables do not constrain
those accesses. An IOMMU translates the device's addresses and limits
its reach. The controller signals completions through interrupts. An interrupt
request (IRQ) lets the device ask for CPU attention. The
nucleus needs enough authority to stop access without waiting for a
broken driver to cooperate.

```text
 driver virtual address  -- CPU page tables --+
                                               |
                                            RAM frame
                                               |
 device address          -- IOMMU tables -----+
```

These addresses can be different numbers. Give drivers typed, explicit
values for each use. A CPU pointer written into a controller command
is not evidence that the device can reach the intended frame.

```text
 claim(device grant)              -> exclusive device lease
 map_registers(lease, region)     -> bounded register window
 dma_map(lease, memory, range)    -> device address and loan
 irq_bind(lease, vector)          -> event source
 dma_release(loan)                -> completion to observe
 release(lease)
```

The supervisor chooses an eligible driver. The nucleus checks that the
device and requested resources belong to its grant. It programs the
protection hardware, maps only eligible register regions and records
DMA loans. An interrupt records an event. The driver drains completions
and checks the device's status. Do not assume one interrupt corresponds
to exactly one finished command.

On owner death, revoke register access, prevent new device operations,
mask interrupt delivery and complete the hardware-specific shutdown.
Drain or isolate old work. Invalidate device translations and wait for
completion before allowing a frame to reach an unrelated owner. Where
a device can resume remembered work, require a verified reset or retain
the affected resources in quarantine. A timeout cannot prove a device
has forgotten an address. Use the same ownership records for release,
hot removal, kernel handover and suspend.

The F12 reports give two concrete regression tests. In a simulation a
USB controller wrote a final event after reporting itself halted. With
translation off the event landed in a page table. In a different test,
three old storage completions appeared after a new driver received its
buffers. Neither observation should be described as a demonstrated
failure of the new laptop kernel. They tell us what the teardown tests
must be able to detect.

M3 therefore includes safe grants for the USB controller, DMA memory
and interrupt routing. Test isolation on the actual configuration before
delegating device programming. M5 extends the same mechanism to other
devices and to recovery. Avoid a second privileged USB stack just to
reach the first milestone.

### Storage that can survive a restart

Start with a block provider in memory. Its clients read, write and flush
numbered blocks. Swap in the supported removable medium and run the same
tests. Keep experimental writes on a designated, identified development
volume. The F12 research disk and its installed OS are not targets.

```text
 settings, packages, service versions, application data
                       |
              database service
                  SQLite
                       |
         small storage interface (VFS)
                       |
          read / write / flush blocks
                 /             \
         memory fixture     card driver
```

SQLite expects its host to provide storage operations through a virtual
filesystem interface, called a VFS. The old `user/db/vfs.c` is a useful
example of implementing that boundary directly. The block provider
understands the medium. The database owns transactions. The store keeps
versioned packages and settings and reconciles the desired installation
with running services. None of these responsibilities requires SQL in
the kernel.

A write accepted by a service, an acknowledged flush and a row found
after power loss are three different observations. Compare SQLite results
with an independent host database. Interrupt writes in a controlled
fixture and check the recovered contents and database integrity. Verify
cold boot on the actual medium separately from a warm kernel change.
Add ordinary named files and streams for applications, sources, tools
and user documents. Do not make a SQL table the only interface every
ported application can use.

### Power, hotplug and suspend

A network interface has a longer lifetime than a particular cable.
Expose link present, address acquisition and usable connections as
separate states. On removal stop issuing work, revoke the old instance's
resources and notify clients. On return identify the device again. The
HTTP client may need to reconnect. A surviving service name does not
imply a surviving TCP connection.

Idle means there is no runnable work until an event or a deadline.
Suspend changes the state of the machine. A process's memory can survive
even though the interrupt controller, display engine or USB controller
has lost its configuration. Derive the list of affected services from
actual resource ownership, quiesce consumers before providers, restore
hardware before resuming clients and re-establish a consistent clock.
Decide explicitly which budgets count elapsed suspend time.

Measure the complete laptop and the processor package separately.
Record configuration, display state, link state, load, time spent idle,
wake sources and missed deadlines. A decrease in CPU activity does not
by itself establish longer battery life. Sleep experiments on the F12
require Manuel's go and someone at the power button.

## 11. A desktop built with Blink

The counter now has clients, a description and a UI directory. On the
workstation, a browser can already show its page. On the laptop we
want the same application model, including text layout, forms, input,
accessibility, graphics and audio. Blink is the UI toolkit for the
desktop itself as well as applications. A separately invented native
widget toolkit would require maintaining two ways to build every tool.

### Two JavaScript engines with different jobs

QuickJS runs long-lived system services and the developer shell in
ordinary user processes. The Chromium port supplies Blink and V8 for
web documents. A page's JavaScript owns its document and responds to
input. A service's JavaScript owns its service state. The fact that both
programs are written in JavaScript does not make their objects shared.

```text
 counter service (QuickJS or native)
       ^                         ^
       | authorized calls        | authorized calls
 workstation browser        local UI document
 via HTTP tools              Blink and V8
                                  |
                           surface buffers
                                  v
                      compositor and display
```

Use one toolkit across applications. This does not require one process,
a single web origin or one global JavaScript object for all windows.
The desktop manages windows, placement, focus and user choices. The
compositor combines pictures. The driver presents the final result.

### What the port must supply

Read F12 `user/browser/window.h` before reading engine internals. The
program needs a picture to paint, a way to obtain its resources, an event
source, a monotonically increasing clock, a way for a worker to wake the
main loop, and a way to submit changed regions. Build the Glimmung
implementation against the native system library. Keep Chromium-specific
types on that side of the interface.

The compiler and runtime work for M6 includes C++ support, memory
reservation and page protection, thread-local storage, synchronization,
timers, shared buffers and reliable process teardown. JavaScript code
generation needs an explicit executable-memory policy. A renderer
should not turn arbitrary writable shared data into executable code.
Measure the costs of page faults, copying, waking and holding image
memory with actual engine workloads.

The engine build also needs its data packs, Unicode data, fonts and a
record of the engine revision and patches. The original port drew on
a separate build tree. Make those inputs reproducible in the new build.
For each dependency first remove assumptions about Unix process startup,
files, environment variables and signals where Glimmung can provide the
needed operation directly. Record the remaining calls and why each
cannot be removed. Do not grow the nucleus into an implementation of
all the operating systems a library has previously run on.

### Follow a press to a visible number

1. A keyboard or touch driver records input. The desktop delivers it to
   the focused document, taking account of window coordinates and scale.
2. Blink dispatches the button event. A local client holding the counter
   grant submits `increment(1)`. The UI stays able to process input while
   the request is pending.
3. The response resolves a promise. The document changes its displayed
   number. Blink computes layout and paints the changed area.
4. The renderer submits a buffer, a generation and the changed regions.
   The compositor keeps the last complete picture until another is
   ready. It releases a buffer only after its final reader is finished.
5. The display service reports presentation. A completed paint and a
   visible frame are different observations. Measure the entire interval
   when the question is how long the person waited.

A stalled renderer must leave other windows and HTTP inspection usable.
In a first implementation copy changed rectangles into a compositor-owned
surface. This costs bandwidth but simplifies reuse. Introduce managed
buffer exchange after measuring copies and proving the lifetime rules.
A GPU implementation can change the work behind this interface.

### Keep the two browsing contexts distinct

A local application receives a narrowly scoped binding from the system.
An Internet page has a web origin and the standard web APIs. It gets
neither the local application's service handles nor the developer session.
Use separate processes and origin policies. Keep Internet navigation,
storage, permissions and user controls distinct. A local UI opening
an external URL must not carry a privileged bridge into the new document.
Serve application assets separately from privileged developer endpoints
even if both use a common HTTP implementation.

The old system had an instructive failure. A posted copy of the desk
could not acknowledge a picture although its source matched the
original. `kernel/names.c:936–940` checked `service_from_kernel`.
`kernel/service.c:178–182` excluded sent copies. In the new design grant
presentation authority to the selected instance after admission. Check
the grant and the outstanding presentation identity. Test an authorized
replacement and an unauthorized copy with the same name.

A different problem affected sound. A pending browser wake caused the
main loop to return to painting without looking for audio replies.
F12 `user/browser/glimmung.cc:1520–1540` changed the wake into a poll
with an immediate deadline. Check for an eligible message first. Track
queued audio, missed frames, ready time and paint duration separately.
A busy CPU does not tell us which reply went unread.

## 12. A compiler as an ordinary system facility

If a program can describe an operation, it should eventually be able to
ask the system to compile it. A compiler accepts an input representation
and target, reports diagnostics and produces an artifact. The artifact
can be inspected, tested, installed or discarded. Each action has its own
authority. Compiling the counter must not authorize it to become the
network driver.

Here is an illustrative future use. The input is a source unit accepted
by the selected compiler. This example makes no assumption that arbitrary
JavaScript can be compiled to a standalone binary.

```js
const compiler = await use("compiler")
const build = await compiler
  .module("counter")
  .source(unit)
  .target("wasm")
  .compile()

await build.diagnostics()
await build.inspect()
```

```js
await bench.service("counter", build.artifact)
```

Here `module` creates a local builder. Its terminal operation `compile`
submits a build request. Here `build.artifact` holds the validated program bytes
in the chosen target format. Use the same installation operation as for
the JS counter once a runtime for that format is available. A live
replacement is an explicit mutation. Keep the choice of backend, supported input languages and exact compiler API in
the compiler ticket. Start with a single bounded example for which an
independent result is available. When two operations in a computation
depend on the same node, a graph can express that sharing. A service's
description IR alone is not an executable representation of a lambda.

```text
 source or computation graph
             |
       compile request ----> diagnostic spans
             |
       checked artifact ----> test in a fresh process
             |
       admission decision
             |
       ordinary service replacement
```

A native target can be an ELF program. A WebAssembly target needs a
runtime with explicit imports and memory limits. Either should use the
same service contract as the script. Use the same test client against
the interpreted and compiled counters. Compare normal results, invalid
inputs, state transfer, resource use and what happens on interruption.
Record the target and artifact identity so a passing test cannot silently
exercise an old interpreter.

### What self-hosting has to prove

A useful compiler service is one result. Building the operating system
on the machine that runs it is a larger one. It needs source and artifact
storage, a build graph, compiler and linker, a way to generate the boot
bundle and a way to make a controlled transition to it. It also needs
enough memory and scheduling fairness to keep the machine responsive
during a build.

The F12 project already built a kernel inside a Linux guest on the
laptop. One source edit changed 92,414 bytes while leaving the file
length unchanged. Comparing only sizes would have missed it. A guest
build establishes a useful baseline. It does not establish that the
Glimmung toolchain can build itself or that Chromium was built there.

Use a known input and pinned tools for a controlled host and on-device
comparison. Record tool provenance, options, inputs and full output
identities. Compare bytes for outputs designed to be reproducible.
Explain differences before treating a result as equivalent. Then edit
a visible diagnostic on the laptop, rebuild without fetching missing
parts, boot the result, observe the changed diagnostic over HTTP and
repeat the counter test. Record whether the loader, nucleus, services,
toolchain and Chromium were rebuilt or taken from earlier artifacts.
A bootstrap build and complete self-hosting deserve separate evidence.

## 13. Where the code goes

These paths are the proposed Glimmung tree. Create files as the first
caller appears. A directory in this map does not require a process, a
library or a framework of its own.

```text
 boot/
   uefi/main.c       read files, obtain map, leave firmware
   image.c           load the privileged image
   bootinfo.h        boot facts shared with the nucleus
 arch/x86_64/
   entry.S           entry and register save / restore
   traps.c           exceptions and syscall entry
   paging.c          hardware page table operations
   interrupts.c      interrupt routing
   clock.c           counter and alarm hardware
   smp.c             additional CPUs
 nucleus/
   main.c            establish invariants and enter init
   memory/
     frames.c        physical ownership
     space.c         address space lifetime
     mapping.c       permissions and borrowing
   execution/
     process.c       creation, admission and teardown
     thread.c        saved state and runnable context
     scheduler.c     accounting and dispatch
     wait.c          readiness, deadlines and wakeups
   ipc/
     capability.c    rights and object lifetime
     endpoint.c      queues and receiver binding
     message.c       request and reply ownership
   device/
     irq.c           interrupt to event
     dma.c           device loans
     iommu.c         restricted device translations
   observe/
     trace.c         event records and readers
     accounting.c    resource ownership snapshots
 abi/
   calls.h           native entry contract
   events.h          message and event layouts
 lib/
   glimmung/         user calls, memory, waits and startup
   service/          native declaration and dispatch
   protocol/         shared encoding at service boundaries
```

There should be one definition of the boot record. Keep it in
`boot/bootinfo.h` for the two initial consumers. Move it to a shared
header if another producer such as kernel handover needs it. A service
protocol changes independently of the CPU entry convention.

```text
 system/
   init/             initial process and launch plan
   supervisor/       restart and replacement
   registry/         instances, descriptions and grants
   inspector/        snapshot and trace presentation
   http/             native listener and service routes
   shell/            developer evaluation context
 runtimes/
   quickjs/          engine port and host bindings
   chromium/         engine port, resources and windows
   wasm/             module execution if chosen as a target
   compiler/         compiler integration
 js/
   grammar.js        fluent declarations
   describe.js       clients and documentation
   host.js           service lifecycle and messages
   bench.js          developer operations and generated clients
   services/         common service fragments
   hardware/         register and device builders
   ui/               shared application bindings
 drivers/
   pci/  usb/  ethernet/  graphics/  sd/  nvme/
 services/
   network/  block/  database/  store/  compositor/
 apps/
   desktop/  inspector/  editor/  terminal/
 host/               build, deploy and remote experiments
 tests/              unit, simulation and hardware tests
 vendor/             pinned third-party dependencies
 book/               lessons over the actual source tree
```

### Build and dependency rules

- Build the loader, nucleus, initial user bundle and replaceable service
  packages as distinct artifacts. Keep a manifest that identifies the
  source revision, tools and contents of each. Validate that adding an
  application changes only the expected artifacts.
- Link the nucleus explicitly. Keep the runtime engines, network library,
  application names and web assets out of it. Keep user libraries on
  the user side of `abi/`. Check linked imports in the build.
- Build QuickJS, SQLite and the browser against their actual host
  requirements. Let undefined symbols and exercised code paths guide
  which library operations to supply. Avoid a generic compatibility layer.
- Give the host tools one definition of the development protocol. They
  should fetch the current service description just as an editor on the
  laptop would. Keep deployment scripts and hardware test logs with the
  change that required them.
- Use reproducible toolchain inputs and record the actual machine used
  for each measurement. The simulator checks software orderings. The
  laptop establishes device and power behaviour.

A useful review question for any patch is “If this component changes,
what must be rebuilt or restarted?” Replacing the counter script should
change a service package. Changing the JS runtime may restart its
instances. A corrected interrupt entry sequence requires a new nucleus.
If all three require the same operation, inspect the dependency graph.

## 14. Roadmap and implementation sequence

The seven open tasks in this ticket are outcomes. Each milestone gets
a child ticket with its code changes, decisions, evidence and lessons.
Split large device or runtime work further when a result can be verified
on its own. These are dependencies between demonstrations, not a ban on
investigating later work. In particular, characterize the JS grammar now
and collect the Blink port's requirements before freezing the ABI.

```text
 M1 boot and evidence
       |
 M2 isolated execution and communication
       |
 M3 native HTTP plus the first real device path
       |
 M4 live programmable headless system
       |
 M5 devices, storage, power and system services
       |
 M6 local applications with Blink
       |
 M7 compilation and self-hosting
```

### M1. Bootstrap

**Question.** What evidence survives when the first instruction after
firmware fails?

Build the image layout, loader and smallest nucleus that can record its
arrival, establish the memory map, install exception handling, calibrate
time and reset. Record the earliest failures independently of USB,
graphics and JavaScript. This is the place to establish the host build
command and a repeatable way to select a test image on the F12.

**Demonstration.** Cold-boot the laptop, recover an identifiable trace
of the running build and compare the occupied ranges with the loader's
record. Trigger a known fault in a test build. Retrieve its instruction
address after reset and identify the instruction from that build's symbols.
Check that no page supplied to the allocator overlaps retained memory.

**First lesson.** Draw the memory map at the firmware transition. Predict
which ranges the first allocation cannot use. Give the reader a deliberately
wrong fixture and show exactly which check catches it.

### M2. Nucleus

**Question.** Can a client continue while its provider is replaced?

Implement address spaces and user entry, then timer preemption, waits,
process teardown, capabilities and endpoints. Add the native startup
library and the first supervisor. Start with a client and two compiled
implementations of the counter in the same boot bundle. The name,
restart policy and counter protocol belong outside privileged code.

**Demonstration.** Run a spinner beside a client. Fault one program,
exhaust its memory allowance, attempt a reply from the wrong receiver
and deliver a wake at the edge of sleep. Inspect the trace and reconcile
page ownership. Switch the counter while requests wait. Repeat the old
two-client, 100-replacement G2 workload as a historical comparison.
Verify values, versions and totals. Introduce a wrong response to prove
the test can fail. Exercise the two sides of the take boundary separately.

**First lesson.** Stop the receiver before and after taking request 7.
Predict which process can answer and what the client will learn.

### M3. HTTP development UART

**Question.** Can another computer diagnose a machine whose graphics,
storage services and script engine have never started?

Bring up PCI discovery, device ownership and the USB Ethernet path.
Implement the minimal network stack integration, link state, native
HTTP listener, protected development access, inspection, staged upload
and recovery. Supply a host client that can discover the build, collect
logs and follow a machine through a reboot. Reuse the actual stack for
the rest of the operating system.

**Demonstration.** From cold boot with no graphics dependency, retrieve
the early records and live process list. Remove and reattach the adapter.
Reconnect from the host and identify any missing records. Send partial
requests and interrupt an upload while another client reads diagnostics.
Show that an unauthorized origin cannot trigger a mutation. Prove a
controlled reset and a kernel handover with an independently observed
new build identity, recording any limits of the recovery path.

**First lesson.** Follow one received Ethernet frame to the host's first
valid response. Compare a missing link, a missing IP address and a
listener that has not started. Each has a different last successful step.

### M4. Programmable OS

**Question.** Can a developer discover and change the running system
without rebuilding its nucleus?

Port the F12 grammar and generators with their tests, attach QuickJS
to the native service runtime and add the shell, language-specific
HTTP operations, live descriptions, events and replacement. Give a
native service a generated JS client and a restricted sandbox. Keep
the development listener and supervision usable without QuickJS.

**Demonstration.** On the headless F12, start from `/services`, discover
the counter, fetch all four JS resources, run the client and obtain 41.
Install an edited version while callers are active. Check a changed
dynamic document and continued state. Stop a looping script, crash
an engine process, install a bad candidate and confirm that native
inspection still works. Compare the nucleus binary before and after
changing only the service bundle.

**First lesson.** Trace the expression from section 8 and its generated
client. Change a declared argument and observe what changes in the
documentation, completion information and validation.

### M5. Hardware and persistence

**Question.** What must be given back before a resource can be reused?

Extend device grants to storage, display, input, audio, radio and the
remaining laptop hardware. Prove each device separately and then in
combination. Add the memory and card block providers, SQLite, versioned
store, files, settings and startup reconciliation. Extend the execution
model for multiple threads and CPUs, page sharing and the measured
requirements of the browser. Introduce hotplug, suspend and power work
as explicit device lifecycle operations.

**Demonstration.** End a driver with outstanding work. Record the last
possible device access and the first legal reuse of each buffer. Test
a revoked mapping from every CPU that could have cached it. Confirm
stored data and services after a real cold boot. Compare independent
database results after interruption. Bring a link and its clients back
after removal. Compare power and missed work in alternating states.
Plan suspend testing separately with a person at the machine.

**First lesson.** Follow a physical frame through allocation, a device
loan, driver failure and eventual release. Then follow a database change
through an acknowledged flush and a cold start.

### M6. Graphical runtime

**Question.** Can every local application use the same toolkit while
keeping its own state and permissions?

Port the pinned Blink and V8 build, its resources and the platform
functions from section 11. Bring up input, surface management, the
compositor and the desktop. Run a service-provided page first. Then
add multiple applications and independent Internet browsing. Use the
same UI model for inspection, editing and ordinary applications.

**Demonstration.** Open the counter locally. Change it from the remote
shell and from the local window. Verify the same service instance and
result. Replace the desktop with an authorized build and reject a
look-alike without its grants. Exercise input, painting, sound and
networking together. End a renderer and show that another window and
the HTTP inspector still work. Test the same web operation in the
appropriate local and external contexts and record their differences.

**First lesson.** Follow one press to a presented frame and identify
where work was queued, where it ran and where the response became visible.

### M7. Compiler and self-hosting

**Question.** Can the running machine explain and reproduce its successor?

Expose compilation through the service API. Establish one independently
checkable target. Use it for a real service before attempting the larger
toolchain. Add source editing, build planning, reproducible tool inputs,
artifact inspection and installation. Move the OS build onto Glimmung.
Keep track of remaining externally built inputs, including the engine.

**Demonstration.** Compile and run a component on the F12, compare its
behaviour with the original, then build and boot the system there.
Verify the booted build remotely and run the same headless and graphical
smoke tests. Rebuild after an edit made on the device. Inventory every
tool or artifact still supplied from elsewhere and mark partial builds
as such. Complete self-hosting includes the remaining required components.

**First lesson.** Compare an artifact's size with its actual bytes, then
show which running version answered a request after installation.

### When to check a box

A milestone is complete when the intended configuration runs on the
F12, the feature is enabled, another person can try it, and the record
contains the evidence and its limits. Link the child tickets, tested
revision, lesson and run log from the parent. A simulator pass can
settle a software question. It cannot establish that a physical device
behaves the same way.

For every child ticket, choose the simplest design that can pass the
demonstration. State the competing alternative and the observation that
would change the choice. Set numerical acceptance limits from workload
needs, a measurement or a known error bound before evaluating the result.

## 15. A first afternoon in the repository

You can try the following exercises now, before writing a loader. They
use ticket evidence or an existing trusted F12 checkout. Run from the
directory containing this ticket's `index.md`. The first two use Python
3. The third was exercised with Node 24.18.0 and the F12 source listed
below. Replace the path with the root of that checkout.

```sh
python3 -I scripts/01-dependencies.py sources/edges.txt
python3 -I scripts/02-at-the-cut.py
node scripts/03-counter.mjs /path/to/2026-12-24--f12-os
```

1. Find the `message`, `loop` and `surface` rows in `sources/edges.txt`.
   Predict what removing `service_name` changes. Compare your answer with
   `sources/dependencies.txt`. Replaying edges does not rebuild anything.
2. Find the only cut where automatic retry increments twice. Explain why
   the client cannot distinguish the two middle rows without help from
   the service. Check `sources/at-the-cut.txt`.
3. Compare the executable client, typed documentation and evaluator
   documentation in `sources/counter.txt`. The script uses the real
   grammar and client generator. It calls the generated JS client and
   handler in one host process, using a local function in place of
   transport. It checks that the three other generated clients contain
   the method name. It does not compile them. It tests the fragment,
   updates the live doc, applies the setting and detects a missing
   setter. It also orders the startup graph and detects the cycle described
   in section 6. It does not run HTTP, Blink or the proposed nucleus.

For a broader baseline, from the F12 root run the existing suite with
the local resource limits on the desk machine.

```sh
SHORT=1 tools/careful.sh node book/kern/devloop/host/describetest.mjs
```

The suite ran against a later checkout than the reading list. See
`sources/describetest.txt` for the full revision and result. The two
files that `03-counter.mjs` loads were unchanged between those revisions.

### Read the old source by question

Use the F12 repository at the following revision for this reading list.
Each short path starts under `book/kern/devloop/`. The source examined
for the earlier investigation was `c15741831b4f`. For the roadmap and
JS exercises the revision was

```text
204af8b2043e34359b91bdc8f08ee2b174cc08c1
```

- **How does execution begin?** Read `loader.c:329–433`, `kernel/start.S:1–20`
  and `kernel/kmain.c:567–630`. Follow the boot record and the switch
  to the new page tables.
- **How does a client wait?** Read `user/glim.c:83–108`, then
  `kernel/ucall.c:161–195,226–260` and
  `kernel/message.c:207–231,261–279,380–398`.
  Find the assignment that changes who can answer.
- **When is a service ready?** Compare `kernel/service.c:786–791,894–923`
  with `948–999`. Follow stop, start, publication and the receiver check.
  Inspect `user/kit/counter.c:12–23,43–47` for clean state export.
- **When can the processor stop?** Read `kernel/timer.c:1–21`,
  `kernel/loop.c:67–122`, `kernel/proc.c:866–938` and
  `kernel/waited.c:1–39`. Separate choosing a thread from observing it.
- **What does a declaration produce?** Start with `js/grammar.js:1–14`,
  `155–196`, `235–277`, `712–785` and `986–1036`. Compare
  `js/services/battery/service.js:58–86`,
  `js/services/sound/service.js:677–701` and `js/drivers/flight.js:1–43`.
- **What happens at runtime?** See `js/jsvm.c:445–451,553` and
  `js/host.js:26–65,360–399`. Follow `js/bench.js:1065–1102,1393–1402`
  for client construction, evaluation and installation. Compare the
  native declaration in
  `user/db/service.js:45–57` and the sandbox test in
  `host/dbtest.py:942–960`.
- **Who generates the routes?** Read `js/services/web/service.js:24–84`,
  `524–633`, `1091–1114` and `1188–1208` with `js/describe.js:9–80`,
  `248–263` and `293–333`. Compare `host/benchtest.py:1828–1837` and
  `host/describetest.mjs:36–54`.
- **How does the cable become reachable?** Read the opening comments and
  interfaces of `kernel/xhci18.h`, `kernel/cdc18.h`, `kernel/netup.h`
  and `kernel/net18.h`. Compare the policy in
  `js/services/network/service.js:1–8`.
- **Who might still reach memory?** See `kernel/devices.c:425–478,645–685`,
  `kernel/guard.h:1–24` and `kernel/kmain.c:835–853`. Inspect the actual
  protection configuration before claiming DMA isolation.
- **What survived?** Read `user/db/vfs.c:1–18,82–86`,
  `js/services/store/service.js:1–15`, `kernel/kept.c:1–22` and
  `kernel/handover.c:1–22`. A retained page and a durable row have
  different lifetimes.
- **What does a browser need?** Start at `user/browser/window.h:1–25`
  and `103–152`, then `user/browser/glimmung.cc:1520–1540`,
  `kernel/surface.c:1–12`, and the build inputs in
  `user/browser/engine.sh:1–14` and `user/browser/link.sh:1–34`.

### Measurements and reports

The original service replacement log is in F12 ticket `F12-SERVICES`,
under `ttmp/2026/12/24/`, `sources/06-replace-laptop.txt:1–3`.
Its workload is `scripts/06-replace.py`. The two hardware comparisons
are under `notes/hw-runs/`.

```text
2026-12-26-cycle50-gen146-how-fast-is-the-desk-2.txt
    lines 143–147, menu latency under competing work
2026-12-25-cycle49-gen1-power-idle.txt
    lines 19–24, idle power and the failed timing check
```

The project reports live under `go-go-parc/Projects/2026/12/DD/` at
revision `b440fa66ba1d`. Each title below follows the filename prefix
`PROJECT REPORT - F12-OS - `. The numbers at left are days in December.

- **24 · Glimmung, a kernel that runs JavaScript and starts its own
  successor**, lines 255–269. Read the USB write after halt and the
  failed network diagnosis.
- **25 · Where a question waits while its service is replaced**, lines
  95–124, 163–185 and 425–427. Distinguish the early in-kernel workload
  from the later isolated implementation.
- **25 · Documentation that a running system gives about itself**, lines
  35–43 and 260–266. See why a live service needs a live description.
- **26 · Three steps from waiting to resting, and two meters that
  disagree**, lines 95–142. Compare the prediction with the network
  detector and the measurement.
- **26 · What a device remembers when its driver has gone**, lines
  95–128. Follow three old completions into a new owner's pages.
- **26 · A kernel that is built on the machine it runs on**, lines
  26–33, 154–170 and 265–270. Separate building in a guest, checking
  the output and booting a complete system.
- **27 · What happens between a store and a running thread**, lines
  184–218. Read the correction about elapsed turns and shared accounts.
- **27 · Why seven browser builds stayed in memory**, lines 26–48 and
  271–295. Compare memory retained for images with storage on the card.
- **27 · How Glimmung runs two browsers**, lines 29–47 and 247–261.
  Follow the distinction between caller identity and source identity.
- **27 · When drawing the sound room interrupts audio**, lines 232–249
  and 283–285. Find the point where a wake impeded useful work.

## Later

- **Binary encodings and budgets** belong to their first consuming child tickets, where memory and latency can be measured.
- **Further language runtimes** follow the first JS client and SQL evaluator. Each adds only the import or evaluation operations it can actually provide.
- **Engine and compiler backend choices** need a pinned build and independent workload comparison in M6 and M7.
- **Exact hardware protocols and power thresholds** require a device ticket with primary references and laptop evidence.
- **Other machine ports** wait for a second concrete target. The first implementation teaches the F12 directly.

The next implementation ticket is M1. Start it with a drawing of the
memory ranges in the boot record and the precise failure record a
developer should be able to recover. The first finished experiment is
a boot whose result someone else can verify without seeing the screen.
