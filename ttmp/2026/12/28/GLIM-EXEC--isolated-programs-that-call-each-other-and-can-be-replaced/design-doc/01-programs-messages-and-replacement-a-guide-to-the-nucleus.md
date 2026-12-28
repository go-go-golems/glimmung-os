---
Title: 'Programs, messages and replacement: a guide to the nucleus'
Ticket: GLIM-EXEC
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/02-glimmung-os-roadmap-and-implementation-guide.md
      Note: Sections 4, 5, 8 and 9 give the rules that this guide turns into code
    - Path: repo://arch/x86_64/traps.S
      Note: Every way into the kernel; gets a second branch for programs
    - Path: repo://nucleus/memory/frames.c
      Note: The only source of memory for spaces
    - Path: repo://lib/kernel/events.h
      Note: What the history can say about a run
ExternalSources: []
Summary: Guide for milestone M3. Separate programs on one processor, a timer that takes the processor back, messages through endpoints, and a first program that replaces a service while its clients wait.
LastUpdated: 2026-12-28T16:00:00-05:00
WhatFor: Understand and build milestone M3 without knowing the project before.
WhenToUse: Read before working in nucleus/execution, nucleus/ipc, nucleus/memory/space.c or programs/.
---

# Programs, messages and replacement: a guide to the nucleus

This guide is for milestone M3. It assumes that you know C. It explains what a
kernel has to do for programs, and how ours will do it. Everything here is a
plan. Section 13 lists the steps. When they are done, a last section will say what
came out differently.

## 1. What will work at the end?

A client asks a counter to add 1, again and again. While it does that, we stop
the counter's program and start another version of it, a hundred times. The
client notices nothing but a longer wait now and then:

```text
client: 100000 answers, the count is 100000
init: the counter was replaced 100 times, version 2 serves now
```

Four things make this hard, and each is a part of this guide.

- The client and the counter must not be able to damage each other. (Section 3)
- A program that never stops calculating must not keep the others from running.
  (Sections 4 and 5)
- The question has to reach whichever counter runs at the moment. (Section 6)
- If a counter ends in the middle of its work, the client must learn the truth,
  which can be "nobody knows whether it was added". (Section 7)

The nucleus will know nothing of counters, clients or versions. It offers memory,
time and messages. Who runs, and what replaces what, is decided by an ordinary
program with the name `init`.

## 2. What exists already

The **nucleus** is our kernel. It starts, lists which pages of memory are free,
reports its own crashes, and then has nothing to do. There are no programs yet.

The **monitor** is a second kernel for the developer, on a processor of its own.
It starts the nucleus, stops it, and keeps a history of what it did in a database
(GLIM-MONITOR, design 03). It is how we will look at what we build here. The
nucleus does not know that it exists.

These pieces are used in this guide:

| Piece | What it gives us |
|---|---|
| `nucleus/memory/frames.c` | `frame_take()`, `frame_give()`: one page of 4096 bytes of physical memory, a *frame* |
| `boot/image.c` | `map()`: makes a virtual address show a frame |
| `arch/x86_64/traps.S`, `traps.c` | 256 entry points for whatever interrupts the processor. All lead to `trap()` |
| `lib/kernel/events.c` | `event()`: writes down what happened, for the monitor's history |

`struct trap` in `arch/x86_64/traps.h` is important here. When something interrupts
the processor, `traps.S` puts all registers on the stack in the order of this
structure. If the same registers are put back later, the interrupted code goes on
and cannot tell that anything happened.

## 3. A program that cannot reach the others

### Two rights levels

The processor always runs at one of two levels that matter to us. At level 0 it
may do everything. At level 3 it may calculate and use memory that was marked for
it. Everything else fails: talking to devices, switching interrupts off, changing
page tables. The kernel runs at level 0, and programs run at level 3.

### A space for each program

