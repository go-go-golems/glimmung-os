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
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/scripts/04-debug-partition.py
      Note: Card layout and saved debug history, tried on an image file
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/tasks.md
      Note: Milestone outcomes
ExternalSources: []
Summary: Build Glimmung from a headless F12 boot to a self-hosted OS with programmable services and a shared Blink desktop.
LastUpdated: 2026-12-28T11:30:00-05:00
WhatFor: Explain the system boundary, reusable F12 code, developer interfaces and milestones.
WhenToUse: Start here before opening an implementation ticket or reviewing a change to the architecture.
---

# Glimmung OS roadmap and implementation guide

## 1. What does it take to run one line of JavaScript?

Imagine that you are building the operating system for a Framework
Laptop 12. Its x86-64 processor can execute instructions, but you
have no software yet to put a picture on its display. You change a
program and start the laptop.
The screen stays black. How do you tell whether your program ran?
If it got stuck, how do you replace it without losing the rest of
your experiment?

**Glimmung OS** is the system we want to use on this laptop every day.
We want to inspect it from another computer before the laptop can draw
a window, change running programs in JavaScript, and eventually use
the laptop itself to edit, compile and boot its successor. The call
that will guide us through the design is small enough to understand
on paper.

You need to be able to read a JavaScript function and a little C.
We will introduce the operating system concepts as we need them.
Two computers appear throughout. The **host** is the workstation you
already use to build and test code. The **target** is the laptop
running the OS you are building. We abbreviate the laptop's name to
**F12**. A **headless** experiment needs no working target display.

### The service we want to run

Suppose several programs need to share a count of completed jobs.
If each program used its own variable, there would be several answers.
Instead one program owns the count. Other programs ask it to add a number
and return the result. The named operation they can ask for is part of a
**service**. A program using it is a **client**. In the proposed OS,
a client could make a request like this in JavaScript.

```js
const counter = await use("counter")
await counter.increment(1)
```

The first line obtains a client for `counter`. The second asks it to
add one. The JavaScript keyword `await` pauses the calling code until
the result is available. The system supplies `use` above and `service`
below. A **declaration** is ordinary JavaScript that describes a
service to the system. The chained methods add details to the same description.
Read the next example in two passes. First find the initial value.
Then find the function that runs when a request arrives.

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

What is the count immediately after the declaration? It is still 40.
The system has recorded the function in `run`. Only the subsequent call
supplies `amount = 1`. The function then changes the service's own
`state.value` to 41 and returns 41 to the client. A second call on the
same running copy would return 42. Each fresh walkthrough in this guide
starts at 40 unless it explicitly continues the previous one.

We use a finite numeric increment whose sum stays representable. The
lesson is how to deliver one operation. Durably recording which jobs
completed is a different problem that we will encounter in section 9.

### What you can verify today

Two projects use the name Glimmung. The earlier project built a working
experimental OS for the F12. We call that implementation **devloop**,
after its source directory. The new repository, **`glimmung-os`**, starts
the implementation afresh. This guide is its design. There is no new OS
binary here yet. Section 2 introduces the predecessor from the beginning.

**Host exercise.** We ran this declaration on the workstation with
devloop's JavaScript tools. Here are two lines of the recorded output.

```text
increment(amount: number): Promise<number>;
local result 41
```

The first line describes what a client can ask. The result is a promise
because the answer can arrive later. The second line is the value the
exercise obtained. It called the real generated JavaScript client and
the real handler in one host process. It did not send a network packet
or start the laptop. The work of the OS is to preserve that simple call
when the two programs have separate memory and either one can stop.

**With just this guide**, cover the `run` function and try to explain
from the remaining declaration what a caller can know. It knows a name,
an argument and a result type. It cannot deduce how the result is
calculated. That distinction will matter to both the editor and compiler.

**With the source trees**, open this guide's ticket directory in
`glimmung-os`. It is the parent of `design-doc/` and contains `index.md`
and `scripts/`. Section 15 gives the full path. With Node.js and a
trusted checkout of the earlier F12 project, run the following there.
Replace the argument with the directory containing `book/`.

```sh
node scripts/03-counter.mjs /path/to/2026-12-24--f12-os
```

If you have only the new repository, read `sources/counter.txt` and try
the Python exercises in section 15. They need no earlier checkout.

### Who is allowed to do what?

A defect in the counter should not let it overwrite another program's
memory or stop the laptop from answering a developer. The processor has
a privileged mode in which code can change memory protections and
control hardware. We call the code that runs with this authority the
**kernel**, or **nucleus** in this design. Ordinary programs run in
**user mode**. To do something that requires privilege they make a
checked request to the nucleus, called a **system call**.

The nucleus starts a first user program, `init`. To see what `init` and
the other programs must arrange, follow the counter's life.

1. The **supervisor** starts a copy of the counter. The packaged code is
   its **image**. The running copy with a particular count is an
   **instance**. A replacement starts a different instance.
2. The **registry** records which service is available under `counter`.
   A client asking for that name gets permission to call it only if
   authorized. The destination of those calls is an **endpoint**. It
   holds requests in a queue until a program takes them. The nucleus
   keeps the queue alive while the receiving program changes.
3. The **inspector** lets us see which instance is running and whether
   a client is still waiting. The same inspection must work even when
   the counter is broken.

These are responsibilities. For example, the first supervisor and
registry can be parts of `init`. The drawing shows two ways to reach
one service. Every component below the first line runs on the laptop.

```text
 workstation sends an HTTP request
                 |
                 v
 laptop HTTP listener                  local window
                 |                          |
         developer's JS shell          button handler
                 |                          |
                 +---- increment(1) --------+
                            |
                 nucleus queues the call
                            |
                      counter instance
                        40 becomes 41
```

The HTTP listener is a program that accepts network requests. The
shell is a program that evaluates a developer's JavaScript (JS). Both clients
use the service interface. Only the remote path needs a network.
The local window can come much later.

### Why these four facilities belong in the OS

- **JavaScript** lets a developer express and replace a running service
  with the declaration you just read. Calling it a system primitive
  means the standard system supports it directly. The interpreter need
  not run with kernel privilege.
- **HTTP**, the request and response protocol used on the web, gives
  the host a way to ask questions and issue commands.
  Developers often use a serial channel provided by a device called
  a UART to inspect and control a machine before its screen works.
  Here HTTP is our first live development interface. During development
  a separate small kernel, the **monitor**, serves it. It keeps answering
  when the nucleus has stopped. The finished system has an HTTP service
  of its own, which is an ordinary program.
- **Blink**, Chromium's engine for laying out and painting web documents,
  gives the desktop and all applications one user interface (UI) toolkit. The counter
  can acquire a window without acquiring a second implementation.
- **Compilation** eventually lets a program turn source into a runnable
  artifact on the laptop. We can replace the counter with compiled code
  behind the same calls. Permission to build and permission to install
  the result are separate.

### Reading order and construction order

This document is guide 02 of the **GLIM-NUCLEUS** roadmap ticket. It
supersedes the implementation order in guide 01. A ticket is the folder
where we keep a design, its tasks and the evidence for them. Each M
number denotes a milestone in the new project.

| Milestone | What becomes possible on the laptop |
|---|---|
| M1 | Boot and recover evidence of a failure with no screen. |
| M2 | Watch, stop and restart the nucleus from another computer. |
| M3 | Isolate programs and switch the receiver of a call. |
| M4 | Install and call the JS counter over HTTP. |
| M5 | Keep data across power loss and manage the rest of the hardware. |
| M6 | Use the same service from a local Blink desktop. |
| M7 | Compile a component and ultimately rebuild and boot the OS itself. |

**A second processor.** Since 28 December 2026 the nucleus is also built for
AArch64. The laptop stays the target, and x86-64 decides the order of the
milestones. AArch64 follows in the simulator and under KVM: it has M1, M3, M4,
the drivers and storage of M5, and a monitor that only observes. Its purpose is to
keep what depends on a processor in one place, `arch/`, and to let somebody with
an Arm computer take part. No milestone waits for it. A change that breaks its
build is repaired in the same piece of work. Ticket GLIM-TWO-ARCHES.

The order of explanation follows the questions raised by the call.
Section 2 explains why we are starting again. Sections 3–5 build up the
machine that can run a service. Sections 6–9 follow the JavaScript,
network request and replacement. We study the declaration before its
HTTP addresses so you know what the addresses refer to. In the actual
build HTTP comes first, in the monitor. Section 3 introduces it, and
every later milestone is developed with its help.

Sections 10–12 extend those mechanisms to devices, a desktop and a
compiler. Sections 13–15 are the implementation map, milestones and
optional evidence. The new interfaces and file layout are proposals.
Files and paths
attributed to devloop refer to the older repository. We use short
paths relative to `book/kern/devloop/` for its code.
A child ticket settles the low-level details needed for each milestone
and brings changes affecting other milestones back to this guide.

## 2. Why build a new OS when devloop already worked?

### What devloop was built to find out

The original F12 project set out to teach how the hardware in one real
laptop works. A list of devices can tell you a network controller
exists. To show you can use it, you have to
configure it, deliver a packet to a program and get a reply back to
another machine. A **driver** is the code that knows how to issue those
device-specific commands and interpret their results.

