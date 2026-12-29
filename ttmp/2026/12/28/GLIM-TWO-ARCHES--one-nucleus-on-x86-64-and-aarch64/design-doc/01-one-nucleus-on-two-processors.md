---
Title: One nucleus on two processors
Ticket: GLIM-TWO-ARCHES
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://arch/README.md
      Note: The agreement between both processors
    - Path: repo://arch/aarch64/processor.c
      Note: Known state, page tables, the end
    - Path: repo://arch/aarch64/traps.S
      Note: Entry from a program and from the kernel
    - Path: repo://boot/virt/main.c
      Note: The loader for QEMU virt
    - Path: repo://nucleus/execution/process.c
      Note: The path of a call and of a fault
    - Path: repo://tests/run.sh
      Note: arm_labs, arm_programs, arm_many, one_place
ExternalSources: []
Summary: What Glimmung is, how its kernel runs programs, and how the same source does that on x86-64 and on AArch64. Analysis of pull request 1, the design of the merge, its steps, and what is open.
LastUpdated: 2026-12-28T20:00:00-05:00
WhatFor: Understand the system well enough to change it on both processors.
WhenToUse: Before the first change to nucleus/, arch/ or boot/virt/, or when a third processor is considered.
---

# One nucleus on two processors

A program writes to address 0. The program must end, and neither the kernel nor any other
program may be harmed. On the Framework
Laptop's processor, an x86-64, Glimmung's kernel already did that. A pull request brought a
second kernel for AArch64, the processor family in Arm computers. It could start, report its
own mistakes and be observed, and it had no programs.

This guide explains the whole path of that one bad write, on both processors. On the way it
introduces every part of the system that you need for it. Then it says what we changed to make
one source serve both, why, and what is still missing.

**For whom.** You read C and know what a pointer and a processor register are. You have not
worked on a kernel, and you know nothing about this project.

**What works at the end.** Try it now. It takes a minute, needs Linux, and no Arm computer:

```sh
sudo apt install qemu-system-arm clang lld llvm   # or tools/aarch64/get-qemu.sh, without root
python3 tools/aarch64/build.py
tools/aarch64/qemu.sh demo=trouble
```

```text
nucleus: 64548 of 327680 frames are free, 252 MiB
nucleus: 1 processors run programs
nucleus: program 2, trouble, has failed: trap 14 at 400030, address 0
   ... five more programs that misbehave ...
init: everybody who misbehaved has ended, and nobody else
init: trouble: good
nucleus: end of run, 64548 frames are free
```

Line 3 is our bad write. The program with number 2 has failed at its instruction `400030`,
because it used address 0. The first and the last line name the same number of free pages:
everything that the six programs had was given back. `tools/build.sh && tools/qemu.sh
demo=trouble` does the same on x86-64, with the same words.

## 1. What Glimmung is

Glimmung OS is an operating system for one laptop, written to be read. Its central part is
small, and everything else is a program that can end and be replaced while the machine runs.

| Part | What it does | Folder |
|---|---|---|
| **Loader** | puts the kernel into memory, describes the machine to it, and is gone | `boot/` |
| **Nucleus** | the kernel. It decides who owns which memory, which program runs, and who may send a message to whom | `nucleus/` |
| **Programs** | everything else: drivers, HTTP, the JavaScript engine. `init` is the first one and starts the others | `programs/`, `services/`, `runtimes/` |
| **Monitor** | a second kernel for development, on a processor of its own. It looks at the nucleus from outside | `monitor/` |

```text
   program      program      init            exception level 0 / ring 3:
      |            |           |             cannot change the machine
  ----+------------+-----------+----  calls: "send this", "what time is it?"
                nucleus                      level 1 / ring 0
  -----------------------------------
      processors, memory, timer              the machine
```