A program uses *virtual* addresses. Page tables say which frame each one means.
Each program gets page tables of its own, a **space**. So the address `400000`
can mean one frame in the client and another one in the counter.

```text
 virtual address         client                  counter
 0000 7fff ffff f000   +---------+             +---------+
                       | stack   | frame 5120  | stack   | frame 7001
                       |  ...    |             |  ...    |
 0000 0000 0040 0000   | program | frame 5011  | program | frame 6904
 0000 0000 0000 0000   +---------+             +---------+
                         nothing                 nothing
 ffff 8000 0000 0000   +---------+             +---------+
                       | the nucleus: the same in both,   |
                       | and only for level 0             |
                       +---------+             +---------+
```

The upper half is the same in all spaces. When a program is interrupted, the
processor goes on with the nucleus's code at once, and that code has to be mapped
at that moment. Its entries lack the bit "user", so a program that touches such an
address gets a fault.

```c
/* nucleus/memory/space.h */
struct space {
    u64 tables;        /* physical address of the first table */
    u32 pages, most;   /* frames that belong to it, and how many it may have */
};
int space_start(struct space *s, u32 most);
/* A new page for the program, filled with 0. 0: too many, or none is left */
void *space_add(struct space *s, u64 address, u64 rights);
/* All frames go back, the tables as well */
void space_end(struct space *s);
/* Copy between the nucleus and a program. 0: the program has no such memory */
int space_read(const struct space *s, u64 from, void *to, u64 bytes);
int space_write(const struct space *s, u64 to, const void *from, u64 bytes);
```

`pages` counts the tables as well. A program that spreads its pages over the whole
address space would otherwise use memory that nobody has counted.

### An address from a program is a number, not a pointer

A program asks the nucleus to send the bytes at address X. If the nucleus simply
read from X, the program could name an address of the nucleus, or one that is not
mapped. So `space_read()` walks through the program's own tables and checks each
page for the bit "user", and for writing also the bit "writable". Then it copies
through the direct map, where all memory is visible to the nucleus. No fault can
happen, so none has to be caught.

Devloop, our earlier system, copied from the program's address directly and caught
the fault. That is faster for large copies. Our messages have 4096 bytes at most.

## 4. Into the nucleus and out again

A running program leaves the processor in three ways only:

- **a call**: it wants something from the nucleus,
- **a fault**: one of its instructions has failed,
- **an interrupt**: something from outside, for us at first only the timer.

### Registers go directly into the thread's record

The registers of the program have to be kept until it runs again. The usual design
gives each program a second stack inside the kernel, on which the registers lie and
on which the kernel's functions for this program run. If such a function has to
wait, it stops in the middle, and its stack stays as it is.

We do it differently, for a reason that the roadmap gives: somebody who looks at
the system should be able to read what a program waits for. On a stopped stack this
is hidden in return addresses. So there is **one record for each thread**, and what
it waits for is a field in it.

```c
/* nucleus/execution/thread.h */
struct thread {
    struct trap registers;     /* its first field, and 16-byte aligned */
    enum { FREE, READY, WAITING, ENDED } state;
    struct process *process;
    u64 wait_until;            /* if it waits: at this time it goes on */
};
```

A **thread** is one sequence of instructions with its registers. A **process** is
what a program owns: its space, its rights, its account of time. In M3 each process
has exactly one thread.

The processor helps us. When it changes from level 3 to level 0, it takes a new
stack pointer from a structure in memory, the *task state segment* (TSS), and
pushes five values there (Intel SDM volume 3A, sections 7.14.2 and 7.14.4). We let
that field point to the **end of the thread's `registers`**. So the processor and
`traps.S` write directly into the record.

```text
 tss.stack_from_user[0] --+
                          v
 struct thread  [ r15 ... rax | number, error | rip cs flags rsp ss ]
                  <--- pushed by traps.S ---->  <- by the processor ->

 save_all:
     push the registers
     if we came from level 3
         rsp = top of the nucleus's only stack
     call trap(registers)                      C code from here on

 to go on:
     tss.stack_from_user[0] = end of the next thread's registers
     cr3 = its page tables, if they are other ones
     rsp = the next thread's registers
     pop everything, iretq
```

