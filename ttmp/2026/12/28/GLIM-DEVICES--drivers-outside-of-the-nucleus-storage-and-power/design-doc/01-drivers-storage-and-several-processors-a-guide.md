---
Title: 'Drivers, storage and several processors: a guide'
Ticket: GLIM-DEVICES
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://lib/usb/xhci.h
      Note: The USB driver that becomes a program
    - Path: repo://lib/store/files.c
      Note: SQLite's files on blocks, used by the store
    - Path: repo://abi/ring.h
      Note: The network card that the USB program serves from now on
    - Path: repo://nucleus/device/interrupt.c
      Note: Interrupts as objects
ExternalSources: []
Summary: Guide for the part of milestone M5 that can be built in QEMU. A driver as a program behind an IOMMU, blocks and SQLite in programs, settings and services that survive a restart, and a nucleus on several processors.
LastUpdated: 2026-12-28T18:30:00-05:00
WhatFor: Understand and build milestone M5 without knowing the project before.
WhenToUse: Read before working in nucleus/device/, services/usb, services/store or on the nucleus's lock.
---

# Drivers, storage and several processors: a guide

This guide is for the part of milestone M5 that a simulated computer can show. You
should know C. It is a plan, written before the code.

## 1. What will work at the end?

The machine starts **without the monitor**. There is no second kernel any more that
drives the hardware. You install a service, switch the power off, and switch it on:

```text
$ tools/glim service counter counter.js
counter: version 1 serves
$ tools/glim js 'const c = await use("counter"); await c.increment(1)'
41
        ... power off, power on ...
$ tools/glim js 'const c = await use("counter"); await c.goal()'
75
```

The counter is there again, and so is the goal that somebody has set. The count is 40
again, because its description does not say that it should be kept.

Then we end the USB driver in the middle of its work. The network is away for a moment.
The driver starts again, the network returns, and no other program was damaged, although
the hardware may have been writing into memory when its driver died.

## 2. What exists

- The **nucleus** runs programs in memory of their own and passes messages (GLIM-EXEC).
- **init** starts services, replaces them and gives them rights. **http** answers a
  developer at port 8080. Services can be written in JavaScript (GLIM-LIVE).
- The **monitor**, a second kernel for development, drives the USB controller. With it
  come the network adapter and the card reader (GLIM-MONITOR). A start without the
  monitor has neither.
- SQLite on numbered blocks survived 5,000 simulated losses of power there.

Not in this guide, because only the laptop can show it: its display, sound, touch, radio,
sleep, battery, and how its real controller behaves.

## 3. Why a driver as a program is not safe by itself

A driver tells a controller: "write the next frame to this address". The controller does
it later, by itself. This is **direct memory access**, DMA. The page tables that keep
programs apart belong to the processor. The controller does not look at them. So a
driver with a wrong address can overwrite the nucleus, although it runs at level 3.

It gets worse when the driver ends. Its memory is given to somebody else, and the
controller still has the address.

```text
 processor  -- page tables of the program --+
                                            +--> memory
 controller -- nothing at all --------------+
```

### The second set of tables

PCs have a unit for this, the **IOMMU** (Intel calls it VT-d). It stands between the
devices and the memory and translates each address with tables that belong to the device.
What is not in the tables cannot be reached.

We use it in the simplest way that is safe. A device gets tables of its own, empty at
first. If the driver wants memory that the device can reach, it asks the nucleus for it.
The nucleus puts these pages into the program's tables **and** the device's, **at the same
address**. So the driver can write its own pointers into the controller's commands.

```c
/* abi/calls.h */
i64 device_open(u32 kind);                 /* init only: a handle for a device */
i64 device_registers(i64 device, void *at);         /* -> bytes: show them there */
i64 device_memory(i64 device, void *at, u64 bytes); /* both can reach these pages */
i64 device_interrupt(i64 device);          /* -> a handle to wait for */
```

The unit of the simulator translates 39 bits. So this memory lies below 512 GiB in the
driver's space.

### When the driver ends

The order is the whole point.

1. **The device may not start anything new.** The nucleus clears "bus master" in its PCI
   registers.
2. **Its tables are emptied**, and the unit is told to forget what it remembers of them.
   The unit reports when that is done. From this moment on, nothing of the device can
   reach memory, whatever it still tries.
3. **Only then** are the pages given back.