Each lesson needed a small system to run the experiment. Soon it was
useful to run many experiments together. Could the same laptop still
answer over the network while drawing its desktop or saving a database?
The code for that integrated system grew in `book/kern/devloop/` in the
F12 repository. It acquired a program to start the system from a
microSD card, a kernel, programs written in C and JavaScript, networking,
storage and a browser-based desktop. It ran on the laptop itself.
The separate project reports in `go-go-parc` describe what the authors
tested and which assumptions failed.

An important part of devloop was the way people worked on it. From a
workstation they could send the laptop a new program over HTTP, ask
the running program a question, change its source and send it again.
Even the kernel could load its successor without switching off the
laptop. That made experiments quick. It also made it possible for a
feature that started as a local experiment to become a dependency of
nearly everything else.

We want to keep that way of working while making each part of the new
system understandable and replaceable on its own. Two experiments
explain what to keep and what to separate. You need no familiarity
with the earlier source tree to follow them.

### Could a client keep working while we replaced the service?

A client can keep running while the program it calls is replaced.
But what happens to a request it has already sent? The devloop team made a test in
which it would be easy to tell a missing or misplaced answer from a
correct one.

The service was called `echo`. Two other programs repeatedly sent it
numbers. For each one it added one to a running count of answers, then
sent back the number it had received and the version of its own code.
The host kept installing new versions of `echo` while both clients
continued asking. Consider an illustrative exchange.

```text
 first client asks for 17     receives 17 from version 6
 host installs version 7
 second client asks for 29    receives 29 from version 7
 first client asks for 18     receives 18 from version 7
```

Each client could check that it got its own number back, that it never
went backwards in version, and that no answer was missing. Checking
the count in the last instance was an independent test of whether the
service handed its state to its successors. Here are the actual totals
from the laptop, after 100 replacements.

| Observer | Observation |
|---|---|
| First client | 169 correct, none wrong or missing |
| Second client | 169 correct, none wrong or missing |
| Last instance of `echo` | 338 answers counted |

The total is interesting because 169 + 169 equals 338 even though no
single instance served all those requests. A replacement could have
answered correctly yet lost the accumulated count. The test would have
caught that. It tested orderly changes. It did not establish what would
happen if the service crashed after changing something outside itself.

A local queue inside each instance would disappear with that instance.
Devloop instead kept unanswered requests in the kernel. The important
step in its `kernel/message.c` was taking a request. Before that step
a request could wait for the next receiver. After that step only the
receiver that took it could answer. Sections 4 and 9 show how the new
design preserves that rule.

There was another choice. The JavaScript interpreters in this first
experiment ran inside the kernel. A fault there could affect the whole
machine. Could we afford to put a service in a separate user program?
A later comparison timed the same short answer at about 10 microseconds
inside and 13 outside. Paying about three extra microseconds for that
call was a reasonable trade for isolation. These are observations of
the older implementation. We have no timing result for the new one.

### Could we keep messaging and leave the desktop out?

Suppose we copy the old message code into a new kernel and leave out
the graphics code. Will it link? A C compiler usually turns each source
file into an **object file**, such as `message.o`. If that file calls a
function defined in another object, the linker needs a definition for
it. Draw an arrow from the file that needs the definition to the one
that supplies it. Following arrows shows what else a seemingly small
piece of code depends on.

In one local build the messaging code told the kernel's idle loop that
work had occurred. That loop checked when windows needed attention.
The code managing the window images could send a message event. Here
is one cycle, with the names of the functions on the arrows.

```text
 message.o  --loop_did---->  loop.o
     ^                         |
     |                     surface_due
     |                         |
     +------msg_event------ surface.o
```

The ticket's first Python exercise follows these references. From
`message.o` it reached all 152 objects represented in the sample. Of
those, 138 had a path back to `message.o`. We tried ignoring one direct
lookup, `service_name`. That reduced the immediate suppliers from seven
to six. **All 152 were still reachable.** The cycle above was intact.

This measures references between whole files. It cannot say that a
particular request drew a window, or predict the size of a final binary
after unused code is removed. It does show why moving the name lookup
alone would leave the old dependencies in place.

In the new design the window program decides when it needs to wake and
tells the nucleus a time. The nucleus can wake any program at a requested
time without knowing what a window is. A practical check follows from
that decision. Build the nucleus, add a new service to the separate
collection of startup programs and build again with the same tools.
The bytes of the nucleus should remain identical. Section 3 adds a
second check of the same kind. The nucleus we ship must be the same file
as the nucleus we debug.

### One rule for deciding what belongs inside

Ask what must remain true if the program making a request stops at its
next instruction. The nucleus must preserve ownership of memory, stop a
program from monopolizing the processor, and prevent a new
receiver from answering a request taken by an old one. These conditions
survive any choice of JavaScript library.

Who should restart a service, which version to try, what source to show
a developer, which network to prefer and how to lay out a window are
decisions that can change while the machine runs. Keep them in programs
we can replace. A conventional kernel containing all these policies is
quicker to assemble initially. It makes a change to those policies require
a new kernel and complicates the failure experiment we started with.

That gives us a starting point even before we can run a counter. The
first code must keep track of the memory that each part of the system
already occupies. On a cold boot, who knows where those bytes are?

## 3. How can we learn what happened before a screen works?

### Who loads the first instruction?

At power on the laptop runs **firmware**, software supplied with the
machine. A cold boot begins here. The firmware implements a standard
called the Unified Extensible Firmware Interface (UEFI). That standard
defines services our **loader**, the first program we supply, can use
to read files and obtain memory. On the earlier F12,
the firmware could start `EFI/BOOT/BOOTX64.EFI` from a microSD card.
A separate development card lets us try the new loader without changing
the earlier bootable system or Ubuntu on the internal SSD.

This also explains an apparent circular dependency. How can a computer
load a storage driver if it needs that driver to read files? The loader
uses firmware while it is available. It reads the nucleus and a
**bundle**, a collection of named images and data, into memory before
leaving firmware boot services. The OS can then start its own drivers
from the bundle. It must take responsibility for memory and devices
once boot services end.

### Which addresses will still mean the same thing?

RAM is divided into fixed-size blocks called physical **frames**.
A **physical address** identifies a location in the machine's physical
address map. An instruction in a program uses a **virtual address**.
The virtual addresses are also grouped into fixed-size blocks,
called **pages**. The processor uses a **page table** to translate the
page containing an address to a frame and to check access permissions.
A **mapping** is one such association.

Suppose the loader sees the bundle at virtual address `0x800000`.
After the nucleus selects a different page table, that same number
might refer to something else or to nothing at all. The bytes of the
bundle have not moved. To find them again, the two programs exchange
physical locations and lengths. The nucleus establishes its own mappings
before reading the bytes.

The **boot record** is the data structure the loader gives the nucleus
at this transition. Think about the first request for free memory.
Firmware may have described a region as usable, but part of it now holds
the bundle. Without a record of occupied ranges, the first allocation
could destroy a program before anyone had a chance to run it.

```text
 Boot record, proposed contents
   format and size           how to read this record
   start kind and build      how to identify this run
   physical memory map       ranges and their firmware types
   occupied ranges           images, stack, tables, log, record
   initial program bundle    location, length, index
   processors                those this kernel may start
   devices kept back         PCI functions it must not touch
   firmware tables           where hardware descriptions begin
   early timestamps          readings before clock calibration
   optional framebuffer      emergency text if one is available
```

The nucleus uses the memory, processors and devices the record gives it
and looks for no others. This costs little now. Later in this section
it lets a second kernel share the laptop without the first one knowing.

### What if the next instruction fails?

The processor (CPU) can interrupt normal execution and transfer
control to a function called a handler.
A fault caused by the current instruction, such as a write to a protected
page, is an **exception**. An **interrupt** can arrive independently of
the instruction, for example when a timer expires. A device signals for
attention with an interrupt request (IRQ). We use **trap** for an entry
into the nucleus, including a deliberate system call. A trap handler needs
a safe place to save the processor's small working storage locations,
its **registers**. One of these tells us where execution can resume.
For a fault such as the protected write it identifies the instruction
that caused the fault.

Two time facilities matter immediately. A **monotonic clock** tells us
how much time has elapsed without jumping when calendar time changes.
A **one-shot alarm** asks the timer to interrupt once at a chosen time.
The clock tells us when something happened. The alarm gets control back
even if the running program never asks for the time.

Here is the proposed order. The M1 test can stop after establishing
the clock and recording a deliberate exception. M3 adds the first
user program, `init`.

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

The M1 ticket will fix the exact register settings and the final exchange
with firmware. They have to be checked on the target. Devloop's
`kernel/kmain.c:602–609` records a bit controlling how the CPU reports
certain floating-point errors. The simulator set it and the laptop
firmware left it clear. Relying on the simulator's initial state hid a
case where the real machine could wait indefinitely for an interrupt.

### How can we retrieve the failure?

Reserve memory for a bounded log before handing out free frames. Each
record needs a sequence number, boot identity, time, event type and short
payload. Keep raw clock readings until the clock rate is known. Make
overwritten entries detectable by a gap in the sequence. The exception
handler should be able to record a fault without allocating or composing
a long string.

A log in RAM alone is of little use if reset loses it. UEFI also offers
**firmware variables**, small named values accessed through firmware
calls. Some persist through reset. Devloop saved the beginning and end
of its log this way (`kernel/kmain.c:194–224,236–258`), also from its
crash handler (`kernel/kmain.c:312–333`). On the laptop it worked. After
one run, Ubuntu read 295 lines of the log back out of the variables
(`notes/hw-runs/2026-12-24-cycle11-driver.txt:293`). After another run
they were empty, because that kernel hung before it could save anything
(`2026-12-24-cycle27-driver.txt:34`). So the method is known to work and
known to miss some failures.