It follows that the nucleus needs one stack for each *processor* and none for each
program. After each entry it starts at the top again. Nothing may be left on it that
is still needed after a program has run.

### Calls

There is a special instruction for calls, SYSCALL. It is faster than an interrupt,
but it does not change the stack and has rules of its own for the way back. We begin
with `int $0x80`, an interrupt that the program causes itself. Then all three ways
arrive in the same form. If a measurement shows that this matters, SYSCALL can be
added in `traps.S` alone.

```text
 rax   which call                    after it: the result
 rdi rsi rdx r10 r8   arguments      rdx: a second result
 result < 0: refused, and the number says why (abi/calls.h)
```

### Faults

A fault in a program ends this program and nobody else. The nucleus keeps a record
of it: which trap, at which instruction, and for a page fault which address. Whoever
has started the program can ask for it. A fault in the nucleus itself remains what
it was, a crash with a report.

## 5. Who gets the processor?

M3 uses one processor. More of them come with M5. Inside the nucleus interrupts are
off, so no function of it is ever interrupted in the middle, except by the monitor.

### Taking it back

Before a program begins to run, the nucleus sets an alarm. Each processor has a
timer in its APIC that can interrupt at a given value of the clock (section
13.5.4.1, "TSC-Deadline Mode"). The alarm is set for the earlier one of two times:

- the end of this program's turn, 5 ms from now,
- the first time at which a waiting thread wants to be woken.

When the timer interrupts, the program's registers are in its record as after a
call. The nucleus can choose somebody else, and the program notices nothing.

### The least used comes first

Each process has an account of the time that it has had. Whoever is ready and has the
least gets the next turn. Two details are needed:

- **Sleep is not saved up.** Otherwise a program that has slept for an hour could
  keep the processor for an hour. When somebody wakes, their account is raised to at
  least the lowest one among the others that are ready, less one turn (and never
  below 0). If nobody else is ready, it stays as it is. A new process begins with
  the lowest account of those that are ready.
- **The account belongs to the process**, not to the thread. Otherwise a program
  could get more by having more threads.

Devloop had a rule before that preferred whoever gave the processor up early. Opening
a menu took 48 ms alone and 972 ms beside six busy threads. With accounts it was
95 ms.

### Nobody is ready

Then the processor sleeps with `hlt` until an interrupt comes. There is a trap in
this. Suppose the nucleus finds nobody ready, and the timer interrupts just before
`hlt`. Then the processor sleeps although somebody has become ready.

The solution is a rule of the processor: `sti` allows interrupts only *after the next
instruction*. So in `sti; hlt` no interrupt can come between the two. One that was
waiting ends the `hlt` at once.

```text
 on every entry
     charge the time since the last exit to the process that ran
     handle the call, the fault or the interrupt
     wake threads whose time has come
     next = the ready thread with the smallest account
     if there is one:  set the alarm, go to it
     otherwise:        set the alarm if somebody waits for a time,
                      sti; hlt; cli, and look again
```

## 6. Messages

### An endpoint is a place, not a program

The client must be able to ask "the counter" without knowing which program that is
today. So it does not send to a program. It sends to an **endpoint**, a queue in the
nucleus. At any time at most one process may take messages out of it, its *receiver*.
Changing the receiver is the whole mechanism of a replacement.

```text
              endpoint E
 client ----> [ 9 | 8 ] ----> receiver: counter A
                                  change the receiver
 client ----> [ 9 | 8 ] ----> receiver: counter B
```

### Rights are numbers that only the nucleus can give out

A program refers to an endpoint by a **handle**, a small number. The nucleus looks it
up in a table that belongs to this program. In another program the same number means
something else or nothing.