If the unit does not report, the pages are never given back. That costs some memory, and
nobody is damaged. A time that has passed proves nothing about a device.

The next driver resets the controller as its first step, as the monitor's does today.

**Without an IOMMU** `device_memory` is refused, unless the settings say `iommu=none`. The
name says what one gives up. A simulated machine without the unit can still be used so.

## 4. The USB driver as a program

`monitor/usb/` has 800 lines that work. They depend on the monitor at two places: where
memory comes from, and how a pointer becomes an address for the device. Both become
functions that each user provides. The files move to `lib/usb/`, and the monitor and the
program `usb` are built from them. We did the same with TCP.

`usb` offers two things:

- the **network card** of `abi/ring.h`. In a start with the monitor, the monitor serves
  this ring. Without it, `usb` does. `http` cannot tell the difference.
- **blocks** of a memory card, at an endpoint:

| Message | Answer |
|---|---|
| `size` | how many blocks of 4096 bytes our part has |
| `read`, a block, how many | the blocks |
| `write`, a block, the blocks | nothing |
| `flush` | nothing, when all that was written is safe |

A message has 64 KiB at most, so 15 blocks at a time. The checks before the first write
are those of `monitor/history/card.c`. But it is another part of the card: the third one,
with a type number and a mark of its own. So services can never write into the monitor's
history, and the other way round.

### One ring, two programs

Until now the memory of the ring never went away. If `usb` ends, its pages do. So the ring
belongs to `init`, as *shared memory*, a new kind of object. It lives as long as somebody
has a handle for it or has it in its space.

```c
i64 shared_create(u64 bytes);              /* -> handle */
i64 shared_show(i64 shared, i64 process, void *at, u32 may_write);
i64 signal_create(void);                   /* an interrupt that programs cause */
i64 signal_send(i64 signal);
```

A **signal** is an interrupt object without a device. `usb` signals `http` after it has
written a frame, and `http` signals `usb`, which sleeps.

## 5. The store

**store** is a program in C with SQLite and `files.c`, both as in the monitor. Below it are
the blocks of `usb`, or for tests blocks in memory. It keeps two tables:

```sql
create table settings(service text, name text, value text, changed int,
                      primary key(service, name));
create table installed(service text primary key, source text, changed int);
```

It answers at an endpoint to lines, as `init` does: `keep SERVICE NAME` with a JSON value,
`kept SERVICE`, `install NAME` with a source, `installed`, `forget NAME`. A line is
answered after the change is safe, not before.

### Which state is kept?

The description says it, in the words of the grammar:

```js
.state({ value: 40 })                          // gone with the machine
.state({ goal: 50 }, { until: 'changed' })     // kept until somebody changes it
```

`host.js` compares the kept fields after each call. If one has changed, it tells the
store **before** it answers the call. So a client that has got an answer can rely on it.

### Starting without a store, and with one

The store needs `usb`. `http` must not need the store. So the order at a start is:

```text
 usb, http, the services of the bundle        at once
 store opens                                  a second later, or never
   its installed services take the place of those in the bundle
   its settings are given to those that run already
```

This is called *reconciling*. Each service starts with the values of its description and
gets the kept ones when they are known. If the card is missing, everything works, nothing
is kept, and the list of services says so.

## 6. Several processors

Now the nucleus may use all of its processors. The simplest safe way is **one lock** for
the whole nucleus. A processor takes it on the way in and gives it back on the way out.
Programs run at the same time. The nucleus does one thing at a time.

What is there once for each processor:

| | Why |
|---|---|
| a stack | each may be on its way into the nucleus |
| tables for traps (GDT, TSS) | the TSS says where registers are saved |
| `current`, the running process | |
| the alarm | |

The interrupt that somebody else is waiting for the processor (`send_interrupt`) is sent
when a process becomes ready and another processor sleeps.

**Forgetting translations.** A processor remembers what it has read from page tables. If a
page is taken from a space while another processor runs a program in it, that one has to
forget it first. Our programs have one thread, and a space only loses pages when its
process ends. So it is enough that a process is not running anywhere when its space is
taken apart. Section 7 says how that is reached without waiting.

**The NMI of the monitor** needs a stack for each processor, too. Until now two held
processors would have overwritten each other's registers.

Is one lock too slow? One entry takes a microsecond or two. With seven processors that
all ask without a pause, they would wait for each other. We measure before we divide it.