Two things are new for us. Our own loader reads the record, so no second
operating system is needed. And we save one short record instead of a
whole log. The crash handler must first switch to page tables that map
the firmware's functions, as devloop's does. The regular stream of events
remains in memory.

For M1, first write a recognizable test record through the proposed
path, reset, then have the loader retrieve it before booting the next
test. Verify that the recovered bytes and build identity match. Do this
in the simulator first and then once on the laptop. We cannot assume
arbitrary RAM survives reset.

A test build should deliberately fault at an instruction whose address
we can find in that build's symbols. Compare the address recovered after
reset with the one we expected. The test needs no screen. It demonstrates
recovery once handlers and retention are available. A fault even earlier
can leave only the loader's last observation.

### Who can answer when the nucleus has stopped?

A saved record tells us about a failure after a reset. We would rather
ask while the machine is still standing there. Suppose the nucleus waits
forever for a lock, with interrupts switched off. It will never schedule
a program again, so no program can tell us where it waits. Whoever
answers must need nothing from the nucleus.

The laptop has eight logical processors. In a **development boot** the
first of them runs a second, very small kernel, the **monitor**. It has
its own memory, page tables and stack. It takes none of the nucleus's
locks and never waits for it.

```text
 loader, development boot
    |
    +--> monitor                       nucleus
         first processor               the other seven
         its own memory and tables     its own memory and tables
         one USB controller            every other device
         HTTP and SQLite               programs, endpoints, trace
             |                             ^
             +---- reads its memory -------+
             +---- stops, loads, starts ---+
```

The monitor does four things.

- **Look.** It can read any physical memory. With the symbols of the
  running build it turns an address into a function name, and a structure
  in the nucleus into a row of a table.
- **Freeze.** It sends the other processors a non-maskable interrupt
  (NMI), which arrives even when ordinary interrupts are off. A short
  handler in the nucleus saves the registers and waits. The finished
  system needs the same handler, because one processor that fails must
  be able to stop the others.
- **Restart.** It receives a new nucleus over HTTP, resets the other
  processors, clears their memory and starts them in the new image. The
  laptop does not reboot and the network connection stays up.
- **Remember.** It copies the trace into an SQLite database in its own
  memory. The history of run 12 is still there when run 13 begins.

Why does the monitor take the first processor? A processor is restarted
with a message called INIT. After it, the first processor begins again
in the firmware, while each of the others waits for a start address
(Intel SDM, September 2026, volume 3A, section 11.4.2). Only the others
can be restarted one by one. Give them their start address immediately.
Devloop's `kernel/smp.c:447–454` records laptops that hung because
processors were left waiting after INIT when the firmware needed them.

A question about request 7 then looks like this.

```sql
select seq, thread, event from events
where run = 13 and request = 7 order by seq;
```

### Three other places it could have lived

- **As the first service of the nucleus.** This is the least work. It
  stops when the nucleus stops, which is when we need it.
- **Inside the nucleus.** It could read everything directly. A damaged
  page table or a held lock would stop both, and the kernel we debug
  would differ from the kernel we ship.
- **Underneath, as a hypervisor.** The nucleus would run in a virtual
  machine. This survives more failures and changes how the hardware
  behaves. The monitor can grow into it if we meet failures that need it.

### Keep it out of the finished system

The loader's configuration selects a development or a production boot.
A production boot has no monitor and gives the nucleus every processor
and device. The nucleus file is the same in both, byte for byte. It
reads what it may use from the boot record and never asks why something
is missing.

The monitor only observes, loads, stops and restarts. No service may
depend on it. There is one temporary exception. Until M5 the monitor
owns the only network adapter, so it passes network frames to the
nucleus's programs (section 7). Devloop became hard to understand
because experiments turned into dependencies. This is the rule that
keeps the monitor from repeating that.

### What the monitor cannot survive

- **A machine reset.** An exception during the handling of a failed
  exception makes the processor give up, and the laptop restarts. This
  is called a triple fault. The saved record from M1 remains necessary, and
  so does a watchdog, a timer that resets a machine which no longer answers.
- **A stray write.** The nucleus runs with full privilege. It does not
  map the monitor's memory, but a wrong page table entry could. A device
  with a wrong address could write there too, until M5 restricts devices.
- **A device that is still working.** Restarting the nucleus is clean
  while it drives no devices. From M5 on, its devices must be stopped
  first (section 10).

The monitor polls and never rests. Measure battery life and fine timing
in production boots.

### Keep the history on the card

The database in memory is lost at a reset, which is when we most want
it. A copy on the microSD card survives. The card reader sits on the same
USB controller as the network adapter (ports `0-5` and `0-4.1` in
`notes/hw-runs/2026-12-25-cycle49-coldstart-from-the-card.txt`), so the
monitor owns both.

Divide a new card into two partitions and leave the rest for M5. (Since 28
December 2026 `make-card` adds a third one of 512 MiB for the store.)

| Partition | Size | Written by |
|---|---|---|
| Boot, FAT32 | 1 GiB | The workstation |
| Debug history, raw blocks | 8 GiB | The monitor and nobody else |

Live rows stay in memory. About once a second, and at every freeze or
crash, the monitor copies the new ones to the card in one transaction.
A sudden reset can therefore lose the last second. The record from M1
covers its final event.

The ticket's fourth exercise tried this layout on an image file. One
trace event took 47 bytes, or 60 with an index on the request number.
At that size 8 GiB hold more than a hundred million events. The design,
the remaining work and the limits of that test are in ticket
GLIM-MONITOR.

We can now look into a machine whose nucleus has failed. It is time to
give that nucleus something to do. How does it run a program without
giving it control of the entire laptop?

## 4. How can two isolated programs share one operation?

Put the client and the counter in separate programs. A mistake in
the counter must not change a variable in the client. Yet a correct
`increment(1)` must send an argument in one direction and return 41 in
the other. This is the central design problem of the nucleus. We will
first give the programs separate memory, then let them communicate, and
finally see how a waiting client gets the processor back.

### Give each process its own memory

A program image is just bytes. To run it we need an **address space**,
the set of virtual pages it can access and their mappings to physical
frames. A **process** owns that address space, a CPU time account and
a set of references to resources. A **thread** is one sequence of
execution within the process. It has registers, a stack for function
calls and a record of what it is waiting for. Start with one thread per
process. Adding more threads later should not multiply the process's
memory budget or authority.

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

When loading a user program, begin with small executables that
already include all the library code they need. Map their contents
before the first instruction runs. On x86-64, use ELF,
an executable format whose loadable segments specify the bytes to copy,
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

### Make one destination reachable from both sides

The client cannot hand the counter a pointer to its argument. As the
address experiment shows, the same number could name different bytes.
Instead the nucleus copies a small message between address spaces. The
destination is a queue, **endpoint E**. It belongs to the nucleus.
At first only one process at a time may take requests from E.

Who may put a request there? Who may take one? A **capability** is
authority to perform specific operations on an object. A **handle**
is the local value a program uses to refer to one of its capabilities.
The nucleus looks it up in that process's table. Consider these entries
after `init` has started counter A.

```text
 process       local handle      object       may do
 client             3               E         send
 init               8               E         bind a receiver
 counter A          5               E         take queued requests
```

The client invokes handle 3. The nucleus finds E and checks that this
entry allows sending. The same integer in another process tells us
nothing about that process's rights. A handle must also identify the
right object lifetime. Reusing a table slot must never let an old handle
reach its new occupant.

A **grant** gives another process a restricted right the grantor
already holds. The nucleus supplies `init` with the initial management
rights. `init` can bind A as receiver and let the client send without
letting the client choose A's successor. Looking up a name and getting
every right over the named object would be simpler, but then a client
able to increment the count could also install a different server.

### The moment that determines who may answer

The example below names both sides' handles. The operation and result
stand for encoded bytes. A **deadline** is the time after which the
caller no longer wants to wait. For now, assume the reply comes in time.

```text
 client    send(3, increment(1), deadline)  -> request 7
 server A  wait(deadline)                   -> handle 5 readable
 server A  take(5)                          -> increment(1), right R7
 server A  reply(R7, 41)
 client    wait(deadline)                   -> reply to 7, value 41
```

There are three distinct identities. Handle 3 can be used repeatedly.
Number 7 identifies this request. R7 is the server's one-use right to
answer it. Waking A tells it to inspect the queue. Only `take` removes
the request and grants R7. If `init` switches from A
to a new receiver B before the take,
B can take the same request. After the take, B cannot answer it. The
nucleus decides which happened first by serializing those operations.

The client here consumes a reply that has already arrived. It could
equally well enter `wait` before A runs. A synchronous `ask` in the
library sends and waits for the matching reply. An asynchronous client
keeps the request number and continues handling other events. Both use
one message transport. M3 starts with one pending call per client.
The web server and JavaScript promises will need several.

Keep ordinary messages small and copied. Reserve room for completing
an accepted request or reporting its failure, including under memory
pressure. Give each producer a budget. A single slow receiver must not
exhaust the space needed for unrelated replies. Base limits on the
memory reserved for that purpose and demonstrated concurrent demand.
Move large payloads through separately granted buffers with checked
offsets, lengths and explicit release. A borrowed address from another
process is never a valid transport.