| Program | Handle | Object | May |
|---|---|---|---|
| client | 3 | E | send |
| init | 8 | E | choose the receiver, give rights to others |
| counter A | 5 | E | take |

A place in this table will be used again after it was closed. An old number must not
suddenly mean the new object. So the upper part of a handle is a counter that changes
at each reuse of the place, and the nucleus compares it.

### The way of a request

```text
 client                    nucleus                      counter A
 send(3, "add 1", until)
   -> request 7            7 is in the queue of E
 wait(until)               client waits
                           A is ready               wait() -> "E has something"
                                                    take(5) -> "add 1", right R7
                           7 is taken by A
                                                    reply(R7, "41")
                           7 is answered
 wait returns "7 is answered"
 collect(7) -> "41"
```

`send` does not wait. So a program can have several requests on their way, which the
HTTP service of M4 will need. The library has a function `ask()` that does all three
steps.

A request is in exactly one of these states, and only the nucleus changes it:

```text
            take            reply
 QUEUED ----------> TAKEN ---------> ANSWERED ---> collect: the place is free
   |                  |
   | until is over    | until is over, or the receiver has ended
   v                  v
 EXPIRED           UNKNOWN
```

The two ends at the bottom are different answers. `EXPIRED` means: nobody has seen
the request, and you may send it again. `UNKNOWN` means: somebody has taken it, and
it may have had an effect.

**R7 is a right to answer once.** It is the number of the request, which is never
used again while this nucleus runs. The nucleus notes which process has taken it. If another process uses this number, or the
same one twice, the answer is refused. So a counter that was replaced cannot answer
requests of its successor, and a late answer to a request that has expired goes
nowhere.

### Memory for answers

When A answers, there must be room for the answer, even if all memory is used up.
Otherwise A could not finish its work, and the client would wait in vain. So each
request gets one frame when it is *sent*. It holds the question first and the answer
later, and it is counted as the client's. A client that has no frames left cannot
send. It is told so at once, and nobody else suffers from it.

## 7. When somebody ends

A program can end by itself, by a fault, or because somebody stops it. In all three
cases the nucleus does the same:

1. Its thread does not run any more.
2. Where it was the receiver, there is none now. Requests that wait there **stay**.
3. Requests that it has taken and not answered become `UNKNOWN`. Their clients wake up.
4. Requests that it has sent itself disappear, with their frames.
5. Its handles are closed and its space is given back.
6. Whoever has started it is told, and can read how it ended.

Why are the requests of point 3 not simply given to the next receiver? Suppose the
counter has added 1 and ends before it answers. A second counter that gets the same
request adds 1 again. The nucleus saw in both cases the same: taken, and not
answered. It cannot know what happened in between, so it must not guess.

There is an order for a *planned* replacement that avoids `UNKNOWN`:

```text
 init                               A                  E
 bind(E, nobody)                    finishes 7         8 and 9 wait
 ask A: "hand over"          --->   answers "count 41"
 stop A
 start B with "count 41"
 bind(E, B)                                            B takes 8
```

## 8. init, the first program

The loader reads two files, the nucleus and a **bundle** with all programs:

```text
 out/card/programs.bin
     "GLIMPROG", number of programs
     for each: name (24 bytes), offset, bytes
     the ELF files
```

The nucleus starts only the first program of the bundle and gives it all rights. The
program finds the bundle in its own space, read-only, and starts the others from it.
So the nucleus contains no list of programs. Adding one changes the bundle and leaves
`nucleus.elf` as it is, byte for byte. A test compares that.

`init` builds a program like this:

```text
 p = process_create("counter", 64 pages)
 for each part of the ELF file
     memory_add(p, address, bytes, rights, from)
 memory_add(p, stack)
 h = grant(p, E, TAKE)
 process_start(p, entry, stack, h)
```

`lib/program/` has the code that reads an ELF file. The nucleus uses it for `init`,
and `init` for the others.