## 7. The rules in detail

A reader of the first draft asked what happens in the cases that it left open.

**A driver that ends.** Clearing "bus master" stops new accesses, but some can be on
their way. The unit's answer to "forget" comes after those have finished (it is asked to
*drain* them). The nucleus waits at most 10 ms for this answer, and it reads it from
memory, so it needs no interrupt and nobody else. Without the answer the pages stay
taken for ever and belong to nobody, a line in the log says how many, and `device_open`
refuses this device until the machine starts again. Interrupts of a device without a
driver are counted and otherwise ignored, and its interrupt is masked.

**A refused address** of a device is reported in the log with the address, once a second at
most. The driver is not ended. It may be the only way to the machine, and nothing was
damaged.

**Memory for a device is not given back** while its driver runs. It ends with the driver.

**`iommu=none`** is a line in `glimmung.cfg`, read by the nucleus at its start. Then
`device_memory` gives pages that lie side by side in physical memory, and the call returns
where. The driver adds the difference to each address. This one function is different in
both cases.

**Shared memory** counts handles and spaces that show it. The handles of an ended process
are closed, and its space is gone, so they do not count. Only `init` creates it and shows
it to others. Nobody can take it away from a running process.

**A ring after the end of one side.** `init` starts `usb` again only after it has set the
counters of both rings to 0 and has told `http` with a message to forget its place. Frames
in between are lost, and TCP repeats them. A half-written frame is never read, because the
counter had not been raised.

**Signals** are remembered as one bit for each process that has a handle. Several signals
before anybody looks are one. One that is sent before the wait is not lost.

**Kept state.** The promise is: *if the list of services says that the store works*, a
change of a kept field is safe before the call is answered. Without a store, calls are
answered, and the list says "nothing is kept". Changes outside of a call, in a `start`
function for example, are looked at after it as well. If a call fails with an error, its
changes are kept all the same, since they are in the state. If the answer gets lost, the
client learns that the outcome is unknown, as with every call.

**Which value wins** when the store opens late? If somebody has changed a kept field since
the start, this newer value wins and is written to the store. Otherwise the kept one is
used.

**`forget NAME`** removes the installed source and leaves its settings. Installing it again
finds them. Kept fields that the description does not have any more are left alone.

**When does the store open?** `usb` tells `init` when a card is there and passes the checks,
also hours later. There is no fixed time. An installed version then takes the place of the
one in the bundle as with every installation: requests wait, and state is handed over.

**The lock and other processors.** The lock is taken on entries from programs and from the
sleep, with interrupts off. The NMI never takes it. It only writes registers down.

To end a process that runs on another processor, its end is only *ordered*: the lock
holder marks it and interrupts the other processor. That one enters the nucleus, waits
its turn for the lock, sees the mark, and takes the process apart itself. So nobody ever
waits for a processor while holding the lock. `process_stop` returns when the end was
ordered, and the report comes with `wait`, as for every end.

Waiting for the IOMMU happens with the lock held. It takes microseconds, or 10 ms once,
after which the device is given up.

## 8. Decisions

- **The driver's address is the device's address.** *Consequence:* no function that
  translates, and no table in the driver. But a driver can only use memory below 512 GiB
  in its space.
- **No driver without an IOMMU**, unless somebody says so. *Consequence:* on the laptop
  the unit has to work before the network does.
- **One USB program for card and network**, because one controller serves both.
  *Consequence:* if it fails, both are away.
- **A store in C.** The nucleus's guide says why: what repairs the system must not need
  the engine.
- **One lock.** *Consequence:* see above.

## 9. The steps

1. **Several processors.** *Try:* two loops and a client, on three processors.
   `tests/run.sh replace` with four of them, and all older tests.
2. **Shared memory and signals.** *Try:* two programs with a ring between them.
3. **Devices and the IOMMU.** *Try:* a program that tells a device to write to memory
   that is not its own. The nucleus reports the refused address.
4. **usb.** *Try:* `http` answers without a monitor.
5. **The end of a driver.** *Try:* end `usb` a hundred times while files are sent.
6. **Blocks and the store.** *Try:* section 1, with the power taken away.
7. **Settings and installed services.**

## 10. What this does not show

