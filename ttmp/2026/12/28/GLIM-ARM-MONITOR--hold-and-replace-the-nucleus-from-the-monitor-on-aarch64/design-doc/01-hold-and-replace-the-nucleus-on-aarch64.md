---
Title: Hold and replace the nucleus on AArch64
Ticket: GLIM-ARM-MONITOR
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: "The full monitor on AArch64: a second kind of interrupt to hold processors, and an order to leave instead of a reset."
LastUpdated: 2026-12-28T21:46:30.202617826-05:00
WhatFor: ""
WhenToUse: ""
---


# Hold and replace the nucleus on AArch64

## What will work at the end

```sh
UEFI=1 KEEP=1 WAIT=600 PROCESSORS=3 RUN=arm tools/aarch64/qemu.sh monitor=on trial=hang &
RUN=arm tools/glim freeze        # the nucleus hangs, and this says in which line
RUN=arm tools/glim start         # another one takes its place, without a restart of the machine
RUN=arm tools/glim open          # the page in the browser
```

It is the same monitor as on x86-64, with its page, its network and its history in SQLite.

## Words

| Word | Meaning |
|---|---|
| nucleus | our kernel |
| monitor | a second, small kernel for development. It has a processor, memory and a USB network adapter of its own, and watches the nucleus from outside |
| hold | all processors of the nucleus write down their registers and wait. Devices are not held. With a monitor, the USB controller belongs to the monitor, and no other device writes to memory |
| replace | another nucleus is put into the memory of the present one, and starts on its processors |
| PSCI | the firmware's functions to switch processors on and off |
| GIC | Arm's interrupt controller. SGI: an interrupt that one processor sends to another |
| IRQ, FIQ | the two ways in which an interrupt reaches an Arm processor. Each can be switched off by itself (bits I and F of `DAIF`) |
| group | the GIC sends interrupts of group 1 as IRQ, and those of group 0 as FIQ |

## What is there

On x86-64 the monitor has power over the other processors. The message **NMI** interrupts one even if
it has switched interrupts off. The message **INIT** stops it, whatever it does. The monitor holds with
the first and replaces with the second.

AArch64 has a small monitor that only observes, from the time before UEFI (`monitor/aarch64/`, labs 5
to 9). It reads the memory of a nucleus that has stopped and answers over the serial port. Since then
the loader, the USB driver and the network run on AArch64, and the full monitor needs just these.

## The problem

There is no INIT. PSCI's `CPU_ON` starts a processor that is off. `CPU_OFF` can only be called by the
processor itself. And there is no NMI on the processors that we can assume.

### Hold: the second kind of interrupt

All interrupts of the nucleus are IRQs. Its function `interrupts_off()` sets only bit I. So an FIQ still
arrives in every place where the nucleus has "interrupts off", also in an endless loop there.

**Tried before writing this**, with a trial that is not in the repository: one processor sends itself an
SGI of group 0 while bit I is set. Under KVM on a Cortex-X925 and with a simulated Cortex-A72 it arrived
("with interrupts off, seen 1 id 9").

What it does not reach: a processor that has set bit F as well, or one whose table of traps is damaged.
Then the monitor says "does not answer".

A real computer has a firmware at a higher level, and there group 0 may belong to it (`GICD_CTLR.DS` is
0). The nucleus sees that, and says that it cannot be held. Linux reaches its goal there with priorities
(`ICC_PMR_EL1`): there `interrupts_off()` does not set bit I at all, but raises
the priority that an interrupt needs. That changes every place with "interrupts off", and we do it when
such a computer is there. Until then the monitor refuses to start a nucleus on it.

### Replace: leave by order

The word `the_stop.wanted` gets a third value:

| Value | Meaning |
|---|---|
| 0 | go on |
| 1 | hold: write the registers and wait |
| 2 | leave: switch yourself off |

```text
monitor                                   processor of the nucleus
  the_stop.wanted = 2
  SGI of group 0 ------------------------> FIQ: stop_wait()
                                             the signal is acknowledged
                                             wanted is 2: PSCI CPU_OFF
  PSCI AFFINITY_INFO: is it off? <-------- (off)
  put the new nucleus into the memory
  PSCI CPU_ON ---------------------------> starts at its first instruction
```

The monitor does not believe the nucleus that a processor is off, it asks PSCI. Only when all are off,
the memory is overwritten. If one does not leave within 100 ms, the replacement is refused with its
number: "processor 2 does not let go. Only a restart of the machine helps (glim reset)". **This is less
than x86-64 can do**, and the page says so.

