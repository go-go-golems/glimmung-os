# Lab 4: Crash record across a restart

Lab 3 ends with a good report on the serial port. The laptop has no serial
port. When the nucleus crashes there, nobody sees the report, and after the
restart it is gone.

In this lab, you will learn:

- which places keep data across a restart, and why we use a variable of the firmware
- how to call the firmware while the kernel is running
- what belongs in a crash record, and how to recognize a damaged one
- how the loader shows the record at the next start
- how to keep a kernel that always crashes from restarting forever

## Expected output

```text
$ tools/qemu.sh trial=null
loader: Glimmung OS
loader: nucleus.elf, 25120 bytes, goes to 1c1c8000 and starts at ffffffff80000000
nucleus: build 1eb6ba4037925828
nucleus: boot 1, 1 processors, 37 ms after the loader began
nucleus: page fault at ffffffff80002bb6: writing to 10, where nothing is mapped
nucleus: the record is stored, and the machine restarts

loader: Glimmung OS
loader: the run before this one crashed
loader: build 1eb6ba4037925828, boot 1, 38 ms after it began, crash 1 in a row
loader: page fault at ffffffff80002bb6: writing to 10, where nothing is mapped
loader: called from ffffffff80002ac5 ffffffff8000296e ffffffff80000008
loader: the end of its log was
  | nucleus: build 1eb6ba4037925828
  | nucleus: boot 1, 1 processors, 37 ms after the loader began
  | nucleus: 120700 of 126816 frames are free, 471 MiB
```

Lines with registers are left out here. Everything after the empty line comes
from a machine that has restarted in between.

## Background

### Where to store the record

| Place | Why not |
|---|---|
| Memory | Its contents are not kept reliably over a restart, and the firmware uses it before we do. |
| The memory card | Writing to it needs a driver for the USB controller, one for the card reader and one for the file system. We have none of them, and the crash may have happened in one of them. |
| The network | The same, and somebody has to listen. |
| **The firmware's settings** | They are kept in a chip on the main board, and the firmware already has the code to write there. |