The nucleus has one rule that explains most of its code: **nothing in it waits**. Every program
has a stack of its own, in its own memory, for its own functions. Many kernels give each
program a second stack, on which the *kernel* works for it. Ours does not. A program that waits
for a message is a record in memory which says so. For the work of the nucleus there is one stack
for each processor. So every way into the nucleus begins on an empty stack, does its work, and
leaves by choosing who runs next.

A few words are used in one sense only from here on:

| Word | Meaning |
|---|---|
| simulator | QEMU, a Linux program that behaves like a computer. "virt" is the simplest Arm board that it knows |
| machine | one simulated computer, from its start to its end |
| demo | a series of programs that `init` starts to show something, `demo=NAME` |
| trial | the nucleus alone does something on purpose, for example a bad write, `trial=NAME` |
| lab | a chapter of the handbook, and the trials that belong to it |
| event, ring | the nucleus notes what it does as events of 40 bytes, in an array with 4096 places. After the last place it begins again at the first, and the oldest are lost |

## 2. What a kernel needs from a processor

Four abilities of the processor make isolated programs possible. Each exists on x86-64 and on
AArch64 in a different form.

### 2.1 Two levels

At the lower level some instructions are refused, for example the one that switches interrupts
off. Programs run there. x86-64 calls it ring 3, AArch64 calls it exception level 0 (EL0). The
kernel runs in ring 0, or at EL1.

### 2.2 Translated addresses

Physical memory is divided into **frames** of 4096 bytes. (Both processors can do other sizes and
other numbers of steps. This is what we have chosen on both.) An address in a program is not the
address of a frame. The processor translates it, in four steps of nine bits, with tables that
the kernel has written. An **entry** of the last table has the address of a frame, and rights:
may a program use it, write to it, run it?

```text
 address 0x400030 in the program
   bits 47-39 = 0     -> entry 0 of the first table  -> second table
   bits 38-30 = 0     -> entry 0                     -> third table
   bits 29-21 = 2     -> entry 2                     -> fourth table
   bits 20-12 = 0     -> entry 0                     -> a frame, and its rights
   bits 11-0  = 0x030 -> the byte in the frame
```

Address 0 has no entry in the fourth table. That is on purpose, because a null pointer is a
common mistake. All tables of one program together are its **space**
(`nucleus/memory/space.c`).

So the steps and sizes are equal here. The processors differ in the bits of the entry, and in
where the translation begins:

| | x86-64 | AArch64 |
|---|---|---|
| Register with the first table | `CR3` | `TTBR0_EL1` for addresses that begin with zeros, `TTBR1_EL1` for those that begin with ones |
| "May write" | bit 1 is set | bit 7 is **not** set |
| "A program may use it" | bit 2, in every step | bit 6 of the last entry |
| "May not run" | bit 63 | bit 54 for programs, bit 53 for the kernel |
| "This is a device" | bits 3 and 4 | a number that selects from a list in another register |

The nucleus has to be visible while a program runs, or the processor could not continue there
after an interruption. On x86-64 the upper half of every program's first table repeats the entries of
the nucleus. On AArch64 the nucleus has a root of its own and nothing is repeated.

### 2.3 Traps

A **trap** is what happens when an instruction cannot be completed, or something from outside
interrupts the processor: it stores where it was and jumps to an address that the kernel has
named before.

- x86-64 numbers its traps from 0 to 255 and has a function for each. 14 is a page fault: an
  address could not be translated, or a right was missing.
- AArch64 has 16 places to jump to. They tell which level was interrupted and whether it was an
  instruction or an interrupt. The reason is in a register, `ESR_EL1`. Its bits 26 to 31 are a
  class. Class `0x24` is a data access from EL0 that failed.

A program can also cause a trap on purpose. That is how it asks for something: `int $0x80` or
`svc #0`.

### 2.4 An alarm

A program that never ends and never asks must still give the processor back. A timer interrupts
it after five milliseconds.

### 2.5 Two processors and one memory

This one is no ability but a difficulty. Each processor has **caches**, small copies of memory that
are faster. Two questions follow, and they are not the same:

