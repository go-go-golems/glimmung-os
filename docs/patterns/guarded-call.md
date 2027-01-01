# Guarded call

A kernel calls code that it does not trust. If an instruction of that code fails, the call
returns 0, and the kernel goes on.

We use it in one place: the [monitor](../../monitor/README.md) calls SQLite this way. The
declaration is in `monitor/history/guard.h`:

```c
int guarded(void (*work)(void)); /* 1: it has returned, 0: it has failed */
```

## Problem

The monitor has to answer when everything else has failed. It also contains SQLite, 260,000
lines that we did not write, in the same address space. If one instruction in there writes to
an address that does not exist, the processor calls our trap handler. `trap()` in
`lib/kernel/faults.c` normally takes this as a crash of the kernel: it writes a crash record,
and the kernel is at its end.

For a mistake in our own code that is right. For SQLite it is too much. The history of the
runs is useful, but holding and replacing the nucleus works without it.

SQLite cannot report such a failure with a return value, because it does not notice it. What
it does notice, such as wrong SQL, is an ordinary return value and needs no guard.

## Solution

Before the call, remember where the stack is. If an instruction fails, let the trap handler
change the saved registers, so that the processor goes on at the end of `guarded()` with that
stack, and not at the instruction that failed.

![From the call of SQLite to the instruction that fails, and back to the end of guarded().](../../ttmp/2026/12/28/GLIM-MONITOR--watch-and-restart-the-nucleus-from-another-computer/design-doc/pictures/guard.svg)

1. `guarded()` pushes the registers that a C function has to preserve, writes the stack
   pointer to `guard_stack`, and calls the work.
2. An instruction fails. The processor and `arch/x86_64/traps.S` save all registers as a
   `struct trap` and call `trap()`.
3. `trap()` asks `fault_catcher` before it writes a crash record. In the monitor this is
   `guard_catches()`. If `guard_stack` is 0, nobody is guarded, and it is a crash as always.
4. Otherwise `guard_catches()` changes the saved registers and returns 1.
5. `trap()` returns. The processor loads the changed registers and is at `guard_failed`, the
   second entrance to the end of `guarded()`. The result is 0, the registers from step 1 come
   back from the stack, and the caller sees a function that has returned.

This is all of the C code:

```c
int guard_catches(struct trap *t) {
    if (!guard_stack || t->vector == TRAP_MACHINE_CHECK) return 0;
    trap_goes_to(t, (u64)guard_failed, guard_stack);
    return 1;
}
```

Why is the stack pointer enough? The unfinished functions of SQLite exist only as data on the
stack, below the place that we remembered. With the old stack pointer that part is free again.
The registers that the caller still needs were put on the stack before the call. All others
may be lost in any call of a C function, and the compiler knows that.

## Parts

| Part | Where | What it does |
|---|---|---|
| `guarded()`, `guard_failed` | `monitor/x86_64/guard.S`, `monitor/aarch64/guard.S` | the call, and the two ways to its end |
| `guard_stack` | `monitor/history/guard.c` | the remembered stack pointer. 0: nobody is guarded |
| `guard_catches()` | `monitor/history/guard.c` | decides whether a fault is caught |
| `fault_catcher` | `lib/kernel/faults.h` | the place where a kernel can enter such a function. The nucleus leaves it empty |
| `trap_goes_to()` | `arch/x86_64/traps.h`, `arch/aarch64/traps.h` | changes the saved registers |
| `history_with()`, `begin_afresh()` | `monitor/history/history.c` | the only user, and what it does after a failure |

Only two parts depend on the processor:

| | x86-64 | AArch64 |
|---|---|---|
| Registers that `guarded()` saves | rbp, rbx, r12 to r15 | x19 to x30, d8 to d15 |
| What `trap_goes_to()` sets | rip, rsp, flags | pc, sp, pstate |

## Example

`select fail()` calls a function that writes to address 0. It is there for trying this out.
The nucleus has been started twice, so there are two runs in the history:

```text
$ tools/glim sql "select run, why, settings from runs"
run  why       settings
1    replaced  monitor=on trial=tidy
2              trial=leak monitor=on
$ tools/glim sql "select fail()"
glim: there is no history, or this question has destroyed it
$ tools/glim state
nucleus: build 2ee3399ce9641758, start 2 of boot 1: running
processor 1 of the nucleus: running
$ tools/glim sql "select run, why, settings from runs"
run  why  settings
2         trial=leak monitor=on
$ tools/glim sql "select count(*) as n from events"
n
203
```