A UEFI firmware stores its settings as named **variables**, for example the
order in which it tries the disks. A program can add its own. The function for
this, `SetVariable`
([UEFI, section 8.2.3](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html#setvariable)),
belongs to the few that stay available after the loader has
left the firmware. In lab 2 you marked the memory of these functions as taken.
This is the reason.

### UEFI runtime services

The firmware's code expects the machine as it was when the firmware was in
charge. The UEFI specification lists what a kernel has to restore before a
call. Compare it with what our kernel has done:

| The firmware needs | What we have | So |
|---|---|---|
| its code and data at their physical addresses | nothing at low addresses | change to `firmware_tables` |
| the SSE registers enabled, with a certain setting | not enabled, the nucleus never uses them | enable them, set two control words |
| interrupts on or off | off | nothing to do |
| at least 4 KiB of stack, aligned to 16 bytes | perhaps a full stack | change to another stack |
| Microsoft's calling convention | the usual one of Unix | tell the compiler: `ms_abi` |

The first line answers why lab 1 built two sets of page tables. The fourth is
easy to miss. The most interesting crash to report may be a full stack. A
kernel that then calls the firmware on the same stack crashes again, inside the
firmware, and stores nothing.

### Record contents

A firmware has room for some dozens of kilobytes, shared with its own settings,
and every write wears out the flash chip a little. So the record has a fixed
size of 504 bytes:

```text
magic, version, checksum
the build ID (20 bytes)        how many crashes in a row
the number of this start       milliseconds since the loader began
all registers (176 bytes)      the address that could not be translated
eight callers
the last 199 characters of the log
```

It has no text about the fault. The loader has the same function
`crash_text()` as the nucleus and makes the sentences from the numbers.

The build ID is the most important field. An address like `ffffffff80002bb6` is
only meaningful for one particular build. `tools/build.sh` keeps the symbols of
every build under its number in `out/symbols/`, and `tools/where` picks the
right one, even if you have rebuilt the kernel five times since the crash.

### Processing the record at boot

The loader does three things with the record, and their order matters:

1. print it,
2. append it to `crashes.txt` on the card,
3. erase it from the firmware.

If the power fails between two of these steps, the record is reported twice.
With another order it could be lost.

```mermaid The way of a record from the crash to the card. Memory is lost at the restart, the firmware's variables are not.
sequenceDiagram
    participant N as Nucleus
    participant F as Firmware
    participant L as Loader
    participant C as Card
    Note over N: trap 14
    Note over N: fill in the record, print it
    Note over N: change to another stack,<br/>and to the firmware's page tables
    N->>F: SetVariable: GlimmungCrash, 504 bytes
    N->>F: ResetSystem
    Note over N,F: the machine restarts
    F->>L: efi_main()
    L->>F: is there a GlimmungCrash?
    F-->>L: 504 bytes
    Note over L: 1. print it
    L->>C: 2. append it to crashes.txt
    L->>F: 3. erase the variable
    L->>N: start, with the number of crashes
```

### Repeated crashes

Suppose that the kernel crashes in its first second, always. Then the machine
starts, crashes, writes a record, restarts, crashes, and so on, and each round
writes to the flash chip. If a round takes 15 seconds, a weekend has more than
10,000 of them. Flash chips are commonly specified for about 100,000 writes.

So the record counts. The loader passes the number of crashes to the nucleus,
and a nucleus that crashes writes that number plus one. If the loader finds a
record with *crash 3 in a row*, it starts nothing. It has erased the record by
then, so switching the machine off and on again gives it three new attempts.

## Implementation

**Given** by `tools/lab 4 FOLDER`: the headers and the tests. Read
`boot/crash.h` first. It has the layout of the record, the names of the two
variables and the owner's number that belongs to them.

**You write** `boot/crash.c`, the second half of `nucleus/faults.c`,
`processor_for_firmware()` and `processor_reset()` in
`arch/x86_64/processor.c`, and three functions in `boot/uefi/main.c`:
`append_file()`, `count_boots()` and `report_crash()`.

### Step 1: Record format

`boot/crash.h` has the structure, and `boot/crash.c` the checksum and the text.
Both the loader and the nucleus compile it. Let the compiler check the size:

```c
_Static_assert(sizeof(struct crash) <= 512, "the record stays small");
```

The checksum is `crc32()` from `lib/base/base.c` over all 504 bytes, with 0 in
the checksum's own place.

Why a checksum? The power can fail while the firmware is writing. `tests/crash.c`
changes each of the 4,032 bits of a record, one after the other, and each
change has to be noticed.

### Step 2: Store the record

Extend `trap()`. When it runs, something in the kernel is broken, and it does
not know what. So it should depend on as little as possible. The record, the
text and the second stack are static variables that exist from the beginning. It
requests no memory, and it walks through no list that somebody else maintains.

```text
if trap() has been here before: restart at once
fill in the record: registers, callers, the end of the log, checksum
print it
change to the other stack
change to the page tables and settings for the firmware
SetVariable("GlimmungCrash", record)
ResetSystem()
```

`ResetSystem` is in
[section 8.5.1](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html#reset-system).
The settings for the firmware, from the table above, are:

| What | Value |
|---|---|
| page tables | `firmware_tables` from the boot record, into CR3 |
| CR4 | as before, and bits 9 and 10: the SSE registers may be used |
| the old floating-point unit | `fninit`, then `fldcw` with `037f` |
| SSE | `ldmxcsr` with `1f80` |

`boot/uefi/efi.h` has the firmware's two functions with their arguments, and
`firmware_services` in the boot record is the address of the structure that
contains them. The variable needs all three `VARIABLE_` flags: keep it without
power, and allow access before and after the loader has left. The kind of
restart is `RESET_COLD`.

If `SetVariable` returns something else than 0, write that to the log and
restart anyway. The report is on the serial port, if there is one.

What if the firmware does not restart the machine? `processor_reset()` does it
without help: it tells the processor that the table of trap functions is empty
and causes a trap. You know from lab 1 what happens then.

### Step 3: Report the record

`count_boots()` keeps the number of starts in a second variable. It gives each
run a name that a person can say: *the crash in boot 17*.

`report_crash()` reads the variable before anything else is loaded. It checks
size, version and checksum. A damaged record is reported as damaged and erased
as well, or it would be reported forever. A variable is erased by setting it
with a size of 0. If the card cannot be written, the report on the screen has to
be enough.

This is how the numbers travel when a kernel crashes at every start:

| Boot | The loader finds | It tells the nucleus | The nucleus crashes and stores |
|---|---|---|---|
| 1 | nothing | `crashes_in_a_row` = 0 | 1 in a row |
| 2 | 1 in a row, erases it | 1 | 2 in a row |
| 3 | 2 in a row, erases it | 2 | 3 in a row |
| 4 | 3 in a row, erases it | nothing: it stops here | |
| 5 | nothing | 0 | 1 in a row |

### Step 4: Skip the trial after a crash

`glimmung.cfg` still says `trial=null` after the restart. The nucleus skips the
trial if `crashes_in_a_row` is not 0. For testing the limit of three there is a
second setting, `repeat=yes`, which makes it run the trial anyway.

## Experiments

**1. A full stack.** Run `tools/qemu.sh trial=stack`. Then remove the change to
the other stack in `trap()`: call `store_and_restart()` directly, and delete the
variable `stack`, or the compiler complains. Do you expect a difference? Find out on which stack the report was running already. (Look at
`.own_stack` in lab 3.)

**2. Three in a row.** Run `tools/qemu.sh trial=null repeat=yes`, then run
`tools/qemu.sh` without settings. What does the loader say each time?

**3. An old build.** Let the nucleus crash with `trial=null`. Copy
`out/run/main/crashes.txt` somewhere. Now add ten lines at the top of
`nucleus/trials.c`, build again, and run `tools/where YOUR-COPY`. Is the line
number right?

## Questions

1. Which crashes leave no record at all? Name two.
2. Why does the *loader* print the record? The nucleus could do it at its next
   start.
3. In experiment 1, is the change of the stack needed at all? Think of a page
   fault in a function that has used 63 of the stack's 64 KiB.
4. A test that ended just before the restart made the *next* run of the same
   test fail. What had it left behind, and where?

## Sources

- The log is from a run on 28 December 2026 in QEMU, whose simulated flash chip
  is the file `out/run/NAME/variables.fd`.
- `tests/run.sh null stack repeat record card` covers this lab. `card` does the
  same with a complete card in a simulated USB reader.
- The conditions for calling the firmware are from UEFI 2.10,
  [section 2.3.4](https://uefi.org/specs/UEFI/2.10/02_Overview.html#x64-platforms),
  `SetVariable` from
  [8.2.3](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html#setvariable)
  and `ResetSystem` from
  [8.5.1](https://uefi.org/specs/UEFI/2.10/08_Services_Runtime_Services.html#reset-system).
- That the laptop's firmware keeps such variables over a restart is known from
  devloop, which stored 295 lines of log this way.
- **A guess:** the 15 seconds and the 100,000 writes. The second is a usual
  figure for such chips. We have not looked up the laptop's.
- **Not yet known:** this code on the laptop.

## Answers

**Experiment 1.** There is no difference with this trial. A full stack causes
a double fault, and that already runs on a stack of its own.

**Experiment 2.** The first run ends with `loader: it crashed too often in a
row. Nothing is started.` after three crashes. The second one starts normally,
because the loader had erased the record.

**Experiment 3.** Yes. The address is looked up in the symbols of the build
that crashed. The line number is that of the old file, before your ten lines.

1. A machine that hangs without a trap, for example in an endless loop. A
   third failure in a row, as in lab 1. Also a fault in the firmware's own
   function while it stores the record. Lab 6 is about the first of these.
2. The crash may happen so early that the next nucleus does not get as far as
   printing anything. The loader has not changed, and it has just worked.
3. Yes. That page fault is delivered on the ordinary stack, and 1 KiB is left.
   The firmware needs 4.
4. The crash record in the simulated flash chip. The next run found it, skipped
   its trial and waited for a crash that never came. Since then every test
   begins with new variables.