- **Can the other one see it?** Caches of processors agree with each other by themselves, as long
  as all of them are switched on. A processor whose caches are off, or a device, reads memory and
  may find an old value. Then the line has to be sent there: `to_memory()`.
- **In which order does the other one see it?** An Arm processor may make a later write visible
  before an earlier one. If the earlier one is a message and the later one says "it is there", the
  reader finds the word and not the message. A **barrier** keeps the order: `everybody_sees()`, or a
  write with `__ATOMIC_RELEASE`. x86-64 orders writes more strictly, so a forgotten barrier can
  stay unnoticed there.

### 2.6 A normal call, before the mistake

`init` asks what time it is. The functions in **bold** exist once, the others for each processor.

```text
 init: now()                programs/lib/program.c
   call_nucleus(CALL_CLOCK)   number 3 in a register, then svc #0 or int $0x80
        v
 traps.S                    store all registers in the record of init
        v
 **program_stopped()**      take the lock; charge init for its time.
        |                   The trap says TRAP_CALL, so:
        v
 **call_from()**            nucleus/execution/calls.c
   call_number() is 3       -> read the clock
   call_answer(result)      -> write it into the record, where the register is kept
        v
 **processes_run()**        who is next? perhaps init again
        v
 program_goes_on()          load all registers from the record; init has its answer
```

If the call is "wait for a message" and there is none, `call_from()` gives no answer. It marks the
record as waiting, and `processes_run()` chooses somebody else. Later, `wait_look()` finds that the
message is there, writes the answer into the record, and the program is ready again. An alarm takes
the same way as a call, only without a question.

## 3. The path of one bad write

Now follow `*p = 1` in `programs/trouble.c`, where `p` is 0. It begins like a call.

```text
 program "trouble"          a store to address 0     the same
        |                   no entry in the table
        v
 vectors + 0x400 (traps.S)                           trap_entries[14] (traps.S)
   store all registers in the record of the program
        v
 program_interrupted()                               (the number is known already)
   class 0x24 -> TRAP_PAGE_FAULT = 14
        v
 **program_stopped()**      nucleus/execution/process.c
   take the lock, charge the time, vector 14 is no call and no interrupt:
   fill in the report {trap 14, at 0x400030, address 0}
        v
 **process_end()**          give back handles, messages, all frames; wake its creator
        v
 **processes_run()**        choose the next program: init
        v
 program_goes_on()          eret                     iretq
```

`init` was waiting. It wakes up because one of its children has ended, reads the report with
`process_ask()` and compares the trap number with what it had expected:

```c
{ 'n', 14 }, { 'k', 14 }, { 'c', 14 }, { 'i', 13 }, { 'o', 13 }, { 's', 14 },
```

This table in `programs/init.c` is the same for both processors. That is only possible because
the AArch64 side turns its classes into the numbers of x86-64 (decision 3 below).

### The structures on this path

| Structure | Where | What it holds |
|---|---|---|
| `struct trap` | `arch/*/traps.h` | all registers of what was interrupted. 176 bytes on x86-64, 320 on AArch64 |
| `struct process` | `nucleus/execution/process.h` | one program: its `struct trap`, its space, handles, time, state, and the report of its end |
| `struct space` | `nucleus/memory/space.h` | the first table, how many frames it has, and how many it may have |
| `struct frames` | `nucleus/memory/frames.h` | one bit for each frame of the machine: taken or free |
| `struct boot_info` | `boot/bootinfo.h` | what the loader tells the nucleus: memory, what is in use, processors, settings, programs |
| `struct event` | `lib/kernel/events.h` | one thing that happened, 40 bytes. The last 4096 are kept |

## 4. What the pull request brought, and what we found

The branch had 20 commits: a start at EL1 on QEMU's simulated board "virt", page tables, an
independent check of them, fault reports, the timer, a second processor, a second kernel that
survives the first, nine lab chapters, and tools that stop the simulated machine and compare its
memory with what it said. Its 28 machines and 31 checks passed here, too, with another version of
the simulator. (We added one, so there are 32 now.) We kept nearly all of it.