### What happens to a waiting thread?

A client that loops checking for a reply consumes time the server could
use. Instead the nucleus can **block** that thread, removing it from
the set eligible to run. When the reply arrives the thread becomes
**ready**. The **scheduler** is the part of the nucleus that selects
a ready thread. When the CPU resumes that thread, it is **running**
again. We call that handoff a dispatch.

The processor's registers include the address of the next instruction
and the location of the thread's stack. On entry the nucleus saves
these values so it can eventually resume that thread. Where should we
keep the fact that the client is waiting for reply 7?

One option is to suspend a kernel function in the middle of `wait` and
keep its stack until it can return. We prefer a small record on the
thread. A person examining the inspector can then see the pending
operation directly. Here is the same wait in the two designs.

```text
 suspended kernel stack
     enter -> wait for 7 -> suspend here ... resume -> return 41

 explicit record on the client thread
     entry     save user registers, pending = wait for 7
     dispatch  select A, resume its saved instructions
     reply     store 41 for the client, make it ready
     dispatch  finish the pending return, resume the client
```

The first and last dispatches pass through the same decision point.
A timer interrupt can also bring a running thread there without its
cooperation. This is **preemption**. It prevents one unending computation
from keeping the inspector off the processor.

```text
 on entry
     record cause and charge the time spent running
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

There is a race even on one CPU. The receiver sees an empty queue. An
interrupt makes work available. The receiver then goes to sleep. If
posting only wakes threads that are already asleep, the receiver may
never notice the work. Protect checking the queue and registering the
wait as one operation. Before putting the CPU itself into idle, recheck
readiness and arrange that interrupts can wake it. More CPUs will
require coordination between cores and a way to signal a remote idle CPU.

### How long should a running thread keep the CPU?

A **turn** is an interval in which a thread runs until it blocks, ends
or the scheduler takes control back. Charge the elapsed running time to
the owning process. All its threads draw on the same account, even when
they run on several CPUs. Why not just give another turn to whichever
thread most recently gave one up early?

Devloop tested that rule on the laptop. Its desktop program, called
`desk`, needed CPU time to draw a menu. A competing process had six
threads, each repeatedly blocking and waking. The old rule favoured
threads that had yielded early. When the desktop used its entire turn
it fell behind those workers again. The team timed opening the same
menu on one CPU, first alone and then with the workers running.

| Competing work | Favour early yields | Share CPU per process |
|---|---|---|
| None | 47.9, 46.9 ms | 47.8, 48.0 ms |
| Six workers | 972.2, 961.9 ms | 94.6, 95.4 ms |

Each cell gives the medians from two measurements. Alone, the desktop
looked much the same under either rule. The difference between roughly
a second and a tenth of a second appeared only under contention. That
is why the M3 test runs a competing program as well as a client.

Start by selecting the ready process with the least charged execution
time. Rotate ties and bring a waking process up to the current scheduling
baseline so time asleep earns no accumulated advantage. Test with a
periodic client before granting any extra preference to waking tasks.
The old laptop result motivates the policy. It supplies no latency
guarantee for this implementation.

Choosing who runs and when to wake are separate decisions. Arm the
one-shot alarm for the earlier of the next deadline and the end of
the running turn. If the CPU is idle, no turn is ending. A watchdog
is a separate timer that can reset an unresponsive machine. Reading
the clock must not also reset the watchdog. A stuck loop that asked
for the time would otherwise appear healthy.

### Native interface for the preceding operations

Now group the calls by the work a native program has to do. The API is
the set of operations the programmer calls. The application binary
interface (ABI) specifies how compiled code passes their arguments and
results across the boundary, including which registers are used. These
are sketches of the user library in `lib/glimmung/`. A child ticket
will fix the binary conventions shared through `abi/`.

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

Read the first two groups as a recipe for launching a child. Prepare
the address space, map its code and stack, create a stopped thread with
`pc` set to the first instruction, grant its handles and start it. The
grantor retains a key that can withdraw the grant. The last group is
the path taken by request 7. None of these operations needs to know
that a counter exists.

We can now create a process and give it the right to receive requests.
We still have to decide which image to run, whether to trust what it
declares and when to tell clients it is ready.

## 5. Programs that supervise other programs

The nucleus can end a process and recover its resources. Deciding which
image should run next requires knowledge of versions, dependencies and
operator intent. Put these decisions in native user code. Begin with one
`init` executable containing supervision and registry modules. Move a
module to a separate process when it needs a different failure boundary
or different rights. A separate server for each table would add startup
dependencies without helping the counter experiment.

### What survives if we launch the same image twice?

Suppose A has counted 41 jobs. If it exits and we launch its original
code again, the new process B has the same instructions. It does not
automatically have A's count. To predict the outcome, keep these
identities separate.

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

Why start a program before deciding whether to admit it? For a
JavaScript service, even producing a description means executing code.
**QuickJS** is the small embeddable JavaScript engine we will run in
the service's process. It can evaluate the declaration from section 1
before we give that process any authority to take calls.

```text
 supervisor                         candidate A
     |---- start private setup ----->| evaluate declaration
     |<--- name, calls, needs -------| wait for admission
     |     compare with launch plan  |
     |---- initial state and rights >| run startup callbacks
     |<--- ready --------------------|
     |     publish A on E            | take first ordinary call