The laptop. Its IOMMU has two units, and the first one belongs to the graphics, on which
the firmware's picture depends. Devloop's notes say that neither looks into the
processor's caches, so each change of a table has to be written back to memory. We do this
from the beginning, although the simulator does not need it. Orderly handover to a new
kernel, a recognised workstation with encryption, and all other devices are separate work.

## 11. What turned out differently

Written after the work. Sections 1 to 10 are the plan as it was.

- **The unit of the laptop has only tables with four levels**, for 48 bits. Its register
  says `cap d2008c40660462`, in devloop's logs of the laptop, and bit 10 of it is set, but
  bit 9 is not. The first version wanted three levels, as the simulator's unit has them
  without an option. It would have refused every driver on the laptop. Now it takes four
  if they are there, and otherwise three. `LEVELS=3` tests the other kind.
- **The monitor's own controller has to pass.** On the laptop there will be a monitor and
  an IOMMU together, which the plan forgot. If the nucleus switches the unit on, the
  devices in the boot record's list `kept_devices` get an entry that lets everything pass.
- **A new nucleus finds the unit switched on**, with tables in memory that is free now. So
  all devices except the kept ones are made quiet first, and then the unit goes off, gets
  new tables and goes on.
- **No `shared` object.** `memory_keep` gives init pages that never go away, and
  `memory_lend` shows them to others. That is enough, because the ring and the desk live as
  long as the machine.
- **The rings are not reset after the end of a driver.** Both counters are in the shared
  pages, so the next driver goes on where the last one was.
- **Blocks at a desk and not in messages.** One order at a time in shared memory
  (`abi/blocks.h`), with room for 64 blocks. The monitor serves the same desk, so
  services keep their settings during development as well.
- **The driver has no interrupt.** It looks every 50 us while something moves, and every
  millisecond otherwise. That costs a processor 1,000 short wakes a second. For a battery
  this has to change.
- **`iommu=none` was not built.** Nobody needed it.
- **The store ends after any error**, and init begins it again. That replaced all the code
  that would have tidied up. A hung order is waited for before the next one is given.
- **`changed` in the host is per field.** A setting that somebody has changed since the
  service began wins over the card, and the others are taken from there.
- **One lock was enough.** With two processors a request and its answer took 17.2 us, with
  four 17.6 us.

Still open: removing a service from the bundle holds only until the next start. That a
device could cause any interrupt was open here, too, until section 12.

## 12. Interrupts of devices, and a table for them

**The gap.** A device causes an interrupt by writing 4 bytes to an address from FEE00000
on. The address says for which processor, the lowest byte says which vector. The tables of
section 3 do not count for this range (VT-d 4.1, section 3.15). So a driver can cause any
interrupt, for example 12, a machine check. `usb=interrupt` shows it.

**The table.** With interrupt remapping a device names a line of a table instead (section
5.1). `iommu_start` gives the unit one page with 256 lines and switches it on. The nucleus
writes in a line which vector, which processor, and which device may use it. Bit 11 of the
table's register says that processors have numbers of 32 bits. In this mode the unit
blocks all messages in the old form.

```text
 device_interrupt(device):
     line n = number of the device in our list
     write the line: sender, then processor, vector 51 + n, valid
     tell the unit to forget what it knows
     write the message into the device: address FEE00018 | n << 5, data 0
     give the program a handle to wait for
```

**Two kinds of devices.** MSI keeps the message in the configuration registers, MSI-X in a
table among the registers that the driver has. The laptop's USB controllers have MSI, the
simulator's usual one has only MSI-X. A driver can change the message of MSI-X. That is
harmless, because its device can only use its own line.

**The end of a driver.** After "bus master" its messages are switched off, the line is
emptied, and the unit says when all interrupts have arrived (section 6.5.5).

**What the driver does with it.** `usb` sleeps until its interrupt comes, or a signal of
`http` or the store, or a second has passed.

| *Try* | It shows |
|---|---|
| `tests/run.sh no_interrupt` | a line of nobody is refused, reason 22 |
| `tests/run.sh older_interrupts` | everything with MSI, as on the laptop |
| `tests/run.sh quiet` | the driver wakes about 4 times a second |
| `tests/run.sh machine_check` | a real one is reported as one |
| `usb=interrupt` on the laptop | the old form is refused, reason 25 |

**The simulator lets the old form pass**, up to QEMU 10.1. Only the laptop can show the
last line. There devloop has seen reasons 22, 25 and 26 with the same unit, but in the
mode with short processor numbers.
