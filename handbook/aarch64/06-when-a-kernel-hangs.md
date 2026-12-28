# Lab 6 · When a kernel hangs

[Arm handbook](README.md) · [Main lab 6](../06-when-a-kernel-hangs.md) · [Previous](05-two-kernels.md) · [Next](07-the-first-frame.md)

The last log line says the guest is about to wait. Did it actually get
there? Compare the address it announced with the processor's current
instruction after the host stops the VM.

## What you will see

```text
trial hang: interrupts masked
PC=0xffffffff80001354 wait_here at arch/aarch64/main.c:88 PSTATE=0x600003c5
```

## What you need to know

[The main lab](../06-when-a-kernel-hangs.md) sends an x86 non-maskable
interrupt. In our guest the D, A, I and F bits in the processor state mask
debug exceptions, SError, IRQ and FIQ in the ordinary case. A normal GIC
software-generated IRQ cannot guarantee a stop while IRQs are masked.

This is a design question for Glimmung. A monitor using ordinary
interrupts must have an honest answer for a processor that fails to
acknowledge one. A timeout means the processor might still be running.
Reassigning its memory then would let two computations write the same
pages.

## Building it

1. The guest masks interrupts, prints the marker, and enters a loop with
   `dsb sy`, `wfe` and a backward branch. Waking from `wfe` still leaves
   the CPU inside the loop.
2. The host waits briefly, issues QMP `stop` and checks `query-status`.
   Once paused, it reads the actual registers. It does not trust the
   guest's last message to identify the instruction.
3. The build saved a source line for every instruction of `wait_here`.
   The host checks membership in that list and tests
   `PSTATE & 0x3cf == 0x3c5` for masked DAIF and EL1h.

## Try it

```sh
grep -E 'PC=|PSTATE=' out/session/hang/regs.txt
aarch64-linux-gnu-objdump -d out/arm64/lab.elf | grep -A3 '<wait_here>:'
```

Use your PC with `aarch64-linux-gnu-addr2line -fe out/arm64/lab.elf PC`,
replacing `PC` with the hexadecimal value prefixed by `0x`. Use the ELF
from the same build.

## Questions

1. Why does the PC differ from the address in the trial event?
2. How far does this go toward replacing a kernel on the real laptop?

## How we know

The [trace](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/nucleus-tcg.txt)
reports the actual PC as well as the trial event's argument. Compare
[monitor/nucleus.c](../../monitor/nucleus.c) and
[the Linux observer](../../tools/aarch64/run.py).

## Answers

1. The dispatcher records `trial_hang`, which calls `wait_here`. We
   stopped on the branch eight bytes into that second function. Any
   of the three instructions of the wait loop is a valid result.
2. It shows that an external observer can halt and inspect the VM. Native
   replacement needs proof that every old CPU and any device using those
   pages has stopped. Start with cooperative acknowledgements. Test
   unresponsive CPUs in a VM before choosing a hardware recovery design.