## 9. All calls

```c
/* abi/calls.h: the nucleus and all programs are compiled with this. A handle is an
 * i64, and all of these return a refusal below 0 */
handle process_create(const char *name, u32 most_pages);
int    memory_add(handle process, u64 address, u64 bytes, u32 rights,
                  const void *from, u64 from_bytes);
int    process_start(handle process, u64 entry, u64 stack, u64 argument);
int    process_stop(handle process);
int    process_ask(handle process, struct process_report *to);

handle endpoint_create(void);
int    endpoint_bind(handle endpoint, handle process);  /* 0: nobody */
handle grant(handle process, handle mine, u32 rights);  /* its handle */
int    revoke(handle process, handle its);
int    handle_close(handle mine);

i64    send(handle endpoint, const void *from, u64 bytes, u64 until);
int    collect(u64 request, void *to, u64 room);
int    take(handle endpoint, void *to, u64 room, u64 *right);
int    reply(u64 right, const void *from, u64 bytes);
int    wait(u64 until, struct happening *to);

u64    clock_now(void);       /* nanoseconds since the start */
void   log_line(const char *text, u64 bytes);
void   end(int result);
```

`wait` returns one of: a request of mine has come to its end, an endpoint of mine has
something to take, a program that I started has ended, the time is over. It says
which one. Before it lets the thread sleep, it looks whether one of these is true
already. As the nucleus is never interrupted, nothing can happen between looking and
sleeping.

## 10. The rules in detail

A reader of the first draft asked what happens in many cases that it left open. These
are the answers, and the tests check them.

**Results.** Every call returns one signed number of 64 bits. Below 0 is a refusal.
Handles and numbers of requests are above 0. Times are nanoseconds since the start of
the machine, as `clock_now()` returns them, and always a point in time and never a
length.

**Rights.** There are three: `SEND`, `TAKE` and `MANAGE`. Whoever creates an object gets
a handle with all of them. `grant`, `revoke` and `endpoint_bind` need `MANAGE` for the
object, and `grant` cannot give more than the giver has. Everything that is done to a
process needs `MANAGE` for it.

**The receiver.** `take` needs both: a handle with `TAKE`, and to be the receiver at
this moment. `endpoint_bind` alone gives no handle.

**How long things live.**

| Thing | It ends when |
|---|---|
| Endpoint | the last handle to it is closed. Requests that wait there become `EXPIRED` |
| Request | the client has collected its result, or the client ends |
| Process | it ends, or is stopped. Its *report* stays until its creator closes the handle |
| Children | their creator ends: they end, too. So nobody is left without an owner |

**A process that was not started yet** has the state `NEW`. It can be stopped like
others. `process_stop` returns when everything is given back.

**Requests.**

- They are taken in the order in which they were sent.
- 4096 bytes at most. If the memory for the answer to `take` or `collect` is too small
  or not there, the call is refused, and the request stays as it was.
- A process can have 16 at a time. So answers that nobody collects are limited.
- `collect` returns the number of bytes, or the refusal `EXPIRED` or `UNKNOWN`. Each of
  these three frees the request. Before that it returns `NOT_YET`.
- At each entry into the nucleus, time comes first. A request whose time is over is
  retired before the call is looked at. An answer that comes at the same moment is late.
- A late `reply` returns `NO_SUCH_REQUEST`. The receiver learns nothing else.

**wait** reports one thing, in this order: a request of mine that has its end, a child
that has ended and whose report I have not read, an endpoint that I receive for and
that is not empty, the time. It reports the same thing again until I have dealt with it.
So nothing gets lost if a program ignores an answer.

**A frame of a request** counts against the client's limit of pages until the request is
freed.

## 11. What the history shows

