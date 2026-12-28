# Lab 3 · When an instruction fails

[Arm handbook](README.md) · [Main lab 3](../03-when-an-instruction-fails.md) · [Previous](02-which-memory-is-free.md) · [Next](04-a-record-that-survives.md)

How can we prove the processor reached the exception handler and came
back to exactly the right instruction? Make a function whose first
instruction raises an exception and whose second one returns.

## What you will see

```text
trial breakpoint: pc=0xffffffff800000ec esr=0xf2000047 ERET=ok
```

## What you need to know

[Main lab 3](../03-when-an-instruction-fails.md) saves registers, names
the failed operation and connects an address to the line that produced
it. On Arm, start with three registers. `ELR_EL1` holds the return address,
`SPSR_EL1` the saved processor state and `ESR_EL1` the syndrome that
describes the exception. A fault address in `FAR_EL1` is meaningful only
for exceptions that supply a valid address.

## Building it

The address in `VBAR_EL1` selects a table of 16 slots, 128 bytes each.
The slots distinguish the origin and kind of exception. A synchronous
exception in EL1 using SP_EL1 enters slot four at offset `0x200`.
In this build the vector base is `0xffffffff80000800`. The high slot is
`0xffffffff80000a00`.

[entry.S](../../arch/aarch64/entry.S) puts `brk #0x47` at `lab_brk`.
The handler checks the class in bits 31 through 26, the low 16 bits and
the saved PC. Only the known site with the expected immediate can
continue. It adds four to `ELR_EL1`. `eret` restores processor state and
resumes at `ret`, which returns to C. The handler uses scratch registers
that this deliberate function call may clobber. An asynchronous handler
would have to preserve an interrupted computation.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test breakpoint
python3 -c 's=0xf2000047; print(hex(s >> 26), hex(s & 65535))'
aarch64-linux-gnu-objdump -d out/arm64/lab.elf | grep -A2 '<lab_brk>:'
```

Check both instructions. The shared dispatcher calls `trial_breakpoint`
only for this boot. It writes a `trap` event with class `0x3c` on return.
The serial line is the evidence we keep for this trial. The hang boot
now starts in a fresh VM and has no breakpoint event.

## Questions

1. Where would the processor go if we left the return address alone?
2. Would adding four also be correct after fixing a missing mapping?

## How we know

The [observed trace](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/nucleus-tcg.txt)
and the ELF agree on the trap address. The handler itself checks the ELR.
See the [Arm Architecture Reference Manual](https://developer.arm.com/documentation/ddi0487/latest/)
for exception entry, BRK and ERET.

## Answers

1. Back to the same breakpoint, repeatedly.
2. Usually the original load or store should be retried. An unconditional
   increment could silently skip a write. The real port needs separate
   handlers for breakpoints, instruction aborts and data aborts.