It had branched off before the nucleus could run programs. **Git merged it without a conflict,
and the result did not link:**

```text
ld.lld: error: undefined symbol: process_first
ld.lld: error: undefined symbol: nucleus_lock
ld.lld: error: undefined symbol: processors_start
ld.lld: error: undefined symbol: processes_run
```

Git compares lines. That a function now needs four others is not visible in lines.

We read the code ourselves, and DeepSeek 4.1 Flash read it in five parts
(`sources/review-*.txt`). Each finding was checked against the source or the manual before
anything changed.

### Repaired

| Finding | Where it was | What happens |
|---|---|---|
| **A word is written into a cache and read past it** | `partition.c:43` | see below |
| No cache is invalidated before the caches are switched on | `entry.S:59` | old contents could cover our tables and variables |
| `SCTLR_EL1` keeps bits of whoever was there before | `entry.S:61` | (`SCTLR_EL1` switches page tables and caches on.) The state is not known; the rule of this project is to write each control register as a whole |
| A fault during a fault stops in silence | `traps.S:28` | nobody learns that the report itself has failed |
| An unknown machine stops in silence | `main.c:37` | with four processors the screen simply stays empty |
| x0 of the kernel stays in `TPIDRRO_EL0` | `traps.S:9` | harmless without programs. With programs, each could read it |
| The architecture code decides by the name of a test whether to switch the machine off | `main.c:106` | a new test needs a change there |
| Eight shared files ask which processor it is | `lib/`, `nucleus/` | nobody sees what a processor has to provide |
| A test counts frames that are given back, and does not look which | `peer.py:194` | `peer.py` checks machines with two kernels. In the longest trial only the last 4096 events are left, and a frame given back twice was not noticed there |
| A reply of one kernel is missed if the other writes behind it | `peer.py:50` | the test fails now and then |

The first one deserves a closer look, because **no test here can show it**. During the start,
processor 0 runs without page tables and therefore without caches. It waits for a word that
processor 1 writes. Processor 1 has already switched its caches on:

```text
 processor 1:  ready = ticks      -> goes into its cache, and may stay there
 processor 0:  while (!ready) {}  -> reads memory, where ready is still 0
```

On a real processor this can wait until the time is over, and the machine does not start. QEMU
translates instructions and has no caches, so every write is visible at once. The repair is one
line after the write, `to_memory(&probe->ready)`, which is the instruction `dc cvac`. The two
kernels would have met this at their first start on real hardware.

### Not confirmed

A review by a model has to be checked like any other claim. These were wrong, and the reason is
worth knowing:

- *"The ACPI table SPCR is parsed at the wrong offset."* The base address there is a structure of
  12 bytes that begins at 40, and its address field is at 44. The code was right.
- *"Events are published in the wrong order."* Each event carries a seal, computed from all its
  other fields. A half-written one does not match, in whatever order its parts arrive.
- *"The allocator has no lock."* It is called with the lock of the whole nucleus.
- *"The interrupt controller needs a wait after each register."* The bit it waits for covers only
  the register that switches interrupts off.
- *"The second processor is never started."* The trial that needs it starts it itself.

### True, and left as it is

- *The list of free frames could be placed in memory that the firmware needs.* `frames_start()` avoids
  what is in use, but not a range that the firmware's map names twice, once as free and once as not.
  This is older than the pull request and needs a firmware that contradicts itself. It is a task of
  this ticket.
- *Twelve of the 28 trials are only checked by what they print.* Eight of these have to refuse a
  damaged table, so their message is the result. For the other four (`normal`, `memory`,
  `breakpoint`, `double`) the memory could be compared as well. For the remaining 16 it is.

## 5. The design: one list of what a processor provides

### 5.1 The rule