```

During setup A has a private way to send its description back. It
cannot yet take request 7. The supervisor checks that A describes
`counter` and supplies the promised operation, and that it asks only
for approved resources. Admission lets it start its work. Publication
makes the ready instance available to clients. A rejected candidate
need never have touched the active endpoint.

An image can be present before the service is ready. A device can be
absent without preventing an unrelated service from starting. Express
optional devices as availability events. A network service cannot
require a settings database whose driver first needs the network.
Supply bootstrap settings with the image and let the running services
reconcile later settings.

A crash yields an exit record, including a fault location if one is
available. Remove dead bindings, settle requests taken by that process
and release its private resources. Leave undelivered requests on E for
the next receiver, subject to their deadlines. A driver can have
outstanding device accesses even after all its CPU instructions have
stopped. Section 10 explains why its
memory requires separate treatment. The supervisor records repeated
failure and can delay, disable or revert a failing version. An
unconditional restart loop can consume the machine by starting programs
that immediately exit.

### Recovery has a boundary

If a counter fails, the HTTP inspector should still answer. If QuickJS
fails, native inspection and boot management should still answer. If the
USB driver fails, supervision may restart it, but a broken physical link
prevents remote observation during that interval. If the nucleus itself
hangs, no program scheduled by it can provide recovery. In a development
boot the monitor still answers and can start the nucleus again. In a
production boot a separately armed watchdog and a retained failure record
are the remaining tools.

Test each failure separately. Document the last actor still able to do
useful work. Do not claim the network can diagnose its own loss while
the cable is disconnected.

At this point the supervisor has asked for a description. How can
one declaration tell the supervisor what was requested, the client what to
send and the JavaScript engine which function to run?

## 6. How one declaration produces a service, a client and documentation

The declaration you read in section 1 must answer several questions.
What code should run for `increment`? What does a caller send? Which
names should an editor offer? Handwriting the answers in three places
would make it easy to change the service and forget the client or the
documentation.

Devloop already solves much of this problem in JavaScript. Its
**grammar** defines the components you can describe and the methods
you may use on each one. Its **host bindings** are the functions an
engine supplies to connect that JavaScript to the OS. In this context
the host is the program embedding the engine on the laptop. We plan to keep
the grammar and replace the bindings that depend on the old kernel.
QuickJS runs the service, which owns the count. Later a different
engine, V8, runs the web page, which owns the displayed number.

### What happens when the declaration runs?

Recall the chain `service("counter").doc(…).state(…).call(…)`. A
**builder** is an object whose methods extend a description and return
a builder for the next method. Here `.state` supplies the initial data.
`.call` records a method, including its argument and result shapes.
The function passed to `run` is saved for later. This is ordinary
JavaScript, with no second parser or interpreter.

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

### Which bytes travel, and which stay in the process?

Suppose the workstation installs the declaration, then a client makes
one call. These actions send different things. The table omits message
framing and permissions so you can concentrate on the contents.

| From and to | What travels |
|---|---|
| Developer to installer | The script text, optionally packaged with assets and guides |
| Candidate to supervisor | Description data such as `increment`, `amount` and their types |
| Registry to authorized client | The published interface and a right to call E |
| Client to E | Method `increment` and arguments `[1]` |
| Counter to client | The number `41` as the reply to request 7 |

The receiving runtime pairs the argument list with the declared names.
It supplies `{state, amount: 1}` to the stored function. Here `state`
refers to the receiving instance's private object. The function itself
never moves to the caller. In the host exercise, look for
`call(n.calls[0].run)` in `scripts/03-counter.mjs`. It performs the local
lookup of `fn 1` that makes this distinction concrete.

### Try the same call from a developer shell

In the original shell, `bench` is the object a developer uses to inspect
and manage the system. For example, `bench.info()` reports on the
machine and `bench.programs()` lists programs. `services` gives an
authorized developer access to individual service contexts. `use`
returns an ordinary client. We intend to keep these names.

**Proposed M4 session.** The native HTTP service is running, and so is
the JS shell, but the counter has yet to be installed.
Let `counterSource` contain the text of the entire declaration in
section 1. This session requires the shell and installation authority.
The standalone Node exercise has neither.

```js
await bench.service("counter", counterSource)
const client = await use("counter")
await client.increment(1)                  // 41
await services.counter.eval("state.value") // 41
```

The first line submits the code to the supervisor. The proposed
`bench.service(name, input)` follows devloop's input convention.
A JavaScript string supplies source text. A `Uint8Array` supplies
the bytes of a compiled program whose format the installer must
recognize and check. The same supervisor decides whether to admit
either form. A byte array alone confers no installation rights. In devloop the
installation request went directly to the kernel
(`js/bench.js:1393–1398`). The next two lines use a client generated
from the declaration, as in devloop `js/bench.js:1065–1089`. The last
line asks to evaluate a string in the service's own context. That is a
separate privilege. A normal application can invoke `increment` without
being allowed to inspect or change the service's internal variables.

### Run code at the intended time

If `run` waits for a request, do all the other functions wait too?
The grammar determines when each function, also called a lambda, runs.
There are three distinct moments. A lambda configuring a component runs
when the declaration is built. A handler runs in a live service after
a matching request or event. A dynamic description runs when someone
asks to read it. Running a handler at build time could change a
device before admission. Computing the live description only then
would freeze it at its initial value.

The second service below, `jobs`, has a different purpose. A user
wants to see progress and choose a completion target. Several calls
might read numeric fields the same way. Can we describe that pattern
once?

We can add a **fragment**, a group of new words attached to particular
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
the test advanced `state.done` by one. Asking for the document again
changed “40 completed.” to “41 completed.” with the same declaration.

The setting and the program that changes it have different jobs.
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

Now suppose we install a set of services together. A report needs both
a recorder and a job tracker. Each of those needs a clock. Starting
them in the order they happen to be listed could start the report too
early. This is a separate example of planning dependencies.

For an install plan, draw an arrow from each required provider to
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

Now return to a fresh `jobs` instance from the preceding declaration.
When the operator has already chosen a target, there is nothing to
schedule in dependency order. A direct call is sufficient.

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
Here `read` still reports the number of completed jobs. Changing a preference has no
effect on the count. Keep inspection calls tied to the snapshot the
caller may see. The agent that already knows which target to set can
call `target` directly.

### How does an editor know what to suggest?

A service author and a client programmer can both type a dot and ask
for completion. They are working with different objects. Start with
`grammar().words()` and the service's published shapes. A JavaScript
`Proxy` can intercept a property lookup.
The grammar uses this to check words against the current
component and the fragments in scope. Let completion and highlighting
use those same definitions, including which lambdas run when. Extend the
metadata exposed to the editor for fragment words where it is missing.
Keep static docs usable if live augmentation cannot run.

For instance, in `.call("read", c => c.… )` the component is a call.
Offer `returns` and `run` from the core, plus `count` after `.use(counts)`.
Use the word descriptions to explain those candidates on hover. In an
ordinary client, `jobs.` instead completes to `read` and `target` from
the published calls. Neither editor needs to run a handler on each keystroke.

### Connect QuickJS to the system

A function can be ready to run in JavaScript while the process that
owns it is asleep. The runtime must therefore reconcile two sources
of work, the engine's pending jobs and the messages the nucleus has
delivered. The host loop below belongs to one service process.

The QuickJS port needs an allocator charged to that process, stack
bounds, a clock, a way to interrupt an unending computation, a
module loader for the installed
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

### What crosses into the new tree

| Existing F12 source | First port and check |
|---|---|
| `js/grammar.js` | Keep the builders, shape checks, fragments, diagnostics and ordering. Compare the sealed data and the location of a deliberate mistake. |
| `js/describe.js` | Keep the generators. Import a generated module and compare its calls with the typed docs. |
| `js/bench.js` | Retain `use`, client construction and the developer operations shown here. Bind them to the new registry, inspector and supervisor. |
| `js/host.js` | Retain the declaration and handler contexts, validation and lifecycle. Replace the old kernel entry points with the new native library. |
| `js/services/web/service.js` | Reuse the route vocabulary, documentation logic and test cases. Move routing into the native HTTP service of M4. |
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

We now know what a running service can publish. A developer with only
a network connection needs a way to discover those resources, including
when the JS runtime never started.

## 7. How a workstation can inspect the laptop before it has a screen

The first remote client can be a command-line tool on the workstation.
The second can be a browser showing a generated inspector. Both should
be able to ask what the system is doing before there is any display
driver on the laptop. HTTP is the external protocol. Local programs
still communicate through endpoints.

### Two listeners with different jobs

A developer asks two kinds of question. “Why does nothing run any more?”
is about the nucleus. “What does the counter offer?” is about a program
running on it. Two listeners answer them.

| | Monitor | HTTP service |
|---|---|---|
| Built in | M2 | M4 |
| Runs as | its own kernel on the first processor | an ordinary program |
| Present in | development boots | every boot |
| Answers about | processors, memory, trace, nucleus images | services, programs, scripts |
| Still answers after | the nucleus stops | QuickJS stops |

They are not two versions of one thing. The monitor knows the layout of
the nucleus and nothing about services. The HTTP service knows services
and has only the rights that the supervisor gave it.

### What must work for the monitor's first reply?

Start with `GET /`. The host wants to learn which build is running.
Work backwards from the listener. It reads
a stream of bytes from a TCP connection. TCP needs an IP address and a
working link to carry packets. For our first link an Ethernet adapter
is connected through USB. Bring these parts up from the device outward.

On the first wired configuration, the PCI bus lets us discover the
controller that operates the USB ports. Its programming interface is
called xHCI. The driver places transfer descriptions in memory. The USB
core enumerates ports and hubs and identifies the adapter. The USB
Ethernet Control Model (ECM) describes how to exchange Ethernet frames
and receive changes in cable status. F12 `kernel/cdc18.h:1–7` reports
ECM in the third configuration of the Framework RTL8156 card and the
second configuration of the simulated adapter. Read the descriptors
the device returns. Hard-coding either number would miss the other.

All of this runs in one loop on one processor and asks the devices for
news instead of waiting for interrupts. Devloop's code already has this
shape. Its USB driver can be built to poll (`kernel/xhci18.c:18–20`) and
its TCP stack runs in a single loop (`kernel/net18.h:1–9`). Port these
files, remove their references to the old kernel, and keep their loss
tests.

The first edition of this guide ruled out a second privileged USB driver
and a second TCP stack. The monitor reverses that. A user-mode driver
needs a working nucleus and device isolation before the first packet can
arrive, and devloop kept its USB controller driver in the kernel. The monitor
gives us the network before either exists. The cost is a second USB
driver in M5. The protocol code need not be written twice, since the same
source can be built into both.

Both listeners read a bounded request, check the caller's
authority and route it to an operation. A client can send a header or
body in several TCP deliveries. It can also stop reading. Test both.
Bound parsing, concurrent work and buffered output. Keep recovery
requests serviceable when another client is watching a log or uploading
a large image.

### How the nucleus's programs reach the network before M5

In a development boot the monitor owns the only Ethernet adapter, and
the HTTP service of M4 needs one too. The monitor passes frames through
a ring in shared memory. The boot record describes that ring as a simple
network card, and a small user program drives it like any other device.
M5 replaces that program with the real driver. The network service above
it does not change. Until then M4 has a network only in development boots.

Two ways to share the adapter are open for the M4 ticket. The programs
can have an Ethernet address of their own, if the adapter agrees to pass
on frames for a second address. Devloop asked only for its own, broadcast
and multicast frames (`kernel/cdc18.c:228–230`), so this is untested. Or
both share one address and the monitor sorts connections by port number.

### What a developer can ask

A **cursor** marks the position through which the observer has already
read events. Pass it back as `from=N` to read the next ones. The monitor
serves the following from M2 on.

```text
 GET  /                   a page for the browser, without the key
 GET  /state              builds, boot, where each held processor stands
 GET  /log?from=N         text; the header Glimmung-Next is the cursor
 GET  /memory?at=A&n=N    bytes of the nucleus's memory
 GET  /symbols?at=A       the function or variable at an address
 GET  /symbols?name=NAME  its address
 GET  /nucleus            the file of the nucleus that runs
 POST /freeze             stop the nucleus and save its registers
 POST /continue           let it go on
 POST /nucleus?set=LINES  start the image in the body, or the same again
 POST /reset              restart the machine
 POST /sql                one question over history and live tables
 GET  /history.db         the history as an ordinary SQLite file
```

Every request except `GET /` and the page's files carries a key in the header
`Glimmung-Key`. `tools/build.sh` makes it, and the card brings it to the
machine. The monitor has a fixed address from `glimmung.cfg` and only answers,
so it needs neither DHCP nor a router. There is no route for the trace alone. A
question with `where (run, seq) > (R, N)` does the same, and also goes on into the
next run. GLIM-MONITOR designs 01 and 03 list what else turned out differently.

The HTTP service of M4 serves the system as its programs see it. It is
also the only inspector in a production boot. Discovery should advertise
which operations are available to this caller at this boot.

```text
 GET  /system                 boot ID, build, readiness
 GET  /system/log?from=N      retained records and cursor
 GET  /system/trace?from=N    ordered events and cursor
 GET  /system/memory          owners, free and held pages
 GET  /system/processes       live programs and CPU accounts
 GET  /services               service catalogue
 GET  /live?of=log,services   selected changes
 POST /js/eval                developer shell in QuickJS
 POST /system/install         stage a checked artifact (M5)
 POST /system/handover        request a new nucleus (M5)
 POST /system/reboot          request a reset (M5)
