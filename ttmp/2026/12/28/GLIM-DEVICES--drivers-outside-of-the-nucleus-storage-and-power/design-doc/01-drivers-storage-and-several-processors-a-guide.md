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
    - Path: repo://monitor/usb/xhci.h
      Note: The USB driver that becomes a program
    - Path: repo://monitor/history/files.c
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
taken apart: whoever ends a process that runs elsewhere interrupts that processor and
waits until it has let go.

**The NMI of the monitor** needs a stack for each processor, too. Until now two held
processors would have overwritten each other's registers.

Is one lock too slow? One entry takes a microsecond or two. With seven processors that
all ask without a pause, they would wait for each other. We measure before we divide it.

## 7. Decisions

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

## 8. The steps

1. **Several processors.** *Try:* two loops and a client, on three processors.
   `tests/run.sh replace` with four of them, and all older tests.
2. **Shared memory and signals.** *Try:* two programs with a ring between them.
3. **Devices and the IOMMU.** *Try:* a program that tells a device to write to memory
   that is not its own. The nucleus reports the refused address.
4. **usb.** *Try:* `http` answers without a monitor.
5. **The end of a driver.** *Try:* end `usb` a hundred times while files are sent.
6. **Blocks and the store.** *Try:* section 1, with the power taken away.
7. **Settings and installed services.**

## 9. What this does not show

The laptop. Its IOMMU has two units, and the first one belongs to the graphics, on which
the firmware's picture depends. Devloop's notes say that neither looks into the
processor's caches, so each change of a table has to be written back to memory. We do this
from the beginning, although the simulator does not need it. Orderly handover to a new
kernel, a recognised workstation with encryption, and all other devices are separate work.
