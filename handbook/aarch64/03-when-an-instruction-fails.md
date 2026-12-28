# Lab 3 · When an instruction fails

[Arm handbook](README.md) · [Main lab 3](../03-when-an-instruction-fails.md) · [Previous](02-which-memory-is-free.md) · [Next](04-a-record-that-survives.md)

Where do you save a processor's registers if its stack just failed?
We will put the stack pointer inside the guard page, attempt one store,
then find the instruction and both stack pointers from Linux.

## What you will see

```text
nucleus: page fault at ffffffff8000382c: writing to ffffffffbffefff0, where nothing is mapped: the stack is full
nucleus: called from ffffffff800034e0 ffffffff80000150
nucleus: x0  ffffffffbffefff0 x1  ffffffff80003824 x2  0000000000000000 x3  0000000000000020
...
nucleus: x28 0000000000000000 x29 ffffffffbffffee0 x30 ffffffff8000357c sp  ffffffffbffefff0
nucleus: pstate 800002c5 esr 96000047
nucleus: the record stays in memory, and I stop
```

This is the report of the F12, written by the same
[faults.c](../../lib/kernel/faults.c). Only the registers differ. `trial_null`
and the others are single instructions in assembly. They save no caller of
their own, so `trial_start` is missing in the second line. Its address is in x30.

In this capture QEMU later found SP at `0xffffffff80014cb0`. Both values
are correct. The first belongs to the failed store, the second to the
code that reported it.

## What you need to know

Read [main lab 3](../03-when-an-instruction-fails.md) for the reason to
keep the failed instruction and a matching build. On Arm a vector is a
short sequence of instructions. The processor selects a slot according
to the origin and kind of exception. This kernel runs at EL1 with its
own stack pointer, a mode called EL1h. Synchronous faults use slot 4.
Ordinary interrupts use slot 5. The table has 16 slots of 128 bytes.
Slots 8 and 9 are for a program that was interrupted. They save its
registers somewhere else, see [Programs on Arm](programs.md).

For a synchronous fault the saved PC is in `ELR_EL1` and the previous
processor state is in `SPSR_EL1`. The top six bits of the low 32 bits
of `ESR_EL1` classify it. Here `(0x96000047 >> 26) & 63` gives `0x25`,
a data abort at the current level. Bit 6 says write. The low six bits
give 7, a missing final translation. The fault address in `FAR_EL1`
is valid here. Its value equals the interrupted SP.

## Building it

1. [The high entry](../../boot/virt/entry.S) sets `VBAR_EL1` to
   `vectors` and puts the top of a private 16 KiB exception stack in
   `TPIDR_EL1`. Each CPU gets its own stack.
2. [The vector](../../arch/aarch64/traps.S) saves x0 in `TPIDRRO_EL0`,
   borrows x0 to find that stack and saves the old SP before switching.
   Its first memory writes already use the new stack. It clears the
   stack-top register, so a second fault during the report cannot overwrite
   the first frame. That one gets a last small stack, writes one line and stops.
   A third one stops at once.
3. [The C handler](../../arch/aarch64/traps.c) keeps one
   [320-byte snapshot](../../arch/aarch64/traps.h) per CPU. The first
   31 words hold x0 through x30. The next seven hold SP, PC, PSTATE, ESR, FAR,
   the slot of the vector table and the processor. Then comes the number of the
   trap, which `number_of` has made of slot and class. It uses the numbers of
   x86-64: 14 is a page fault on both. These are 64-bit words.
   Only interpret FAR for an applicable abort with a valid address.
4. For a `brk #0x47`, advance the saved PC by four. A `brk` with another
   number comes from the compiler, where it believes that nobody ever arrives,
   and counts as an invalid instruction. Restore registers and return with `eret`. The caller checks
   x0, x12 and the condition flags. IRQs return to the saved PC
   unchanged. The other synchronous trials record an event and stop.

| Trial | Observed ESR | What to check |
|---|---|---|
| `breakpoint` | `0xf2000047` | Returned from `lab_brk` at `0xffffffff800037d4` |
| `otherbrk` | `0xf2000001` | Stopped: the number is that of the compiler |
| `null` | `0x96000044` | Store to `0x10` with low translations off |
| `constant` | `0x9600004f` | Write denied on the read-only page |
| `data` | `0x8600000f` | Instruction fetch denied at the data address |
| `stack` | `0x96000047` | SP and fault address in the guard page |
| `undefined` | `0x02000000` | An explicit undefined instruction |

## Try it

Use the full capture from [the setup](README.md#how-to-work-through-a-lab).
The command obtains the PC from your own build.

```sh
python3 tools/aarch64/run.py --accel tcg --test breakpoint
python3 tools/aarch64/run.py --accel tcg --test otherbrk
tools/where out/session/stack/serial.log | grep -A1 'page fault'
grep ' SP=' out/session/stack/regs.txt
```

For this build the lookup gives `nucleus/aarch64/trials.S:60`, the store
through SP. The faulting address in the `data` trial belongs to data.
Look up `fault_data` in the ELF symbol table for that case.

Repeat with `--test watch-stack`. The second kernel reads CPU 0's
320-byte saved frame. Compare `trap.bin` with `monitor-trap.bin`
in that capture. The [neighbour trial](05-two-kernels.md) gives a
different syndrome, `0x96000046`. The low six bits are 6 instead of
7 because a 2 MiB block is missing one level earlier in the walk.

```sh
cmp out/session/watch-stack/{trap.bin,monitor-trap.bin}
```

## Questions

1. Why must a breakpoint with another number stop the kernel?
2. Would this frame be sufficient after allowing floating-point code?

## How we know

The [observer](../../tools/aarch64/frames.py) reads `trap.bin` after
stopping the VM. It checks the saved PC, vector, CPU, exception class,
stack and relevant address and access bits. A separate register read
places the paused CPU on its exception stack. In the [offline tests](../../tools/aarch64/test.py)
altering the write bit, address, vector or old SP breaks the check.
See the [captured trials](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt).

## Answers

1. The compiler writes `brk #1` where a function may not end. Going on after it
   would run whatever lies behind that function.
2. Not for a kernel that calculates with fractions. Ours is compiled with
   `-mgeneral-regs-only`, so there is nothing to save. A program may use them.
   The nucleus saves its registers when another program gets the processor.
