---
Title: USB, network and storage on AArch64
Ticket: GLIM-ARM-DEVICES
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: SMMUv3 and ITS for the nucleus, so that the USB driver, HTTP and the store run on AArch64 from the same source.
LastUpdated: 2026-12-28T21:00:00-05:00
WhatFor: Know what is built, in which steps, and why.
WhenToUse: Before and while implementing the ticket.
---

# USB, network and storage on AArch64

## What will work at the end

```sh
UEFI=1 KEEP=1 WAIT=600 tools/aarch64/qemu.sh network=on &
RUN=arm tools/glim services
RUN=arm tools/glim js 'const c = await use("counter"); await c.increment(1)'
```

A browser or `tools/glim` on the workstation talks to the Arm nucleus over HTTP. A service with a
setting is stored on a card and is still there after the machine has been switched off. The USB
driver, the web server and the store are **the same programs** as on x86-64.

## Words

| Word | Meaning |
|---|---|
| PCI | how devices are attached. Each has a number of 16 bits (bus, device, function) and configuration registers in memory |
| DMA | a device reads and writes memory by itself |
| IOMMU | a unit between devices and memory. It translates the addresses of each device with tables of its own. Intel's is VT-d, Arm's is **SMMUv3** |
| MSI | a device causes an interrupt by writing a number to an address |
| **ITS** | the part of Arm's interrupt controller that receives these writes |
| line | an interrupt that the nucleus has allowed: number `n` of a table, for one device. Each driver gets one |
| LPI | an interrupt that comes through the ITS. Their numbers begin at 8192 |
| barrier | an instruction that keeps earlier writes before later ones |

## What is there

A driver is a program. It opens a device, and the nucleus gives it three things: the device's
registers, memory that the device can reach, too, and an interrupt. The program `usb` drives the USB
controller, a network adapter and a card reader with this. `http` and `store` talk to `usb` through
shared memory.

```text
  http      store          programs, the same source on both processors
    \        /
      usb                  drives the controller: lib/usb/
  -----|-------------------------------------------------
  nucleus/device/device.c  PCI, and which program has which device
       |
  nucleus/device/iommu.h   iommu_start, domain_add, interrupt_allow, …
       |
  VT-d (iommu.c)           SMMUv3 + ITS      <- this ticket
```

`iommu.h` is a good boundary already: 11 functions, and nothing in them is Intel's except one address.

## Design

### 1. The same interface, a second implementation

`nucleus/device/iommu.c` moves to `nucleus/x86_64/iommu.c`. New are `nucleus/aarch64/smmu.c` (memory)
and `nucleus/aarch64/its.c` (interrupts).

| Function | VT-d | SMMUv3 and ITS |
|---|---|---|
| `iommu_start` | root table, queue, line table | stream table, command queue, event queue; and the ITS's queue and tables |
| `domain_start` | a context entry | a stream table entry with stage 2 tables |
| `domain_add` | an entry in VT-d's format | an entry in the format for stage 2 |
| `domain_end` | remove, forget all, wait | remove, `CFGI_STE`, `TLBI_S12_VMALL`, `CMD_SYNC`, wait |
| `interrupt_allow` | a line in the table | `MAPD`, `MAPTI`, `INV`, `SYNC` |
| `interrupt_forbid` | clear the line | `DISCARD`, `SYNC` |
| `iommu_refused` | fault registers | the event queue |

The registers' addresses come from ACPI: `IORT` for the SMMU, `APIC` entry type 15 for the ITS. The
loader puts both into the boot record: `iommu`, and `its` in `struct board`.

**Stage 2 and not stage 1.** An SMMU can translate twice. Stage 2 alone is enough for "this device sees
these pages". The entry of the device (64 bytes) then points directly to its page tables. Stage 1 needs one more
structure in between. `domain_start()` makes the entry, and `domain_add()` adds one page to the tables.

**What is not allowed is refused, from the beginning.** `SMMU_GBPA` is set to abort, every entry of the stream table
says abort, and only then the unit is switched on.

**The ITS needs memory of its own.** Before an LPI can arrive, each processor's part of the GIC gets a table with
one byte for each LPI (its priority, and whether it is on) and one with a bit for each (whether it waits). Then the
processor allows LPIs. The ITS gets a queue for orders and tables for devices and for processors.