Shared code never asks which processor it is on. It includes a header in `arch/`, and that one
chooses:

```c
/* arch/call.h — how a program asks the nucleus for something, from both sides.
 * In the program: call_nucleus(). In the nucleus: call_number(), call_value()
 * and call_answer(). */
#pragma once
#if defined(__x86_64__)
#include "x86_64/call.h"
#elif defined(__aarch64__)
#include "aarch64/call.h"
#else
#error "there is no arch/ folder for this processor"
#endif
```

There are nine such headers, 143 lines together, most of them the comments that state the
agreement. A test (`tests/run.sh one_place`) refuses such a question anywhere else.

```text
   programs/  services/  runtimes/     nucleus/*.c, memory/, execution/, ipc/, device/
          \                              /            |
           \                            /             |  only the nucleus:
            v                          v              v
          arch/*.h   <-- the agreement         nucleus/x86_64/   nucleus/aarch64/
            |      \                             page table check, trials
            v       v
     arch/x86_64/  arch/aarch64/      <-- every kernel, also the monitor
            ^       ^
     boot/uefi/   boot/virt/          <-- before the kernel
```

### 5.2 The agreement, with its functions

This is the reference. The comments in the headers are the authority.

**`arch/cpu.h`**

```c
u64  ticks(void);                        /* only grows, at an even speed */
u64  ticks_and_processor(u32 *number);   /* and which processor this is */
void relax(void);   void wait_ticks(u64 n);
void interrupts_off(void);
void everybody_sees(void);               /* earlier writes before later ones */
void to_memory(const void *address);     /* this cache line goes to memory */
void code_ready(const void *from, u64 bytes);  /* data has become instructions */
_Noreturn void stop_here(void);
```

**`arch/paging.h`**

```c
u64 page_entry(u64 physical, u64 rights);  /* PRESENT MAP_WRITE MAP_USER MAP_NO_RUN MAP_DEVICE LENT */
u64 table_entry(u64 physical, u64 user);
u64 entry_rights(u64 entry);               /* 0: nothing is there */
void tables_changed(void);
enum { ONE_ROOT };                         /* 1: repeat the nucleus in each space */
```

**`arch/traps.h`**

```c
struct trap;                               /* the registers */
u64  trap_at(t), trap_stack(t), trap_frame(t), trap_address(t);
void trap_text(out, t, address);           /* "page fault at …: writing to …" */
void program_begins(struct trap *t, u64 entry, u64 stack, u64 argument);
void traps_save_to(u32 processor, struct trap *t, u64 stack);
_Noreturn void program_goes_on(const struct trap *t);
/* the nucleus provides: */
_Noreturn void program_stopped(struct trap *t);
```

**`arch/processor.h`**

```c
void processor_start(u64 tables, u32 number);  /* every control register gets our value */
void tables_use(u64 tables);                   /* a program's, or the kernel's own */
/* "Fractions" are the registers for floating point and vectors. The nucleus never uses
 * them. It only saves those of a program when another program gets the processor. */
void fractions_save(void *to), fractions_load(const void *from);   /* FRACTIONS bytes */
int  processor_begin(const struct boot_info *, u32 i, u64 stack, void (*main)(u64));
void send_interrupt(u32 processor, u32 trap);
```

**`arch/alarm.h`** `alarm_start()`, `alarm_at(ticks)`, `alarm_taken()`, `sleep_until_interrupt()`
· **`arch/call.h`** `call_nucleus()`, `call_number(t)`, `call_value(t, i)`, `call_answer(t, result)`
· **`arch/serial.h`** `serial_start(port)`, `serial_write()`
· **`arch/bytes.h`** `fill_bytes()`, `copy_bytes()`
· **`arch/forbidden.h`** three instructions that must end a program

### 5.3 The same page, two entries

The nucleus adds a page to a program with one line in `space_add()`:

```c
*entry = page_entry(frame, rights | MAP_USER);
```