```

`/js/eval` selects the developer shell. It is not the evaluation context
of any service named in the submitted text. In the old implementation
`POST /eval` reached `shell.run` and `GET /status` returned machine state.
Use the new system-level names above. No compatibility routes are needed.
Keep the capability of the old program, image, file and screen tools in
the corresponding milestone tickets. A host tool that uploads a file in
pieces needs explicit offsets and the identity of the staged object.
That staging operation only assembles the bytes for inspection.
Installing a service through `POST /services/NAME` or `bench.service`
requires a distinct authorization decision. A staged boot image
likewise needs an explicit handover before it becomes a running kernel.

A snapshot describes the machine at one point in time. A long-lived
client fetches a snapshot with a cursor and then follows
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

An `eval` entry tells the client it can submit text with POST. A language can
have only an import branch, only an evaluator, or both. The JS sandbox
for `db` can expose a read-only `query` even when a separately authorized
SQL evaluator can modify tables. Never infer SQL write rights from
permission to load the JS client.

### Which of these addresses did devloop already serve?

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
declaration from section 1. An authorized developer can then submit
`state.value` to `POST /services/counter/js/eval`.

For another language the two import representations can have the same
bytes. The F12 router serves a commented client module at both import
paths for Scheme, Common Lisp and Go. For example, the Scheme client of
a JS service can be read at `/services/counter/scheme/import/src`.
This does not give the counter a Scheme evaluator. For a future language,
add a generator to the description library and test its output in that
language. Add an evaluator only when a service actually provides one.

The F12 general evaluator route accepts a language and optional `/doc`.
Its `/eval/src` handler is specifically for JS. The new URL layout generalizes
the source resource wherever meaningful. For SQL, use
`GET /services/db/sql/eval/doc` for the current schema and facilities
and `POST /services/db/sql/eval` to submit a statement. SQL has no
corresponding service script in this example. The C implementation goes
in the optional source inventory.

### Who is allowed to use a listener?

Whoever reaches the monitor owns the machine. It can read all memory and
replace the kernel. Keep it on the cable between the workstation and the
laptop. The build writes a random key into the development image, and
every request carries it in a header. A page in a browser cannot add that
header to a request for another site without asking first, and the
monitor never agrees. Together this is enough for a tool that does not
ship.

The HTTP service of M4 starts on the same cable with the same kind of key.
Before it leaves that cable, M5 must establish authenticated, protected
access for the host.
Enrollment is the step that lets the laptop recognize a particular
workstation. Use an established secure transport and provisioning
mechanism. Keep enrollment material independent of the optional database
and out of logs.

Separate read access from the right to evaluate, install, inspect private
source, change the boot image or reset the machine. Check authorization
at the receiving service as well as at the HTTP boundary. A developer
session must not become an ambient credential available to arbitrary
pages. Constrain browser origins, prevent cross-site submissions and
serve untrusted source as data. Test from an unrelated page as well as
from an authorized host. A cable and knowledge of the URL are not
credentials.

The distinction between an authorized shell and a service client is
easiest to see by following one proposed operation through both.

## 8. Follow one request from the workstation

Suppose the host gets 41. Which program ran the JavaScript, which one
changed the number, and where could the delay have occurred? We can
now answer all three questions for the proposed M4 system.
Assume the native listener is reachable, QuickJS is running, the host is
authorized, and a fresh copy of the section 1 counter is installed as instance A.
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

The two GETs are for the developer's benefit. The two JavaScript
lines form the body of the POST. The shell evaluates them on the laptop
and returns the value of the last expression, which should be 41.

The POST involves two levels of request. The outer request asks the
developer shell to evaluate code.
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
   with an authorized handle, 3 in section 4. The nucleus will resolve
   that handle to E. A generated library is code executed in
   the client. Generate it from the checked declaration or take it from
   an approved package. Do not grant arbitrary service-supplied code the
   privileges of the developer shell just because its name resolved.
3. `increment(1)` produces the operation name and argument list `[1]`.
   The native library sends the bounded representation to endpoint E.
   The nucleus sees handles, message bytes and deadlines. Only the
   service library needs to understand the argument names.
4. The shell associates a pending promise with request 7. Counter A
   uses its own handle 5 to take the request and acquire R7. Its
   runtime checks the arguments against the declaration, prepares
   the handler context and invokes the stored lambda.
   The counter changes its own state from 40 to 41.
5. A submits 41 using R7. The nucleus matches the reply to request 7
   and makes the waiting shell ready. When the shell gets CPU time
   it resolves the promise.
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

Now cover everything in the trace after event 94. A owns request 7.
If A disappears, what can the next instance safely do?

## 9. Replacing a service without restarting its clients

A developer wants to install a version of the counter that also keeps
a history. Requiring every client to restart would make the change
disruptive. Let the supervisor change the receiver instead. A client has a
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
 phase      receiver A            queued work   candidate B
 validate   takes new work        A can take    describes itself
 detach     finishes taken work   stays on E    waits
 hand over  exports and stops     stays on E    imports state
 publish    retired               B can take    serves
```

Detach stops new deliveries to A. A private control endpoint remains
available. A finishes requests it has taken, including replies needed from
other services, and returns explicitly declared state. B imports that
state and reports readiness. Publish the new binding and its description
as one visible version. A reader of the registry must not see B's source
labelled as the implementation answering a call to A.

Continue the example from section 8. Suppose A has just taken request
7 when the supervisor detaches it. It can still use R7 to answer 41.
It exports `{value: 41}` when it finishes. If a second increment, request
8, arrives during the change, it waits on E. B starts with 41, takes 8
and replies 42. The client uses handle 3 throughout. This assumes the
declared count can be handed over and neither deadline expires.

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

Return to the first increment. This time A fails before replying.
What should the supervisor do? The client has no answer. The nucleus records whether
A took the request. Neither the nucleus nor the supervisor can generally
know whether A changed something outside its process.

**Host model.** The ticket's second experiment replaces the in-memory count with an
external count that survives A. Imagine an entry in a separate storage
service. This avoids hiding duplicate work when a process loses its
private memory. The Python model starts that count at **zero** and
submits **one** increment. It stops A at each gap below.

```text
 enqueue ----> take ----> change external count ----> reply accepted
                |                  |
                |                  +-- the change survives A
                +-- no queued copy remains
```

The model runs each case twice, with a fresh count each time. The first
policy leaves the next receiver only the requests still in the queue.
The second tries every unanswered request again, even one taken by A.
Read across a row to compare the policies, never to add the columns.
A cell gives the final external count, followed by what the client
learns. Only the experimenter can see both.

| Last event before failure | Keep queued work | Retry unanswered work |
|---|---|---|
| Enqueued | 1, answered | 1, answered |
| Taken | 0, unknown | 1, answered |
| Incremented | 1, unknown | 2, answered |
| Reply accepted | 1, answered | 1, answered |

Walk the two middle rows slowly.

- **Taken.** A removes the request and dies before changing the count.
  The queue is empty. Under the first policy the count stays zero and
  the client learns that the outcome is unknown. Retrying would give
  the desired single increment in this particular run.
- **Incremented.** A removes the request, changes the count to one and
  dies just before replying. Again the queue is empty. Under the first
  policy the count stays one and the client learns the same thing.
  Retrying changes one to two. The client now has an answer, but one
  request has produced two effects.

What did the nucleus observe in each case? A took the request and
never replied. It cannot see the difference that the experimenter can
see. Before the take, a new receiver can still take the original queued
work. After reply acceptance, the nucleus already has the answer. In
between, **never replay a taken request automatically**. Report that the
outcome is unknown. Discard late replies by checking the request lifetime and the
receiver that took it. If the caller exits, remove its undelivered work
and retire its outstanding reply rights.

When a service needs safe retries across crashes, the service can store
an operation identity and the result in the same durable transaction
as its change. A unique number in volatile kernel memory cannot do that.
And a new process should not automatically import arbitrary state from
a crashed predecessor. The state might itself be the reason for the
failure.

### Which state can the successor trust?

When A hands a count to B during a planned change, that value has a
specific owner and a known origin. Saving a user preference or booting
a new kernel asks more of us. Decide what each value should outlive.

- A local variable normally ends with its instance.
- Declared handoff state can survive an orderly replacement. The next
  instance needs to understand its format.
- A setting marked `until: "changed"` expresses the user's intention
  that it persist. It survives power loss only after the storage service
  has actually committed it.
- Hardware handles, process identifiers, queued replies and memory
  pointers do not become persistent just because someone serialized
  their numerical values. Obtain fresh bindings on each new boot.

A new **kernel** is a separate operation. During development the monitor
starts one without rebooting, and everything the old one held is gone.
A production system in M5 has to hand over in an orderly way. Stage and
validate the new
image while the old system can still report a problem. Stop clients
before providers, drain external work, revoke device access, stop the
other CPUs, preserve explicitly retained ranges and then transfer control.
The next kernel must reserve those ranges before allocating. A successful
HTTP acknowledgement of a handover request is not proof of the new boot.
Reconnect and compare the boot identity and expected build.

One condition in that sequence deserves special care. Even a process
that has stopped executing can have left work running in a device.
What makes the memory it borrowed safe to reuse?

## 10. What survives a driver, a reboot or a period of sleep?