**Numbers of devices.** The SMMU and the ITS know a device by a number that `IORT` derives from its PCI number. We
read that table and accept only the case in which both are equal to it. The same table says whether devices see the
caches of the processors. If not, there is no SMMU for us.

### 2. Where the interrupt's address goes

This is the largest difference. On x86-64, a write to `0xFEE…` never passes the memory tables. On Arm
the ITS's register is an ordinary address, and **the SMMU translates the write to it like every
other one**. A device whose tables do not show that register can cause no interrupt.

So each domain gets one page more: at the device's address `0xfee00000` lies the page of the ITS with
the register `GITS_TRANSLATER`. It is the only register in there. Those that control the ITS are in
another page, 64 KiB before it, which no device sees. The device is told to write the number 0 to `0xfee00040`. `domain_add`
refuses this page to the driver.

Is a driver able to cause an interrupt of somebody else? It can let its device write any number there.
But the ITS receives the number of the *device* together with each write, and that comes from the
hardware. It looks into the table of this device, which has one line. All other numbers are dropped.

```text
 the device writes 0 to 0xfee00040
   SMMU:   stream 0x0008 -> its tables -> physical 0x08090040   (page of the ITS)
   ITS:    device 0x0008, event 0 -> LPI 8193, for processor 0
   GIC:    interrupts processor 0, which reads 8193
   gic_take(): 8192 + 1 -> TRAP_DEVICE + 1
   from here on shared: interrupt_came() wakes the driver
```

`interrupt_address(n)` returns the address on both, and the device always writes 0. On x86-64 the line's number
is in the address, because we use Intel's interrupt remapping. On AArch64 the ITS adds it: it knows the device.

### 3. Registers of devices

On n16 we saw that KVM cannot imitate a device if the compiler chooses an unusual instruction
(`arch/aarch64/device.h`). So `arch/device.h` becomes a part of the agreement, and `lib/usb/xhci.c`,
`nucleus/device/device.c` and both units use `device_read()` and `device_write()`. On x86-64 they are the
plain accesses of today.

### 4. Order of memory

A driver writes an order into memory and then rings a bell, a register of the device. On x86-64 the
device sees both in this order. An Arm processor may let the bell overtake. `device_write()` for
AArch64 therefore begins with `dmb oshst`, and `device_read()` ends with `dmb oshld`. So no driver needs to
know about it. On both processors the compiler must keep the order as well, so both versions say that they touch
memory. The loops that read the rings use `__ATOMIC_ACQUIRE` already.

### 5. PCI

`boot->pci` comes from the table `MCFG`, as on x86-64. The firmware has given each device its address.
QEMU puts the configuration registers at 256 GiB, below the 512 GiB that `space_show_kernel()` allows.

## Steps

| # | Afterwards | Test |
|---|---|---|
| 1 | `arch/device.h`, both processors use it | all x86-64 tests |
| 2 | the nucleus finds the SMMU and switches it on; every device is refused | `usb=foreign` says so |
| 3 | the USB driver sees the controller, by looking and without interrupts | "the network is there" |
| 4 | interrupts through the ITS | `usb=count` |
| 5 | HTTP and JavaScript from the workstation | `arm_services` |
| 6 | settings and services survive | `arm_keeps` |
| 7 | the driver's program ends while its device works, again and again. `device.c` first forbids the device to read and write, as on x86-64 | `arm_driver_ends` |
| 8 | under KVM on n16 | by hand |

## Decisions

- **USB and not virtio.** A driver for QEMU's own network card would be shorter. It would also be a second
  driver that no computer needs. With USB everything above the nucleus is shared, and a real Arm
  computer has such a controller.
- **No device without an SMMU.** The rule of x86-64 stays: if there is no unit that limits a device, no
  program gets one.

## Risks

- QEMU 8.2 emulates only a part of the SMMU. Stage 2 came in version 8.1 and has to be asked for
  (`-global arm-smmuv3.stage=2`). If it does not work there, stage 1 with one more table is the way out.
- On a real computer several devices may share one SMMU stream, or none. `IORT` says so. We read only the
  simple case, and refuse the others.