For the data of a program at frame `0x40200000`, with the rights `MAP_WRITE | MAP_NO_RUN`:

```text
 x86-64    8000000040200007   bit 63 not run · bit 2 program · bit 1 write · bit 0 present
 AArch64   0060000040200f47   bits 54, 53 not run · bit 11 only this program · bit 10 used
                              bits 9, 8 shared · bit 6 program · bit 2 memory · bits 1, 0 page
```

There is no bit for writing in the second one, because bit 7 would forbid it. `entry_rights()` is
the way back. The nucleus needs it when it copies something for a program: may the program itself
write there?

### 5.4 Leaving for a program, and coming back

The most delicate part is the change of level. The idea is the same on both: **the processor
itself, or the first instruction, writes the registers into the record of the program**, not onto
a stack from which somebody would have to copy them.

```text
 program_goes_on(record):                     AArch64
   sp = record                                SP_EL1 points to the record while the
   ELR, SPSR, SP_EL0 = record.pc, ...         program runs. The program cannot see it.
   x0 ... x30 = record.x[]
   eret

 a trap from EL0:
   stp x0, x1, [sp]                           sp is still the record
   store the rest behind it
   sp = the number behind the record          the stack of this processor
   program_interrupted(record)
```

x86-64 does the first store in hardware: the task state segment names the place, and `iretq` and
the trap push and pop the same five values. In both cases `traps_save_to()` has written the
address of the stack into the number behind the record.

If the **kernel** is interrupted, its stack may be what is broken. So the AArch64 kernel keeps the
end of a reserve stack in `TPIDR_EL1` and touches the old stack never. While that reserve is in
use the register is 0. A second fault sees this and takes a last small stack, for one line.

### 5.5 Changing the space

```text
 tables_use(tables):                          AArch64
   wait until all new entries are visible     dsb ishst
   no low addresses from now on               TCR.EPD0 = 1
   TTBR0 = tables (or 0 for the kernel's own)
   forget all translations of this processor  tlbi vmalle1
   low addresses again, if it is a program    TCR.EPD0 = 0
```

The processor may read tables at any moment, also for an address that no instruction has asked
for. That is why the root is switched off first. On x86-64 one write to `CR3` does all of this.

### 5.6 The start

| | x86-64 | AArch64 on "virt" |
|---|---|---|
| Who begins | the firmware, UEFI | QEMU itself, there is no firmware |
| What is known | tables of the firmware | a device tree in memory, its address in x0 |
| Our loader | `boot/uefi/main.c`, a file of its own | `boot/virt/`, a part of the nucleus's file |
| Programs arrive | a file on the card | QEMU's `-initrd` |
| Settings | `glimmung.cfg`, one line each | the command line; spaces become ends of lines |
| Another processor | INIT, a start message, 16-bit code | PSCI: "begin at this address" |
| The common end | `kernel_main(record)` | `kernel_main(record)` |

`boot/virt/main.c` runs before there are page tables, and this makes one kind of address
dangerous. Take our variable `settings`:

```text
 where it lies in memory while boot/virt runs      0x400c4000    works now
 its address once the page tables are on           0xffffffff80044000   works later
```

(The numbers are examples; the difference is always the same.) An instruction that computes the
address from its own place gets the first one, and works. But the compiler may also store the
address as a constant in the finished program, for example for `struct text t = { settings, … }`.
The linker fills that constant in, and it only knows the second one. That happened to us: a write to
`0xffffffff800b5000` before anything was mapped there. `check_early()` in
`tools/aarch64/build.py` now looks for such constants in the compiled files and refuses them.

## 6. Decisions

**1. Headers that choose, and not a flag of the build.** With `-I arch/aarch64` and
`#include <cpu.h>` no `#if` would be needed at all. But then a file cannot be compiled without
knowing the flag. Our tests compile parts of the nucleus for the workstation, and our local web page for
reading the source (`reader/`) follows includes by their path. Nine small files are the smaller cost, and they are the natural
place for the agreement.