New kinds of events: `begin` and `over` for a process, `run` when the processor goes
to another process, `send`, `took`, `reply`, `fate` when a request ends without an
answer. Each event gets the number of a process, and `a` is the
number of the request. The process is the one that has made the call. For `fate` it is
the client. `run` below is the number of the nucleus's whole run, as in every table of
the history. So this question works in M3:

```sql
select ns, process, event from events where run = 13 and a = 7
 and event in ('send', 'took', 'reply', 'fate') order by seq
```

The live tables get two more: `processes` with their state, pages and time, and
`requests`.

## 12. Decisions

- **One kernel stack, and records instead of stopped functions.** The other way is
  easier for calls that wait several times. Ours have one wait. *Consequence:* no
  function of the nucleus may wait. Whatever takes long has to be a program.
- **`int $0x80` first.** *Consequence:* a call costs more than it could. Measure
  `ask()` in step 5. If two calls of the nucleus take a relevant part of it, add
  SYSCALL.
- **Copy, no shared memory.** Up to 4096 bytes. *Consequence:* M4 needs another way
  for larger things. It is added with its first user.
- **Fixed tables** for processes (64), endpoints (64) and requests (256). Nothing in
  the nucleus asks for memory in the middle of an operation. *Consequence:* there are
  limits, and each has an answer that says so.
- **No fractions for programs yet.** SSE stays off, so its registers need not be
  saved. A program that uses it is ended. M4 needs it for JavaScript.

## 13. The steps

Each step can be tried, and each has a test in `tests/run.sh`.

1. **A program runs.** Spaces, the bundle, level 3, calls `log_line` and `end`.
   *Try:* a program says hello. Another one writes to an address of the nucleus, and
   only this one ends.
2. **Nobody keeps the processor.** Timer, turns, accounts, idle. *Try:* a program that
   loops forever, and one that writes a line every 100 ms.
3. **init starts the others.** Processes, handles, `grant`, reports of ends. *Try:*
   start and stop a program 1000 times. The number of free frames is the same.
4. **Messages.** Endpoints, requests, `wait`. *Try:* the counter answers 100,000
   questions.
5. **Ends and replacement.** The rules of section 7. *Try:* the example of section 1,
   and a counter that ends before and after `take`.
6. **The history knows programs.** Events and live tables.
7. **Without the monitor.** The same demonstration in a production start, with the
   same `nucleus.elf`.

The tests have to be able to fail. A counter that answers one time too much is part of
the bundle for this purpose, and the client has to find it.

## 14. What this does not show

One processor, no devices, no large data. Time in a simulator says little about time
on the laptop. The laptop's firmware can leave settings behind that QEMU does not
have. All of it has to be repeated there.

## 15. Where to look

| Question | File |
|---|---|
| How does a trap arrive today? | `arch/x86_64/traps.S`, `lib/kernel/faults.c` |
| How are page tables built? | `boot/image.c`, `map()` |
| How did devloop share the processor? | `kernel/proc.c:845-875` in the earlier project |
| How did devloop pass messages? | `kernel/message.c` there. It identifies a receiver by a pointer, and names services inside of the kernel. We do neither |
| What is a milestone supposed to show? | the roadmap, section 14 |

## 16. What turned out differently

- **The alarm is not set at each exit.** Setting it leaves the simulated machine, and
  one question took 17.6 us. An alarm that comes too early does no harm, so an earlier
  one stays. Now it is 6.9 us. A question consists of seven or more entries into the
  nucleus, so `int $0x80` stays for now.
- **A counter knows no handle.** `wait` says which endpoint has something. `init` talks
  to a counter at an endpoint of its own, also for the handing over, while the clients'
  endpoint has no receiver.
- **`fates` found a refusal that became a large number.** `UNKNOWN` is an `int`, and the
  other branch of the same expression was a `u32`. C made both unsigned.
- **The nucleus file was not the same in another folder.** The code was, but its build
  number comes from a sum over debug information, which had the folder's name in it.
  The path is taken out now.
- **The settings are shown to `init`**, one page below the bundle, read-only.

