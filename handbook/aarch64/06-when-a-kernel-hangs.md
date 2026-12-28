# Lab 6 · When a kernel hangs

[Arm handbook](README.md) · [Main lab 6](../06-when-a-kernel-hangs.md) · [Previous](05-two-kernels.md) · [Next](07-the-first-frame.md)

The last log line says the guest is about to wait. Did it actually get
there? Compare the address it announced with the processor's current
instruction after the host stops the VM.

## What you will see

```text
trial hang: interrupts masked
CPU 0 PC=0xffffffff80000818 wait_here at arch/aarch64/processor.c:70 PSTATE=0x600003c5
```

Now repeat the single-kernel `smp` launch from [lab 5](05-two-kernels.md).
Change only what the recipient does once the interrupt is pending.

```text
masked: SGI 1 pending on CPU 1, no reply in 10 ms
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
3. The build saved a source line for every instruction of `wait_here`, and of
   `sleep_until_interrupt`, where a processor with nothing to do rests. The
   host checks membership in that list. It tests `PSTATE & 0x2cf == 0x2c5`:
   EL1h, with debug exceptions, IRQ and FIQ masked. SError may be on, because
   a kernel wants to hear of broken memory.

### What can the sending CPU know?

In [the masked trial](../../nucleus/aarch64/two.c) CPU 1 first reads
the pending bit for SGI 1 in its GIC redistributor. It publishes
`HELD` in shared RAM and enters `wait_here` without clearing the IRQ
mask. CPU 0 requires that publication and listens for another 10 ms
with IRQs enabled. It sees no reply. Missing the publication fails
the run. The pending bit rules out simply sending to the wrong CPU.

We can measure this because the receiver cooperates enough to publish
`HELD`. A truly wedged CPU may publish nothing. Even this one can
wake from `wfe` and go around its loop again. CPU 0 leaves its memory
alone. Linux can still pause the entire VM independently.

### Can the monitor answer without a final record?

`watch-hang` gives CPU 1 its own kernel. CPU 0 masks IRQs and waits
without calling `stop_here`. It never sets `terminal`. The host sends
a question mark on PL011 after the hang marker. CPU 1 polls the
receiver and sees the question even without an interrupt. It answers
from its own memory.

```text
monitor: no terminal record, snapshot unavailable
monitor: ready
```

CPU 1 then answers the two letter requests as usual. A zero PC in
these replies means there is no saved fault PC. Only the external
QMP stop supplies the current PC of CPU 0 in this case. The monitor
never uses an incomplete record to decide it can reuse memory.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test watch-hang
od -An -tu8 out/session/watch-hang/terminal.bin
od -An -tu8 out/session/neighbour/terminal.bin
```

Expect zero for the hang and one for the fault. Now compare two forms
of the earlier single-kernel interrupt experiment.

```sh
python3 tools/aarch64/run.py --accel tcg --test masked
grep -E 'PC=|PSTATE=' out/session/hang/regs.txt out/session/masked/regs*.txt
python3 - <<'PY'
import json
for mode in ("smp", "masked"):
    base = "out/session/" + mode + "/"
    events = json.load(open(base + "events.json"))
    traps = open(base + "trap.bin", "rb").read()
    print(mode, [e["cpu"] for e in events if e["kind"] == "trap"],
          len(traps), any(traps))
PY
llvm-objdump -d out/arm64/lab.elf | grep -A3 '<wait_here>:'
```

Expect `smp [1, 0] 640 True` and `masked [] 640 False`. Both trials
have space for two 320-byte contexts. In the latter neither was written.

Use your PC with `llvm-addr2line -fe out/arm64/lab.elf PC`,
replacing `PC` with the hexadecimal value prefixed by `0x`. Use the ELF
from the same build.

## Questions

1. Why does the PC differ from the address in the trial event?
2. How far does this go toward replacing a kernel on the real laptop?

## How we know

The [trace](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt)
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
