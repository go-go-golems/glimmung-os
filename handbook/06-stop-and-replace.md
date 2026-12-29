# Lab 6: Monitor: stop, inspect and replace the nucleus

A crash is the friendly kind of failure: the processor itself says that
something is wrong. A kernel that waits forever for something that never comes
does nothing wrong. No trap occurs, no report is written.

In this lab, you will learn:

- how to interrupt a processor that has switched interrupts off
- how the monitor and the nucleus agree that a processor is held
- how to find out in which function a held processor stands, and who called it
- when a processor must not be interrupted
- how to replace a kernel without restarting the machine

## Expected output

```text
$ UNTIL="end of look" tools/qemu.sh monitor=on trial=hang look_after=100
...
monitor: processor 1 of the nucleus stands at ffffffff80003410 (trial_hang + 16)
monitor: processor 1 of the nucleus was called from ffffffff800031d4 (trial_start + 276) ffffffff8000307d (kernel_main + 333) ffffffff80000008 (start + 8)
monitor: 2 of its processors have not been started
monitor: it was held after 9 us, 0 processors did not answer
```

And with `look_after=1 restarts=100` a hundred kernels one after the other,
about 4 ms each. A restart of the machine takes 0.8 seconds in the simulator.

## Background

### Non-maskable interrupt (NMI)

The trial does this:

```c
static volatile u32 answer;
__asm__ volatile("cli");
while (!answer) {}
```

`cli` tells the processor to ignore interrupts. A kernel does this for short
moments, to change something that an interrupt handler also uses. If it forgets
to switch them on again, or waits in between, no ordinary interrupt helps.

There is one kind that `cli` does not hold back, the **non-maskable interrupt**,
NMI ([Intel manual, volume 3A, section 7.7](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3356)).
It arrives as trap number 2 and can come between any two instructions. You
gave it a stack of its own in lab 3, because it can also come at a moment in
which the stack pointer is invalid.

### Stop protocol

The monitor and the nucleus's processors have to come to an agreement, using
nothing but memory. `the_stop` in the nucleus has a word `wanted`, and for each
processor a state and room for its registers:

```mermaid How the monitor holds a processor and lets it go.
sequenceDiagram
    participant M as Monitor
    participant W as the_stop, in memory
    participant X as Processor of the nucleus
    Note over X: hangs in a loop,<br/>ignores interrupts
    M->>W: wanted = 1
    M->>X: NMI
    Note over X: trap 2, on a stack of its own
    X->>W: write the registers
    X->>W: state = STOPPED
    W-->>M: state is STOPPED
    W-->>M: read the registers
    Note over X: waits until wanted is 0
    M->>W: wanted = 0
    X->>W: state = RUNNING
    Note over X: returns to the interrupted instruction
```

The order on each side matters. If the processor wrote its state first, the
monitor could read registers that are not there yet. `__ATOMIC_RELEASE` tells
the compiler and the processor: everything before this write has to be visible
before it. `__ATOMIC_ACQUIRE` is the counterpart for the reader.

After 10 ms the monitor stops waiting and says that the processor does not
answer. We tried this with a nucleus whose entry for the NMI leads into an
endless loop. If the nucleus has emptied its whole table of traps, the NMI finds
no handler at all, and the next section says what happens then: the machine
restarts, and the monitor is lost with it. A new nucleus can be sent in both
cases. In the second one, send it without `freeze` before.

### Processors that must not be interrupted

An NMI needs a handler. A processor that the nucleus has not started yet still
waits in the firmware's loop, and the firmware is gone. Nobody knows whether its
table of traps still exists. An NMI there could end in a triple fault, and that
restarts the machine, with the monitor in it.

So a third state exists: `NOT_OURS`. It has the value 0, which is what fresh
memory contains. A processor changes its own state to `RUNNING` when its table
is ready. The monitor interrupts nobody else.

### Replacing a kernel

A kernel cannot be asked to leave if it hangs. INIT from lab 5 works in every
state. But consider the order. Our first version did this:

```text
load the new nucleus into the room of the old one
INIT and start for processor 1
```

The machine restarted at the first attempt. Between the two lines, processor 1
was still running, and its instructions were being overwritten while it executed
them. Shortly afterwards its page tables were zeros.

In a picture, with time going down:

```mermaid The wrong order. The processor executes memory that is being overwritten.
sequenceDiagram
    participant M as Monitor
    participant R as Memory of the nucleus
    participant X as Processor 1
    X->>R: executes the old nucleus
    M->>R: load the new nucleus here
    X->>R: executes half old, half new bytes
    Note over X: page tables are zeros: triple fault
    Note over M,X: the whole machine restarts
```

The right order is:

```text
for each processor of the nucleus: INIT, and lead it into a loop of ours
load the new nucleus
INIT and start for its first processor
```

Why lead them into a loop, when INIT has already stopped them? A processor that
waits for a start message hears nothing else. The firmware of some laptops
sometimes interrupts all processors together, behind the operating system's
back, and waits until each of them has answered. Linux had left processors in
this state for a while, and certain laptops hung when they were switched off.
Our loop is `cli; hlt`, and a processor in `hlt` still answers.

## Implementation