**2. Two folders for the nucleus's own parts.** The check of the first page tables could be written
once with `entry_rights()`. The AArch64 version from the pull request checks more: every attribute,
every page, cycles, and tables outside of their place, and eight trials damage a table to prove
that. We keep it. `nucleus/ARCH/` is for what only the nucleus has.

**3. The trap numbers are those of x86-64.** The other way would be numbers of our own, for both.
Then every number in the laptop's log would need a translation while somebody reads Intel's
manual. AArch64 has no trap numbers that could be lost, and its original class stays in `esr`.

**4. One report of a crash.** The pull request had its own lines (`fault: cpu=0 vector=4 pc=…`).
Now `lib/kernel/faults.c` reports on both, and only the names of the registers come from `arch/`.
`tools/where` finds the source lines of either. The price was to adapt the checks and nine chapters.

**5. Waiting is a state, not a register.** The nucleus recognized a waiting program by RAX: as long as
the number of its call was still there, it had no answer (section 2.6). On AArch64 the number is in x8 and the answer in x0, so that
trick fails. `wait_look()` now returns whether the program has its answer. The x86-64 code became
simpler as well.

**6. All translations are forgotten at each change.** AArch64 could keep those of several programs
apart by a number (ASID). It would be faster, and it needs rules for reusing the numbers. A
simulator cannot say what it is worth. Open until an Arm processor measures it.

**7. AArch64 follows.** The laptop is x86-64. No milestone waits for the other processor, but a
change that breaks its build is repaired in the same piece of work.

## 7. The steps, and how to try each

All seven are done. The order is the interesting part, and each step can still be tried.

| Step | You can see | Test |
|---|---|---|
| 1. Merge the branch as it is | x86-64 as before; AArch64 does not link | |
| 2. The nine headers, with x86-64 only behind them | nothing changes | the whole `tests/run.sh` |
| 3. The AArch64 half, start and trials | `tools/aarch64/qemu.sh trial=memory` | `arm_labs` |
| 4. Programs at EL0, with calls and alarm | `demo=trouble`, `demo=turns` | `arm_programs` |
| 5. More processors | `PROCESSORS=4 … demo=thousand` | `arm_many` |
| 6. JavaScript | `demo=js` | `arm_programs` |
| 7. The documents | this guide, `arch/README.md`, both handbooks | links and quoted lines checked |

Step 2 before step 3 was the important choice. A fault in the new headers would otherwise have
looked like a fault of the new processor.

### What it cost

| Lines of source | x86-64 | AArch64 |
|---|---:|---:|
| `arch/ARCH` | 1,089 | 973 |
| `nucleus/ARCH` | 136 | 439 (trials for the timer and two processors are in here) |
| `boot/virt` | | 595 |
| shared in `nucleus/` | 1,851 | the same |

QuickJS, 82,000 lines, compiled for AArch64 without a change. So did `init`, `counter`,
`client` and the JavaScript services. Adding QuickJS to the bundle left the file of the nucleus
the same, byte for byte.

## 8. What is known, and what is not

**Seen**, on 28 December 2026, in QEMU 8.2.2 without KVM on an x86-64 computer:

- Every demonstration of milestone 3, and `js`, with one processor. `trouble`, `turns`, `fates`,
  `thousand` and `replace` with four. After each, all frames were free again.
- 28 machines of the Arm labs, and 32 checks of what was in their memory.
- On x86-64 with KVM: all tests, as before the merge.

One number to keep in mind: a question and its answer between two programs took 343 µs with one
processor, and 1,151 µs with four, which share one lock and one busy computer. Each is the mean of
100,000 questions in one run of `demo=replace`, as the program `client` reports it. This says
something about the simulator and nothing about an Arm processor. The logs are in
`sources/`: `arm-programs.txt`, `arm-labs.txt` and `x86-tests.txt`. Lines were counted with `wc -l`.

