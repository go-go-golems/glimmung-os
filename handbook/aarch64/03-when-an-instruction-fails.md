# Lab 3 · When an instruction fails

[Arm handbook](README.md) · [Main lab 3](../03-when-an-instruction-fails.md) · [Previous](02-which-memory-is-free.md) · [Next](04-a-record-that-survives.md)

Where do you save a processor's registers if its stack just failed?
We will put the stack pointer inside the guard page, attempt one store,
then find the instruction and both stack pointers from Linux.

## What you will see

```text
fault: cpu=0 vector=4 pc=0xffffffff80002ad4 sp=0xffffffffbffefff0 esr=0x96000047
fault address: 0xffffffffbffefff0
fault: stopped
```

In this capture QEMU later found SP at `0xffffffff8000fe90`. Both values
are correct. The first belongs to the failed store, the second to the
code that reported it.

## What you need to know

Read [main lab 3](../03-when-an-instruction-fails.md) for the reason to
keep the failed instruction and a matching build. On Arm a vector is a
short sequence of instructions. The processor selects a slot according
to the origin and kind of exception. This kernel runs at EL1 with its
own stack pointer, a mode called EL1h. Synchronous faults use slot 4.
Ordinary interrupts use slot 5. The table has 16 slots of 128 bytes.

For a synchronous fault the saved PC is in `ELR_EL1` and the previous
processor state is in `SPSR_EL1`. The top six bits of the low 32 bits
of `ESR_EL1` classify it. Here `(0x96000047 >> 26) & 63` gives `0x25`,
a data abort at the current level. Bit 6 says write. The low six bits
give 7, a missing final translation. The fault address in `FAR_EL1`
is valid here. Its value equals the interrupted SP.

## Building it

1. [The high entry](../../arch/aarch64/entry.S) sets `VBAR_EL1` to
   `vectors` and puts the top of a private 16 KiB exception stack in
   `TPIDR_EL1`. Each CPU gets its own stack.
2. [The vector](../../arch/aarch64/traps.S) saves x0 in `TPIDRRO_EL0`,
   borrows x0 to find that stack and saves the old SP before switching.
   Its first memory writes already use the new stack. It clears the
   stack-top register so a nested fault parks instead of overwriting
   the first frame. Early faults before this setup also park.
3. [The C handler](../../arch/aarch64/traps.c) keeps one
   [304-byte snapshot](../../arch/aarch64/traps.h) per CPU. The first
   31 words hold x0 through x30. The remaining seven hold SP, PC,
   PSTATE, ESR, FAR, vector and CPU slot. These are 64-bit words.
   Only interpret FAR for an applicable abort with a valid address.
4. For the deliberate `brk #0x47` at `lab_brk`, advance the saved PC
   by four. Restore registers and return with `eret`. The caller checks
   x0, x12 and the condition flags. IRQs return to the saved PC
   unchanged. The other synchronous trials record an event and stop.

| Trial | Observed ESR | What to check |
|---|---|---|
| `breakpoint` | `0xf2000047` | Returned from `lab_brk` at `0xffffffff80002a84` |
| `otherbrk` | `0xf2000047` | Stopped at a different instruction with the same immediate |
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
python3 - <<'PY'
import json, subprocess
f = json.load(open("out/session/stack/trap.json"))[0]
print("SP", hex(f["sp"]), "FAR", hex(f["far"]))
subprocess.run(["aarch64-linux-gnu-addr2line", "-e", "out/arm64/lab.elf",
                hex(f["pc"])], check=True)
PY
grep ' SP=' out/session/stack/regs.txt
```

For this build the lookup gives `arch/aarch64/traps.S:136`, the store
through SP. The faulting address in the `data` trial belongs to data.
Look up `fault_data` in the ELF symbol table for that case.

Repeat with `--test watch-stack`. The second kernel reads CPU 0's
304-byte saved frame. Compare `trap.bin` with `monitor-trap.bin`
in that capture. The [neighbour trial](05-two-kernels.md) gives a
different syndrome, `0x96000046`. The low six bits are 6 instead of
7 because a 2 MiB block is missing one level earlier in the walk.

```sh
cmp out/session/watch-stack/{trap.bin,monitor-trap.bin}
```

## Questions

1. Why test a second breakpoint with exactly the same immediate?
2. Would this frame be sufficient after allowing floating-point code?

## How we know

The [observer](../../tools/aarch64/frames.py) reads `trap.bin` after
stopping the VM. It checks the saved PC, vector, CPU, exception class,
stack and relevant address and access bits. A separate register read
places the paused CPU on its exception stack. In the [offline tests](../../tools/aarch64/test.py)
altering the write bit, address, vector or old SP breaks the check.
See the [captured trials](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/monitor-tcg.txt).

## Answers

1. An immediate alone would let an unrelated instruction continue. The
   handler also requires the expected class, vector and exact PC.
2. No. These kernels use `-mgeneral-regs-only`. User execution, nested
   recovery, FP and SIMD state need a larger design. The current trials
   exercise EL1h synchronous exceptions and ordinary IRQs.