**Given** by `tools/lab 6 FOLDER`: the headers and the tests.

**You write** `lib/kernel/stop.c`, the second half of `monitor/nucleus.c`,
`processor_park()`, and new settings in `monitor/main.c`. `trap()` and
`kernel_start()` get a few lines each.

### Step 1: Stop

In `trap()`, before anything else: if this is trap 2 and `the_stop.wanted` is
set, call `stop_wait(t)` and return. An NMI that nobody has asked for is still a
fault. It may mean that the hardware is broken.

`stop_ready()` belongs at the end of `kernel_start()` in `lib/kernel/start.c`,
the function that both kernels call first. It looks up this processor's place in
the boot record and sets its state to `RUNNING`. Before that line there is no
table of traps.

On the other side are two functions in `monitor/nucleus.c`. `nucleus_freeze()`
sets `wanted`, sends the interrupts and waits until each processor has answered
or 10 ms are over. `nucleus_continue()` sets `wanted` back to 0 and waits until
no processor is `STOPPED` any more. Without this second wait, the next freeze
could take an old answer for a new one.

### Step 2: Inspect

The monitor finds `the_stop` through its symbol. The registers contain RIP and
RBP. RIP becomes a name with `symbol_at()`: the last function that begins at or
before the address and is long enough to reach it. For the callers follow the
chain of saved RBP values as in lab 3, but read each step with `look()`. A
damaged chain ends the list and does no harm to the monitor.

### Step 3: Replace

`processor_park()` is `processor_launch()` with another destination: a loop in
the monitor's code, `cli`, `hlt`, and a jump back to the `cli`. It uses no
stack, so any value will do for it. Give it the *monitor's* `firmware_tables`,
because the nucleus's are about to disappear. It returns when the processor has
left the start page, and from then on it executes nothing of the nucleus.

If a nucleus has been started before, `nucleus_start()` first parks every
processor in that nucleus's boot record, one after the other. The monitor's own
processor is not in that list. Only then may it write to the nucleus's memory.

### Step 4: Commands in glimmung.cfg

There is no network yet, so `glimmung.cfg` gives the orders: `look_after=100`
looks once, 100 ms after each start of a nucleus. `restarts=100` replaces it so
many times, each time after that look. Without a value nothing happens. Lab 8
replaces these settings by requests from another computer.

## Experiments

**1. The wrong order.** Remove the loop that parks the processors from
`nucleus_start()`. Run `UNTIL="the last one" tools/qemu.sh monitor=on trial=hang
look_after=1 restarts=3`. How many starts do you see?

**2. A healthy nucleus.** Look at a nucleus without a trial: `monitor=on
look_after=100`. Where does it stand, and is that right? What does this tell you
about looking at a system that works?

**3. Forgetting `volatile`.** Remove it from `answer` in `trial_hang` and run
`tools/where` on the log. Then look at the function with `llvm-objdump -d
out/nucleus.elf`. What has the compiler concluded?

## Questions

1. The monitor counts a processor as held when it reads `STOPPED`. Could it be
   held by the *previous* request?
2. Why does the monitor read the callers, and not the nucleus's handler, which
   has the same function already?
3. After a restart every nucleus reported the same number of free frames. Why is
   that a good sign, and what would a falling number mean?
4. The room of the nucleus is written anew, but the frames that the old nucleus
   had handed out keep their contents. Is that a problem?

## Sources

- All numbers are from runs in QEMU 8.2.2 with KVM on 28 December 2026. In 101
  looks the nucleus was held after 3 to 8 microseconds.
- `tests/run.sh hang restart`. The second one replaces a hung nucleus 100 times
  and compares the number of free frames of every start.
- NMI and its stack: Intel manual, volume 3A, sections
  [7.7](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3356)
  and
  [7.14.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3373).
- The story about INIT and laptops is from devloop, `kernel/smp.c`, above
  `smp_stop_aps`. It names the Linux commit fbe1bf1e5ff1.
- **Not yet known:** on the laptop a processor may need longer to answer, for
  example when the firmware has interrupted it.
- **Not yet tried:** more than one running processor. The nucleus starts its
  others in a later lab.

## Answers

**Experiment 1.** One start, and then the machine restarts without a crash
record. `tools/qemu.sh` says so.

**Experiment 2.** In `stop_here`, which the compiler has put into `kernel_main`.
It has finished its work and sleeps. A healthy system mostly waits as well, so
one look does not tell you whether something hangs. Two looks and a log that
does not grow say more.

**Experiment 3.** `near nucleus/trials.c:75`, one line too early. Nobody ever
writes to `answer`, so the compiler has replaced the whole loop by an
instruction that jumps to itself. It belongs to no line. The report was right,
and the program was not the one that we had written.

1. No. `nucleus_continue()` waits until all processors have left the state
   `STOPPED`.
2. The nucleus's memory may be damaged. A fault in its handler, during an NMI,
   would be hard to survive. `look()` cannot fault.
3. Each nucleus calculates the number from the boot record. The same number
   means that the monitor described the same machine each time. A falling number
   would mean that each round leaves something behind.
4. No. A frame's contents are not defined when it is handed out, as lab 2 says.
   At a real start they are random, too.
