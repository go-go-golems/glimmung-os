---
Title: A second kernel that watches the first
Ticket: GLIM-MONITOR
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/design-doc/02-glimmung-os-roadmap-and-implementation-guide.md
      Note: Section 3 explains why the monitor is separate, section 7 lists its routes
ExternalSources: []
Summary: A small kernel on the first processor that freezes, inspects and restarts the nucleus over HTTP.
LastUpdated: 2026-12-28T10:59:47.180008104-05:00
WhatFor: Fix the structure and order of milestone M2.
WhenToUse: Read before writing or reviewing monitor code.
---

# A second kernel that watches the first

## What should work at the end?

A nucleus waits forever with interrupts switched off. From the workstation
we ask where each processor stands and get a function and a line. We upload
a corrected nucleus, start it over the same connection and compare the two
runs with one SQL question. The laptop never reboots.

Guide 02, section 3 explains why this is a separate kernel, why it has the
first processor, and what it cannot survive. This document says how it is
built.

## Dividing the machine

The loader reads `glimmung.cfg`. With `monitor=on` it loads both kernels
and writes a boot record for each.

| | Monitor | Nucleus |
|---|---|---|
| Processors | the first | all others |
| Memory | 256 MiB, reserved by the loader | the rest |
| USB controller `00:0d.0` | yes | listed as kept back |
| Other devices | none | all |
| Network | drives the adapter | a ring in shared memory, from M4 |

The monitor starts first. It starts the nucleus on another processor with
the same entry conditions the loader uses in a production boot. The
nucleus therefore has one entry point and one boot record format.

256 MiB is a first guess. SQLite's memory and the live history take most
of it.

## Freezing

```text
 monitor                                  each other processor
 stop = 1
 send NMI to all others   ------------->  NMI handler
                                          save registers in its own slot
 wait until all slots say "stopped",  <-- say "stopped"
   at most 10 ms
 read memory at leisure                   wait until stop = 0
 stop = 0                 ------------->  restore registers, return
```

A processor that does not answer within the time limit is reported as such. It may
have damaged its handler table. Its registers are lost, but the memory of
the nucleus can still be read. Restarting it works regardless, because
INIT does not involve its software.

The slots, the handler and the flag belong to the nucleus. It uses them
itself when one processor meets a fatal fault and has to stop the others.
The monitor finds their addresses in the symbols.

## Looking

The monitor walks the nucleus's page tables itself to translate an
address, and checks every step. A damaged table gives an error message,
not a fault in the monitor.

The upload of a nucleus includes its ELF file, so names and line numbers
come from the build that is running. Structures come from one shared header that
both kernels are compiled with. The upload carries the header's hash, and
the monitor refuses to interpret structures when it differs from its own.
Raw memory and symbols still work then.

## Restarting

```text
 freeze, copy the last trace events to the history
 for each other processor: INIT, then at once a start message
     that leads it into a waiting loop in the monitor's memory
 clear the nucleus's memory, load the new image, write a boot record
 release one processor into the nucleus's entry point
```

The waiting loop matters. A processor left between INIT and its start
message cannot answer the firmware, and devloop's `kernel/smp.c:447–454`
records laptops that hung for this reason.

From M5 on the nucleus drives devices that write to memory by themselves.
They have to be stopped before the memory is cleared. The M5 ticket adds
that step.

## The monitor's own loop

```text
 forever
     ask the USB controller for finished transfers
     give received frames to TCP, let its timers run
     serve one piece of one HTTP request
     copy new trace events into the history
     once a second, save the history to the card
```

No interrupts, no threads, no locks. A long SQL statement would stop the
network, so SQLite's progress callback runs the first two lines and ends
the statement after its time limit. That callback must never start another
statement.

If the monitor itself faults inside SQLite, its handler abandons the
statement, discards the database and returns to the loop. The trace ring
of the nucleus is still there, so a new database can start from it.
A fault anywhere else stores a crash record as in M1 and resets.

## Live tables

SQLite can ask a C function for the rows of a table. The monitor offers
`threads`, `processors`, `endpoints`, `requests` and `frames` this way and
reads them from the nucleus's memory. While the nucleus runs, such an
answer can mix two moments. Freeze first when that matters. The result
says which of the two it was.

In M2 only `processors` and `frames` exist. The nucleus of M3 adds the
others together with the structures they show.

## Steps

1. **Two kernels.** QEMU with several processors. The monitor prints on
   the serial port and starts a test nucleus on another processor.
2. **Freeze and look.** The test nucleus hangs with interrupts off. The
   monitor prints the function and line.
3. **Restart.** Load a second image from the bundle, 100 times in a row.
4. **USB and HTTP.** Port the controller, adapter and TCP code. Add the
   routes from guide 02, section 7, and `tools/glim`, the command for the
   workstation.
5. **History in memory.** SQLite, `events` and the first live tables.
6. **History on the card.** Design 02.
7. **The laptop.** Repeat the demonstration there.

Try step 4 on the laptop as soon as it answers in QEMU. The real controller
is where the surprises are.

## What to take from devloop

| Devloop | Use |
|---|---|
| `kernel/smp.c`, `kernel/trampoline.S` | starting processors, 10 ms and retry rules |
| `kernel/stuck.c` | an NMI handler that reports where a kernel hung |
| `kernel/xhci18.c`, `kernel/cdc18.c` | the USB controller and adapter, built with polling |
| `kernel/net18.c`, `kernel/tcpbuf.c` | TCP/IP in one loop |
| `user/db/sqlite-options.txt` | SQLite without threads, files or malloc |

The USB and network files are ports. They include `loop.h`, `wakes.h`,
`boottime.h` and the IOMMU code, and those references go away.

## What turned out differently

Steps 1 to 4 run in QEMU. Where they differ from the text above:

- **The USB and network files are new, not ports.** The driver serves one kind
  of device. From devloop it has the order of the steps at the hardware.
- **The nucleus's memory is not cleared** before a new one is loaded. A frame's
  contents are undefined anyway.
- **All processors are parked, always**, not only those that have been started.
  Their states lie in the memory of a kernel that may be broken.
- **PCI registers are read through memory.** The boot record has a field `pci`
  for that. Two kernels would mix up their addresses at the old I/O ports.
- **The adapter's address is fixed** in `glimmung.cfg`, without DHCP. The
  monitor only answers, so it needs no router and no table of neighbours.
- **A key.** Every request but `GET /` has to carry it.
- **USB has one recovery**: reset the controller and begin again. Once a second
  the monitor asks the adapter whether it is there.
- **`/trace`, `/sql` and `/history.db`** come with step 5.

## Open questions

- Does the adapter pass on frames for a second Ethernet address? Test it
  in step 7. The answer decides how M4 shares the cable.
- The nucleus gets seven logical processors here and eight in production.
  Does any test depend on the number?