The monitor still answers, and the nucleus has noticed nothing. Run 1 is lost. Run 2 is there
again with 203 events, because they were still in the nucleus's ring. The log of the monitor
has one line about it:

```text
monitor: the database has failed. The history begins again.
```

## After a failure

Coming back is the smaller half. The work was stopped between two arbitrary instructions, so
**nothing that it was able to change can be trusted**. The caller has to have an answer for
each of these:

- **The memory of the work.** Do not repair it, and do not ask the work to clean up, because
  that would read the same damaged data. `open_database()` gives SQLite its block of memory
  again as if it were new.
- **Our own variables that the work changes.** `ask()` in `monitor/history/sql.c` sets
  `foreign` to 1 while a question from outside runs, and to 0 at its end. After a failure it
  does not get there. So `sql_start()` sets it to 0 for each new database. Otherwise our own
  statements would be refused like those of a stranger.
- **What is worth restoring, and from where.** `begin_afresh()` enters the present run again
  and reads the events once more from the ring. Rows on the card are found when the card is
  opened again.
- **A second failure.** The repair calls the same code, so it is guarded as well. If it fails,
  the history stays off and says why.

## Rules

- **One guard at a time.** There is one `guard_stack`. A `guarded()` inside of another one
  would set it to 0 at its end, and the outer call would go on without a guard.
- **One processor, and no threads.** The monitor has one loop on one processor. With several,
  each needs a `guard_stack` of its own.
- **No locks.** Work that is stopped while it holds a lock never gives it back.
- **Interrupts are off afterwards**, because `trap_goes_to()` sets the flags like that. The
  monitor uses none. A kernel that does has to switch them on again.
- **One way in.** Every call into SQLite goes through `history_with()`. A single direct call
  would be without a guard, and nobody would see that in the code.

## What it does not catch

- **A wrong write to an address that exists.** The work uses the same address space as its
  caller. It can damage the caller, and nobody notices at that moment.
- **An endless loop**, because no instruction fails. Questions have a limit of two seconds,
  which SQLite itself asks about (`too_long()`).
- **A machine check.** It reports broken hardware, and going on would be wrong.
  `guard_catches()` refuses it.

So this keeps a kernel running after a failure. It is not a protection against code that wants
to do harm.

## When to use it

Use it if all of these are true: the code has to run inside of a kernel, the kernel is still
useful without it, and everything that it has changed can be thrown away.

If the code can be a program of its own, make it one. A program has its own address space, so
its wrong writes cannot reach others, and ending it gives all of its memory back. The nucleus
does this with `store`, which uses SQLite as well. The monitor has no programs, so the guarded
call is what is left.

Do not use it for our own code. There a fault is a mistake that we want to see, with a crash
record.

## Comparable methods

| Method | What is the same | What is different |
|---|---|---|
| `setjmp` and `longjmp` in C | return to an earlier place, with the registers and the stack of that time | the program itself calls `longjmp`. Here the trap handler does it for code that knows nothing about it |
| [Exception tables in Linux](https://docs.kernel.org/arch/x86/exception-tables.html) | the fault handler changes the saved address, and the kernel goes on elsewhere | a table has an entry for each instruction that may fail. That fits a few known accesses to a program's memory, but not a whole library |
| [`__try` and `__except`](https://learn.microsoft.com/en-us/cpp/cpp/try-except-statement) in Microsoft's C | a section of code is guarded, and functions that it calls are as well | the compiler supports it, sections may lie inside of each other, and each decides which faults it takes |

We say "guarded call" and not "guarded execution". What is guarded is one call, with a
beginning and an end.

## How we know

- **Run on x86-64.** The example is from QEMU on 1 January 2027. `tests/run.sh sql` contains
  `select fail()` and checks that the monitor answers afterwards and has the events again.
- **Run on AArch64**, on the same day, in the simulated processor: `tests/run.sh arm_sql` is the
  same test. All tests `arm_*` have run on a real Arm processor on 28 December 2026.
- **Read in our code, and not tried:** the rules about a guard inside of another one and about
  interrupts. Also that a full stack is caught: `trap()` runs on another stack then.
- **It has not run on the laptop.**

## Read on

- [A history of every run, in SQLite](../../ttmp/2026/12/28/GLIM-MONITOR--watch-and-restart-the-nucleus-from-another-computer/design-doc/03-a-history-of-every-run-in-sqlite.md):
  the design in which this was first needed
- [Exceptions](../../handbook/03-exceptions.md): how the processor finds the trap handler, and
  what is on the stack then