When we replace the counter, the nucleus can stop the old thread and
know that it will execute no more instructions. Now replace the driver
that receives Ethernet frames. Just before it died, it told the USB
controller where to put the next frame. Can the next program safely
use that memory? This is the first hardware question in M5. The answer
also covers other devices, storage and changes in power state.

A driver understands a device's registers and command format. The
nucleus knows who owns the right to access them. That division is what
lets us experiment with a driver as a service without giving it all
physical memory. Putting a driver in user mode alone does not achieve
this.

### A device can outlive its driver

A USB controller can read and write memory on its own. This is direct
memory access, or DMA. The CPU's process page tables do not constrain
those accesses. A separate hardware unit, the input/output memory
management unit (IOMMU), translates device addresses and limits which
frames a controller can reach. The controller can request an interrupt
when it finishes work. The nucleus must be able to stop further access
even if the driver never handles that interrupt.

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

Suppose the driver has a buffer in one frame. The nucleus records a
**loan** while the controller can reach that frame. A **lease** groups
the driver's access to the device, its control registers, interrupts
and loans. The API below is a proposal for tracking those lifetimes.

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

Until M5 this question does not arise for the nucleus, because only the
monitor drives a device that writes to memory. M5 therefore begins with
safe grants for the USB controller, DMA memory and interrupt routing. It
then moves the network adapter from the monitor to a user program. Test
isolation on the actual configuration before
delegating device programming. In devloop it has been proved on the
laptop with the SSD, and it is still switched off in daily use
(`kernel/guard.h`, `GUARD_DEFAULT`). Then extend the same mechanism to
other devices and to recovery.

A production boot is the natural place for this work, since there the
nucleus owns every device. While the monitor keeps the USB controller, it
also keeps the card reader. Storage services in a development boot use
the memory fixture below or a second ring like the one for the network.

### How does a preference survive a restart?

Return to the `jobs` setting in section 6. A developer calls `target(75)`.
Seeing 75 in memory immediately afterwards tells us the handler worked.
To see it after switching the machine off, we need to store it, establish
when it is safe to lose power, then load it into a new instance.

A storage device transfers fixed-size units called blocks. A block
provider lets a client ask for a block by number. A flush asks it to
complete earlier writes according to the medium's persistence rules.

Start with a block provider in memory. Its clients read, write and flush
numbered blocks. Swap in the supported removable medium and run the same
tests. The working plan uses a dedicated microSD card for the new
OS. Its first two partitions hold the boot files and the monitor's
history (section 3). The rest of the card is free for the services of
this section. Identify that development volume before writing. The earlier
devloop microSD card holds a bootable reference system. The laptop's
internal SSD holds Ubuntu. Neither is the development volume.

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

The store turns the user's preference into a database update. SQLite
is the embedded database engine inside the database service. A
transaction groups updates so recovery can expose a consistent result.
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

### What must be rediscovered when hardware returns?

Removing a device while the system runs is one kind of **hotplug**.
First consider briefly unplugging the Ethernet adapter.

Unplugging the cable drops the link but leaves the USB adapter
present. Removing the adapter itself takes the device away. Report
link state, address acquisition and usable connections separately.
On device removal stop issuing work, revoke the old instance's
resources and notify clients. On return identify the device again. The
HTTP client may need to reconnect. A surviving service name does not
imply a surviving TCP connection.

### How can an idle system still do its work on time?

Even with the adapter attached, the processor can spend long intervals
with nothing to do. A regular timer tick makes it easy to check for
work but wakes the CPU when nothing has changed. A one-shot alarm
saves those wakeups only if every service names its next deadline.
For example, a network service may need to retransmit a packet when
no reply arrives. There may be no incoming interrupt to remind it.

The devloop team tried two settings on battery. The second allowed
deeper idle and a longer interval before a forced wake. Alternating
the settings, they measured the whole laptop using 0.42 W less in the
second setting. Changing two things together cannot establish how much
each contributed.

The same log ends with `FAIL power.tickless` and says the network was
flagged twice. The detector checked whether work arose sooner than the
kernel had predicted. Crucially, the log's header says the count was
already two **before** these measurements. The reported failure does
not establish two new incidents or two lost packets. Record the
counter before and after each interval. Check both energy use and
missed work before adopting an idle policy.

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

Now we can reason about a buffer that a driver must retain. A desktop
adds another lifetime to track. Who can still be reading an image
after an application has finished drawing it?

## 11. A desktop built with Blink

Suppose we add a small page to the counter package. The page has a
button and a number. An authorized developer can open it on the
workstation through the service UI route. What does it take to put
that button on the laptop's own screen?

We want the same application model, including text layout, forms, input,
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
The desktop manages windows, placement, focus and user choices. A
**renderer** paints one document into a region of memory, called a
surface buffer. The **compositor** combines the pictures from visible
windows. The display driver arranges for the final picture to appear
on the panel. Each stage can finish before the next has begun.

### Follow a press to a visible number

1. A keyboard or touch driver records input. The desktop delivers it to
   the focused document, taking account of window coordinates and scale.
2. Blink dispatches the button event. A local client holding the counter
   grant submits `increment(1)`. The UI stays able to process input while
   the request is pending.
3. The response resolves a promise. The document changes its displayed
   number. Blink computes layout and paints the changed area.
4. The renderer submits a buffer, a frame number and the changed regions.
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

### What the port must supply

The button trace tells us what to implement beneath Blink. A
**port** is the work that makes an existing engine run on a new OS.
Read devloop `user/browser/window.h` before reading engine internals. The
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

### Keep the two browsing contexts distinct

A user can follow an external link from the counter page. What happens
to the button's authority when the new page loads? A local application
receives a narrowly scoped binding from the system.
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

The window now relies only on the service contract. That leaves us
free to ask whether a newly compiled program can provide that same
contract without changing the button.

## 12. From compiling a service to building the OS on itself

The editor in section 6 can tell us that `increment` takes a number.
Could a compiler turn the same description into a working replacement?
Look again at `"run": "fn 1"`. The string identifies a function in one
running interpreter. It contains no instruction to add the argument,
change the state or return a sum. Many different functions have the
same signature. A compiler needs the actual computation.

A compiler takes source or a graph of operations, reports diagnostics
and produces an **artifact**, the bytes of a program for a chosen
target. A service lets an editor or a build tool request that work
through an ordinary call. The result can be inspected or tested
without granting the compiler permission to replace a running program.

### What can the first compiler client do?

Here is a proposed session. Let `unit` contain the source of a counter
in a language accepted by the selected compiler. The target in this
example is WebAssembly (`wasm`), a portable instruction format that
needs a runtime on the target machine. This is an illustration, not a
choice of backend or a promise to compile arbitrary JavaScript.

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

`module` creates a local builder. Only `compile` submits the request.
Diagnostics should identify the relevant parts of the input so the
editor can show the problem at its source. After a successful build,
test the artifact in an isolated process. If it passes and the caller
has installation rights, the next step is familiar.

```js
await bench.service("counter", build.artifact)
```

Here `build.artifact` is a `Uint8Array` of program bytes, the binary
form of the input introduced in section 6. Admission and state
handoff follow section 9. This is why compiling is useful before the
whole system can rebuild itself.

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

The earlier project ran a virtual machine on the laptop and used
Linux inside it to build a kernel. Linux was the guest operating
system. This showed that the laptop could carry the workload while
leaving the build tools dependent on Linux. One edit to the source
changed 92,414 bytes in the output while leaving its length unchanged.
Comparing only sizes would have missed it. A guest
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

The project now has a concrete reason to keep the compiler, executable
loader, supervisor and kernel separate. The next section maps those
responsibilities to files that can be built and tested independently.

## 13. Where the code goes

Suppose the host has sent `increment(1)` and no answer comes back.
Where would you look? Start at the last event in the trace from
section 8. The following are **proposed paths in the new repository**.

- Nothing answers at all. Ask the monitor to freeze the nucleus and show
  where each processor stands.
- No shell evaluation began. Follow the request in `system/http/`
  and `system/shell/`. Can the native inspector still answer?
- The registry found the service, but A never took request 7. Check
  binding and queue state in `nucleus/ipc/endpoint.c`, then the
  ready and running transitions in `nucleus/execution/`.
- A took 7. Follow `js/host.js` into the handler and check whether
  `nucleus/ipc/message.c` accepted a reply from the right instance.

This is how to use the map. Create files as the first caller appears.
A directory does not require its own process, library or framework.
The first group covers the transition from firmware to the user
library. The second contains the programs built on top of it.

```text
 boot/
   uefi/main.c       read files, obtain map, leave firmware
   image.c           load the privileged image
   bootinfo.h        boot facts shared with the nucleus
 monitor/            development boots only
   main.c            one polling loop
   processors.c      freeze, reset and start the others
   inspect.c         nucleus memory, symbols and structures
   http.c            requests and routes
   usb/  net/        controller, adapter, card reader, TCP
   history/          SQLite, live tables, the debug partition
 arch/               the agreement: what every processor provides
 arch/x86_64/        and arch/aarch64/ with files of the same names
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
     process.c       process creation and teardown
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

### Why build separate artifacts?

In section 2 the old message code could reach the entire kernel
through references between object files. The tests below let us
detect the same problem before another feature depends on it.

- Build the loader, nucleus, initial user bundle and replaceable service
  packages as distinct artifacts. Keep a manifest that identifies the
  source revision, tools and contents of each. Validate that adding an
  application changes only the expected artifacts.
- Build the monitor as its own artifact. The nucleus neither links to it
  nor contains its name. Compare the nucleus files of the development and
  the production image. They must be equal.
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

What is the smallest result that another person can try at each
stage? A list of source files cannot answer that. Each open task
in this ticket names an observable outcome. Each milestone gets
a child ticket with its code changes, decisions, evidence and lessons.
Split large device or runtime work further when a result can be verified
on its own. These are dependencies between demonstrations, not a ban on
investigating later work. In particular, characterize the JS grammar now
and collect the Blink port's requirements before freezing the ABI.

```text
 M1 boot and evidence
       |
 M2 monitor, HTTP and debug history
       |
 M3 isolated execution and communication
       |
 M4 live programmable headless system
       |
 M5 user-mode devices, storage, power and system services
       |
 M6 local applications with Blink
       |
 M7 compilation and self-hosting