A nucleus that has crashed waits in `stop_here()`, inside of a trap, where bit F is set. An SGI that
waits ends the instruction WFI even then. So this loop looks at `wanted` each time it wakes up.

### Where FIQs are allowed

A trap sets both bits. The path of one trap uses the only stack for traps, so a second one in there would
destroy it. So:

| Where | F |
|---|---|
| a program runs | allowed. Its registers are saved like for every trap |
| the nucleus works for a program, or sleeps | allowed, after the registers are saved |
| `program_goes_on()`: registers are being loaded | forbidden for these 20 instructions |
| a trap of the nucleus itself (the alarm while it sleeps) | forbidden until it returns |

## The parts

### 1. `arch/hold.h`: an addition to the agreement

| Function | x86-64 | AArch64 |
|---|---|---|
| `hold_ready()`: this processor can be held from now on | nothing to do | the GIC, its SGI in group 0, bit F |
| `hold_signal(processor)` | NMI | SGI of group 0 |
| `processor_leave()` | never called | PSCI `CPU_OFF` |

### 2. `monitor/others.h`: what the monitor does to processors of another kernel

| Function | x86-64 | AArch64 |
|---|---|---|
| `others_ready()` | the APIC is one that we know | group 0 is ours |
| `other_start(processor, launch)` | INIT and start message | clean the caches for its memory, `CPU_ON` |
| `other_stop(nucleus, processor)` | INIT | order to leave, `AFFINITY_INFO` |
| `other_can_be_held(nucleus, processor)` | its tables for traps are whole | its 16 places for traps are those of its file. Only a first look: whether it answers, 10 ms of waiting tell |

The files are `monitor/x86_64/others.c` and `monitor/aarch64/others.c`. `nucleus.c` keeps the rest and has
no register names any more. The small monitor moves to `monitor/observer/`.

### 3. The start of a processor for another kernel

`launch_start` in `boot/uefi/aarch64/start.S` ends at an address of its own kernel. For the nucleus the
page tables are those of the nucleus, and the code of the monitor is not in them at its high address. So
it installs the nucleus's page tables, goes on at its physical address, which the nucleus's tables for
the firmware show, too, and jumps from there to the entry of the nucleus, with the physical address of the
boot record in x0. It also empties the cache for instructions, which can have code of the old nucleus.

### 4. A second nucleus finds units that run already

The distributor of the GIC, the SMMU and the ITS keep their state when a kernel is replaced. The SMMU is
switched off and refuses everything while it is set up, as today. The ITS has addresses of the old
nucleus. The old one cannot tidy up if it hangs. So the **monitor** switches off ITS and LPIs after all
processors are off and before it writes to the memory, and waits until both say that they are quiet. The
part for LPIs can be switched off if the GIC says so (`GICR_CTLR.CES`, a bit to read), which both of ours do. Otherwise the new nucleus says that no program gets a
device.

The nucleus gives devices' interrupts to its first processor. That is number 1 now, and not 0.

### 5. What the build needs

`monitor.elf` on the card, with SQLite. The object of SQLite is the one of the program `store`: on AArch64
code for a kernel's addresses is the same. `history/guard.S` needs a version for AArch64.

## Steps

1. `arch/hold.h`, the third value of `wanted`, FIQs in the nucleus. x86-64 unchanged: all its tests.
2. `monitor/others.h` with the version for x86-64. All tests of the monitor there.
3. The monitor builds for AArch64, starts, and starts a nucleus: `monitor=on trial=memory`.
4. Hold: `trial=hang`, `glim freeze` names the line. A processor that hears nothing: `trial=deaf`.
5. Replace: a nucleus that hangs, one that has crashed, one that runs programs. A hundred times.
6. Network, page, history and card, with the tests of x86-64.
7. All of it under KVM.

## Decisions

- **The full monitor, not a larger small one.** It costs one file for each processor. A second monitor
  would need its own network, page and history.
- **FIQ and not priorities.** Priorities would change `interrupts_off()` in the whole nucleus. FIQ changes
  the trap entry only. The price is the limit on real computers above.
- **The labs keep the small monitor.** They explain how one kernel reads another, and need no firmware.

## Risks

- A processor in the middle of `program_goes_on()` or of a trap answers later. Both are short.
- A processor that holds the nucleus's lock can be held. The others then wait for the lock with FIQs
  allowed, so they answer as well.
- `trial=hang` sets all four bits of `DAIF` today. It has to use `interrupts_off()`, and the old version
  becomes `trial=deaf`.