**Seen with KVM on a real Arm processor**, later on the same day (a computer with Cortex-X925 and
Cortex-A725 cores, `sources/arm-kvm-n16.txt`): all 28 machines of the labs, and `trouble`, `turns`,
`fates`, `thousand`, `replace` and `js`, each with one and with four processors. The trials with two
kernels and the one with the timer were repeated 340 times in all. A question and its answer took
7.8 µs with one processor and 28.8 µs with four.

It found one mistake that the emulator had hidden. The compiler had made `ldr w10, [x9, #12]!` of
an access to the interrupt controller: load, and change the address as well. For such an instruction
the processor does not tell the hypervisor which register is meant, and KVM answers with an error.
Registers of devices are only used through `arch/aarch64/device.h` now.

**Not seen by anybody:**

- *That the cache instructions are right.* Section 4 calls a missing one the worst mistake. We took
  it out again on this computer, and 75 of 75 starts worked. The processor has a feature with which
  KVM caches all memory of a guest ("Stage-2 Force Write-Back"), so the mistake cannot show there
  either. An older Arm processor under KVM might show it, and a start without a hypervisor will.
- *An Arm machine without a hypervisor*, with its firmware, more than 256 MiB, or interrupts of devices.

**Added later on the same day** (tickets GLIM-ARM-UEFI and GLIM-ARM-DEVICES): the start by UEFI, the
record of a crash that survives a restart, USB, the network and the store.

The full monitor followed in GLIM-ARM-MONITOR. This is what stood in its way: x86-64 has an interrupt that arrives even
if a kernel has switched interrupts off, the non-maskable interrupt (NMI). The Arm processors that
we can assume have none. So holding a kernel that has switched its interrupts off
needs another idea. It is a second kind of interrupt (FIQ), which `interrupts_off()` leaves on.

## 9. What comes next

In the order in which each makes the next one easier:

1. **KVM on an Arm computer.** Done, see section 8.
2. **A network card.** Done in GLIM-ARM-DEVICES, with the USB driver that we had instead of a new
   one for virtio-net. `http` answers, and `tools/glim js` works on both.
3. **Hold and replace** from the monitor. Done in GLIM-ARM-MONITOR.
4. **UEFI on AArch64.** Done in GLIM-ARM-UEFI. `boot/uefi/main.c` serves both, and the crash record
   survives in the firmware's variables.

### Your first change

Let programs ask how many processors there are.

1. Add `CALL_PROCESSORS` at the end of `enum call` in `abi/calls.h`, with a comment.
2. Answer it in `call_from()`. The number is `processor_count` in `process.c`.
3. Add a function to `programs/lib/program.c`, and a line to `show_thousand()` in
   `programs/init.c` that says it.
4. Build both, and start `demo=thousand` on both, with `PROCESSORS=3`.

You will not have opened a file in `arch/`. If you had to, the agreement would be missing
something.

## 10. Where to look

| Question | File |
|---|---|
| What must a processor provide? | `arch/README.md`, `arch/*.h` |
| What happens at the first instruction? | `arch/x86_64/entry.S`, `boot/virt/entry.S` |
| How does a program ask for something? | `abi/calls.h`, `arch/*/call.h`, `nucleus/execution/calls.c` |
| Who runs next? | `processes_run()` and `choose()` in `nucleus/execution/process.c` |
| How is a space built and given back? | `nucleus/memory/space.c` |
| What happens after a mistake of the kernel? | `lib/kernel/faults.c` |
| How are the Arm machines checked? | `tools/aarch64/run.py`, `peer.py`, `walk.py` |
| The labs | `handbook/README.md`, `handbook/aarch64/README.md`, `handbook/aarch64/programs.md` |
| How it went | `reference/01-diary.md` of this ticket |

The processors are described in the "Arm Architecture Reference Manual for A-profile
architecture" and in Intel's "Software Developer's Manual", volume 3A. Comments in the source name
the section or the register.