```

### M1. Bootstrap

**Question.** How far did the loader and nucleus get before a fault,
and what evidence of it can we recover?

Build the image layout, loader and smallest nucleus that can record its
arrival, establish the memory map, install exception handling, calibrate
time and reset. Record the earliest failures independently of USB,
graphics and JavaScript. Work in the simulator with a serial log until the
whole demonstration passes, then repeat it on the laptop. This is the place to establish the host build
command and a repeatable way to select a test image on the F12.

**Prerequisite for the fault test.** Demonstrate the headless
write, reset and readback from section 3 with a known record first.

**Demonstration.** Cold-boot the laptop, recover an identifiable trace
of the running build and compare the occupied ranges with the loader's
record. Trigger a known fault in a test build. Retrieve its instruction
address after reset and identify the instruction from that build's symbols.
Check that no page supplied to the allocator overlaps retained memory.

**First lesson.** Begin on paper with a miniature memory map. Suppose
firmware marks four consecutive frames available to the loader. The
loader uses the first for the boot record and the next two for the bundle.
Only the fourth is free for the nucleus. Moving the bundle one frame
higher changes the answer even though total free memory is unchanged.
Use that example to derive a test for `boot/bootinfo.h` and the frame
allocator. Then draw the actual map at the firmware transition. Predict
which ranges the first allocation cannot use. Give the reader a deliberately
wrong fixture and show exactly which check catches it.

### M2. Monitor

**Question.** Can another computer diagnose and restart a nucleus that
has stopped completely?

Build the second kernel from section 3. First start it on one processor
and a small test nucleus on another. Add freezing, reading memory with
symbols, and restarting. Then bring up the USB controller, the Ethernet
adapter, TCP and HTTP. Add the SQLite history in memory and its copy on
the card last, so that every earlier step works without them. The test
nucleus needs only what M1 built and a few deliberate ways to fail.

**Demonstration.** Start a nucleus that waits forever with interrupts
off. From the workstation, name the function and line where each processor
stands. Upload a corrected nucleus and start it over the same TCP
connection. Repeat with a nucleus that damages its own page tables. Ask
one SQL question that compares the two runs. Switch the laptop off, start
it again and ask about the earlier runs. Kill the database code on purpose
and show that the monitor still answers. Boot the same nucleus file
without the monitor and compare the checksums.

**First lesson.** Take the saved registers of a stopped processor and the
symbols of its build. Find the line on paper before asking the monitor.
Then force a triple fault and explain why this time the answer comes from
the M1 record.

### M3. Nucleus

**Question.** Can a client continue while its provider is replaced?

Implement address spaces and user entry, then timer preemption, waits,
process teardown, capabilities and endpoints. Add the native startup
library and the first supervisor. Use the monitor to load each build and
to read its trace. Start with a client and two compiled
implementations of the counter in the same boot bundle. The name,
restart policy and counter protocol belong outside privileged code.

**Demonstration.** Run a computation that never voluntarily yields
beside a client. In separate tests, fault a program, exhaust its
memory allowance, attempt a reply from the wrong receiver
and deliver a wake at the edge of sleep. Inspect the trace and reconcile
page ownership. Switch the counter while requests wait. Repeat the
two-client echo experiment from section 2 with native clients and
100 replacements. This tests the same delivery rule before HTTP or
QuickJS exists. It does not reproduce the earlier transport timings.
Repeat the final run in a production boot, without the monitor.
Verify values, versions and totals. Introduce a wrong response to prove
the test can fail. Exercise the two sides of the take boundary separately.

**First lesson.** Stop the receiver before and after taking request 7.
Predict which process can answer and what the client will learn.

### M4. Programmable OS

**Question.** Can a developer discover and change the running system
without rebuilding its nucleus?

Add the native network and HTTP services, which reach the cable through
the monitor's ring (section 7).
Port the F12 grammar and generators with their tests, attach QuickJS
to the native service runtime and add the shell, language-specific
HTTP operations, live descriptions, events and replacement. Give a
native service a generated JS client and a restricted sandbox. Keep
the HTTP service and supervision usable without QuickJS.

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

Begin with device grants, DMA isolation and a user-mode driver for the USB
Ethernet adapter. This gives production boots a network. Add enrollment
of a workstation and an orderly kernel handover.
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
after removal. Show that inspection alone grants no right to install,
hand over or reset, and that a page from an unrelated origin cannot
trigger any of them. Compare power and missed work in alternating states.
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

## 15. How to check the evidence yourself

Which parts of the account above can you check without an OS build?
The new repository contains this guide, the four host exercises and
their recorded output. The OS and the interfaces in the proposed file
map are future work. If you are reading the PDF alone, you can trace
the numbers in sections 1, 2 and 9. The files are in the repository.

### Try the exercises with the files you have

In `glimmung-os` find the ticket directory below. The commands are
relative to that directory, alongside its `index.md`.

```text
ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/
```

The first two exercises need only Python 3 and this ticket. The fourth
also needs `sfdisk`, `mkfs.vfat` and `fsck.fat`, and writes only to an
image file in the directory you name. For the third, replace the path with the root of a trusted earlier F12 checkout.
It executes that checkout's JavaScript in the host process. We used
Node 24.18.0. With both checkouts, try the JS example first. With only
this repository, try the two possible policies for a lost reply first.

```sh
python3 -I scripts/01-dependencies.py sources/edges.txt
python3 -I scripts/02-at-the-cut.py
node scripts/03-counter.mjs /path/to/2026-12-24--f12-os
python3 -I scripts/04-debug-partition.py /tmp/card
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
4. Predict which damaged cards the monitor must refuse to write to. Compare
   with `sources/debug-partition.txt`. The script also measures the size of
   a trace event and kills a program that is saving them. It uses
   ordinary files. It does not test the card reader or a loss of power.

For a broader baseline, from the F12 root run the existing suite with
the local resource limits on the desk machine.

```sh
SHORT=1 tools/careful.sh node book/kern/devloop/host/describetest.mjs
```

The suite ran against a later checkout than the reading list. See
`sources/describetest.txt` for the full revision and result. The two
files that `03-counter.mjs` loads were unchanged between those revisions.

### Optional reading in the earlier source tree

You can start M1 without finishing this reading list. Pick a question
when you want to check a claim or find the original test.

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
- **How can one processor restart another?** Read `kernel/smp.c:222–246`
  for INIT and the start message, and `447–454` for the warning about
  leaving a processor in between. `kernel/stuck.c:1–60` reports where a
  hung kernel was, from an NMI.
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

### Optional run logs and project reports

A **run** identifies a session on the laptop. During one run devloop
could hand control to a new kernel without powering down. Each such
handover advanced the **kernel generation** (`kernel/handover.c:96–105`).
A service like `echo` could change version many times within a single
generation. Thus `cycle50-gen146` identifies generation 146 of run 50.
It tells us nothing about which version of `echo` was installed.

The original service replacement log is in F12 ticket `F12-SERVICES`,
under `ttmp/2026/12/24/`, `sources/06-replace-laptop.txt:1–3`.
Its workload is `scripts/06-replace.py`. For the earlier microSD boot,
read `notes/diary/2026-12-25-99-a-start-that-asks-nobody.md` in the
same repository. The menu and idle measurements in sections 4 and 10
come from the following files under `notes/hw-runs/`.

```text
2026-12-26-cycle50-gen146-how-fast-is-the-desk-2.txt
    lines 143–147, menu latency under competing work
2026-12-25-cycle49-gen1-power-idle.txt
    lines 1–3 and 19–24, previous warnings and idle power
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

These decisions become useful when the corresponding milestone has
an implementation to measure. None is a prerequisite for a first boot.

- **A monitor underneath the nucleus** could catch a triple fault and watch single memory cells. Devloop's `kernel/vmx.c` starts virtual machines on this laptop. Consider it when a failure escapes the separate processor.
- **Binary encodings and budgets** belong to their first consuming child tickets, where memory and latency can be measured.
- **Further language runtimes** follow the first JS client and SQL evaluator. Each adds only the import or evaluation operations it can actually provide.
- **Engine and compiler backend choices** need a pinned build and independent workload comparison in M6 and M7.
- **Exact hardware protocols and power thresholds** require a device ticket with primary references and laptop evidence.
- **Other machine ports** wait for a second concrete target. The first implementation teaches the F12 directly.

Return to the black screen we started with. The first question for
M1 is whether the nucleus ever received control. Draw the boot record,
mark the memory holding the evidence and choose the faulting instruction
for the test. The first success will be a reader able to recover that
instruction's address and identify the build that ran it, without yet
needing a working screen.
