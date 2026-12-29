# Programs on Arm

[Arm handbook](README.md) · [The agreement between both processors](../../arch/README.md)

A program writes to address 0. On the F12 the nucleus ends it and says "trap 14". Can the
same nucleus, compiled for another processor, end the same program with the same words,
and give all of its memory back?

## What you will see

```sh
python3 tools/aarch64/build.py
tools/aarch64/qemu.sh demo=trouble
```

```text
nucleus: 64548 of 327680 frames are free, 252 MiB
nucleus: 1 processors run programs
nucleus: program 2, trouble, has failed: trap 14 at 400030, address 0
nucleus: program 3, trouble, has failed: trap 14 at 40005c, address ffff800000001000
nucleus: program 4, trouble, has failed: trap 14 at 400094, address 400000
nucleus: program 5, trouble, has failed: trap 13 at 4000ac, address 0
nucleus: program 6, trouble, has failed: trap 13 at 4000a0, address 0
nucleus: program 7, trouble, has failed: trap 14 at 40007c, address 10
init: everybody who misbehaved has ended, and nobody else
init: trouble: good
nucleus: end of run, 64548 frames are free
```

The first and the last number of free frames are equal. `programs/init.c` is the same file
on both processors, and so is its table of expected trap numbers.

## What you need to know

The labs before this one stay in the kernel, at **exception level 1 (EL1)**. Programs run
at EL0, where the instructions that change the machine are refused. Three things connect
the two levels.

**Two roots.** The processor looks at the first bits of an address. If they are ones, it
begins at the table in `TTBR1_EL1`, which is the nucleus and never changes. If they are
zeros, it begins at `TTBR0_EL1`. That is the program. To give the processor to another
program, only the second register changes (`tables_use` in
[processor.c](../../arch/aarch64/processor.c)).

**A place for the registers.** While a program runs, `SP_EL1` does not point to a stack.
It points to the program's own record in the nucleus. The first instruction after an
interruption is `stp x0, x1, [sp]`, and it already writes to where the values belong.
Behind the record lies one more number: the stack on which the nucleus then goes on.

**One call.** `svc #0` with the number of the call in x8 and its values in x0 to x4. The
result comes back in x0.

## One call, step by step

`init` asks for the time. Follow it through the files:

1. `now()` in [program.c](../../programs/lib/program.c) calls `call_nucleus(CALL_CLOCK, …)`.
   [call.h](../../arch/aarch64/call.h) puts 3 into x8 and executes `svc #0`.
2. The processor saves the address of the next instruction in `ELR_EL1` and jumps to
   place 8 of the 16 in [traps.S](../../arch/aarch64/traps.S), 1024 bytes behind `vectors`.
3. `save_program` stores 31 registers, `SP_EL0`, `ELR`, `SPSR`, `ESR` and `FAR` in the
   record, takes the nucleus's stack and calls `program_interrupted`.
4. `number_of` in [traps.c](../../arch/aarch64/traps.c) finds class `0x15` in `ESR` and
   makes `TRAP_CALL` of it. From here on the code is shared.
5. [`program_stopped`](../../nucleus/execution/process.c) takes the lock, charges the
   program for its time and calls [`call_from`](../../nucleus/execution/calls.c). That one
   writes the time into the place of x0 with `call_answer`.
6. `processes_run` chooses who is next. `program_goes_on` loads all registers from the
   record and executes `eret`.

If a program does not stop by itself, step 2 happens without its help. The virtual timer
interrupts it after 5 ms, at place 9. [gic.c](../../arch/aarch64/gic.c) takes the interrupt
and calls it `TRAP_ALARM`.

## Try it

```sh
tools/aarch64/qemu.sh demo=turns        # two loops that never end share the time
tools/aarch64/qemu.sh demo=fates        # what a client learns if its server dies
tools/aarch64/qemu.sh demo=js           # QuickJS, its limits of time and memory
PROCESSORS=4 tools/aarch64/qemu.sh demo=thousand
WAIT=60 tools/aarch64/qemu.sh demo=replace    # 100 replacements, 100,000 answers
tests/run.sh arm_programs arm_replace arm_many
```

Before you run `demo=turns`, write down how much time each of the two loops will get in
400 ms with one processor, and with four.

**Experiment.** In `number_of`, let class `0x15` return `TRAP_NOT_ALLOWED`. Build and start
`demo=turns`. Which program ends, and what does the nucleus say about it?

## Questions

1. The handler for programs does not use `TPIDR_EL1`, and the one for the kernel does. Why?
2. `init` starts a program by copying its instructions to a new page. On a real processor
   one more step is needed. Which one, and why does QEMU work without it?
3. `tables_use` forgets all translations each time. What would make that unnecessary?

## How we know

Seen in QEMU 8.2.2 without KVM, on x86-64: `trouble`, `turns`, `fates`, `wrong`, `thousand`,
`replace` and `js` with one processor. All but `wrong` and `js` also with four. There
`replace` took two minutes, because four simulated processors share one lock. In each run
the number of free frames was the same before the first program and after the last.

Seen with KVM on 28 December 2026, on a computer with Cortex-X925 and Cortex-A725 cores: the
same, except `wrong`, each with one and with four processors, and all 28 machines of the labs. A
question and its answer in `replace` took 7.8 µs with one processor and 28.8 µs with four.

**What concerns caches is still not tested.** That processor can have all memory of a guest cached
(Linux calls it "Stage-2 Force Write-Back"). We took two of the cache instructions out again, and
75 starts of two kernels worked all the same. Only a start without a hypervisor will tell.

## Ask it over the network

A start by firmware brings the USB driver, HTTP and the store as well:

```sh
UEFI=1 KEEP=1 WAIT=600 RUN=arm tools/aarch64/qemu.sh network=on &
RUN=arm tools/glim services
RUN=arm tools/glim js 'const c = await use("counter"); await c.increment(1)'
```

The three programs are the same source as on x86-64. What differs is below them: Arm has one
unit that limits which memory a device reaches (SMMU), and another one that turns a write of
the device into an interrupt (ITS). `nucleus/aarch64/smmu.c` and `its.c` drive them.

**Experiment.** Start it with `usb=foreign` instead. The driver then gives the controller an
address that belongs to others. Which line does the nucleus write, and does the machine go on?

**Experiment.** `UEFI=1 tools/aarch64/qemu.sh trial=late` sets an alarm while the last one is
still on its way. In `gic_take()`, take the condition away with which the timer is switched
off, and start it again: with KVM on an Arm computer, and without. Only one of the two
notices.

Without `UEFI=1` there are no devices. `init` says that HTTP and the store are missing, and
`counter` and `shell` serve inside the machine without anybody who could ask them.

## Answers

1. If the kernel is interrupted, its stack may be the reason, so another place has to be
   known. A program has no influence on `SP_EL1`, so that register can hold the place itself.
2. The new instructions are in the cache for data. They have to go to memory, and the cache
   for instructions has to forget what it had for this page. `code_ready` does both. QEMU
   has no caches.
3. A number for each program that the processor stores with each translation (ASID). Then
   translations of different programs can stay side by side. It is worth it when a
   measurement on a real processor says so.
