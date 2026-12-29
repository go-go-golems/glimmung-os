# Porting Glimmung to AArch64

How much of an operating system can we build on an RTX Spark laptop or
DGX Spark while continuing to use Ubuntu? Start with the part that makes
failures understandable. A guest can have its own exception vectors,
translation tables, allocator and processes while the host
keeps the GPU, disks, charger and keyboard working.

Start with the [Arm lab commands](README.md#how-to-work-through-a-lab).
Use this guide to choose the next change after the guest tests work.
The [main handbook](../README.md) and
[project roadmap](../../ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/index.md)
remain the source of the milestones. This track has M1, M2, M3, M4, and
the drivers and storage of M5, in the simulator and under KVM.
The shared nucleus runs under QEMU TCG. See [the captured
boots](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt).
The first Arm monitor survives a nucleus crash and answers over serial.
The loader starts by UEFI, and the USB driver, HTTP and the store run behind
Arm's IOMMU. The full monitor holds and replaces the nucleus. A start without a
hypervisor remains open.

## 1. Two ways to run alongside Linux

| Environment | Who controls what | What it can settle |
|---|---|---|
| QEMU virt with TCG | QEMU translates guest Arm instructions in a Linux process | Repeatable software tests on x86-64 and Arm Linux |
| QEMU virt with KVM | Linux runs Arm virtual CPUs with hardware assistance on a capable Arm host. QEMU still presents the virtual board | Same tests on each host, memory ordering and two-CPU behavior |
| Virtual UEFI on virt | An Arm firmware image starts an EFI application inside a VM | Loader handoff, ACPI parsing and reset handling before touching hardware |
| Native UEFI | The machine starts Glimmung directly. Linux is absent for that boot | Real device discovery, memory ownership and physical power behavior |

Keep a host terminal and editor next to the VM. The guest gets 256 MiB
and one or two vCPUs. It can hang without taking the editor down. Hardware
virtualization cannot turn an x86 kernel into an Arm kernel. The Arm
guest still sees QEMU's devices. A native side-by-side arrangement in
which two kernels own different physical resources requires a partitioning
hypervisor and carefully divided interrupts, RAM and DMA. Avoid that
dependency for this port.

The first useful GPU experiment would be a bounded request to a Linux
service over a virtual serial channel. Start with a software echo, then a
fixed-size vector operation. Give each request a version, length, ID and
deadline. Have the host run CUDA and return bytes. Compare the result
with a CPU implementation and kill the worker halfway through a request.
Only add shared buffers after measuring the copies. The current guest has
no such channel or GPU driver. Keep the physical GPU with Linux.

## 2. How the same nucleus boots on Arm

The starting point for the source audit was
[143948a](https://github.com/go-go-golems/glimmung-os/tree/143948a91a06e250aded3868a790e13dff45c81f).
The previous F12 project demonstrated how the pieces worked together.
Keep Glimmung's smaller separation between boot, nucleus, monitor and
workstation. Bring later runtime behavior over with its tests. A port
of the old integrated kernel would entangle the first boot with devices
and services.

The loader calls [kernel_main](../../nucleus/main.c) with a physical
record. All of `nucleus/` is the same source on both architectures, except
`nucleus/x86_64` and `nucleus/aarch64`, which hold the check of the page tables
and the trials. What the processor has to provide is listed in
[arch/README.md](../../arch/README.md). [The memory chapter](02-which-memory-is-free.md)
walks through `trial=memory` and a boot that deliberately forgets a stack
page. [Chapter 9](09-watch-in-the-browser.md) compares `leak` and `tidy`
with the same event sequence as on the F12.

| Boundary in the current tree | Carry forward | Arm change |
|---|---|---|
| [Build](../../tools/build.sh) and [QEMU](../../tools/qemu.sh) | Separate loader, kernels, symbols and run files | Distinct target directories, Arm toolchain, virt, GICv3, AAVMF for the later firmware path |
| [ELF](../../lib/program/bundle.c) | Segment bounds, symbols and load validation | Done for programs: each nucleus accepts only `ELF_MACHINE`. The loader for kernels still knows x86-64 only |
| [Boot record](../../boot/bootinfo.h) | Physical ranges, exclusions, settings and run identity | New version, architecture tag, CPU identities, console description and counter frequency |
| [Startup](../../lib/kernel/start.c) | Validate the record and print build identity | Done: the same function, with PL011 behind `serial_start` |
| [Frames](../../nucleus/memory/frames.c) and [look](../../monitor/look.c) | Ownership rules and bounded reads | Arm checks the live map and the host can translate a dump. The monitor independently checks each page it reads |
| [Event ring](../../lib/kernel/events.h) | Record order, seals and dense processor slots | CNTVCT and CNTFRQ. Map MPIDR affinities to slots. Stress concurrency on real Arm |
| [Crash](../../boot/crash.h) and [layout](../../lib/kernel/layout.c) | Build ID, history and refusal of mismatched structures | The report is shared now. For a stored record, version the saved state and include architecture and concrete offsets in layout verification |
| [Monitor](../../monitor/nucleus.c) | Observe, stop, inspect and replace | Separate a cooperative request from a guaranteed stop. Acknowledge each CPU explicitly |

### From a single virtual board to a firmware handoff

[The boot record](../../boot/bootinfo.h) carries APIC IDs on x86.
The lab uses dense slots for Arm and keeps affinities in its own board
record. The console field holds the low virtual-board PL011 physical
address. For the next version, keep
a common prefix and use a tagged payload. Define the width, unit and
lifetime of every field. Give the loader responsibility for producing
one validated description from either the virtual device tree or Arm
UEFI tables.

- Use a 64-bit CPU identity separate from the small index in an event.
  Record the boot CPU first. Preserve sparse IDs and the high affinity
  field. Remove any need for a startup trampoline below 1 MiB on Arm.
- Carry the console kind, physical address, size and register access
  width. Permit no usable console. The RAM log must work on its own.
- Describe the counter in hertz. Store raw ticks and convert differences
  with overflow checks. Truncating ticks per millisecond loses precision.
- Record the physical memory map, reservations, device ranges and the
  translation regime. Keep firmware pointers with explicit lifetimes.
  Never pass borrowed memory back to the allocator.

In the raw Image protocol `x0` points at a DTB. At `kernel_main`
that same register points at Glimmung's physical boot record.
Those are two distinct entry points. Preserve the original DTB until
the loader has copied or reserved everything the nucleus needs.

### Two views, two checks

The temporary 39-bit lower view has one read-only executable block.
It exists only to keep fetching instructions while branching high.
Before the call into C at the high address, TTBR0 walks are disabled
and stale translations invalidated. TTBR1 uses a 48-bit address space
with 4 KiB pages, 2 MiB blocks and 32-bit physical outputs.

[The mapper](../../boot/virt/map.c) gives text read/execute permission,
constants read-only permission and data write permission without execute.
The direct alias of the text is read-only and execute-never. One guard
page is absent below each normal stack. PL011 and selected GIC pages
have Device mappings.
The 2 MiB block containing the DTB stays outside the direct map.

[The C walker](../../nucleus/aarch64/walk.c) starts with the live root and
checks every descriptor against the image boundaries, allowed ranges
and allocator. It counts covered pages after validating targets, so
a missing block cannot hide behind a correct-looking subset. Its table
pool is fixed and known independently of the record. The check happens
after `frames_start` has built the bitmap. The loader and initial map
remain trusted. A corrupt map that directs the bitmap into live storage
can fail earlier. This experiment tests boot consistency, not isolation
from an adversarial loader.

[The Python walker](../../tools/aarch64/walk.py) follows one virtual
address through a saved table dump. It checks each page of a requested
buffer against the ELF layout before using the translated addresses.
[Chapter 5](05-two-kernels.md) gives the instructions and actual bytes.

Before native boot, discover supported granules and physical address
sizes, handle multiple RAM banks and firmware reservations and define
cache maintenance on image replacement. The bitmap scales with the highest
physical page. Calculate that cost before using it on a sparse platform.
Do not install this raw VM Image in a physical boot partition.

### Which main fault tests run now?

| Main exercise | Arm demonstration |
|---|---|
| Breakpoint | Goes on after `brk #0x47`. Any other number stops the kernel |
| Null, constant, data and stack | Trigger translation, write-permission, execute-permission and guard faults. Check syndrome and symbolized instruction |
| Divide | AArch64 integer division by zero produces zero. Use an explicit undefined-instruction test for the synchronous fault path |
| Hang | Check a stopped PC externally. Damaged vectors remain untested |
| Neighbour | Stops at the absent 2 MiB block. CPU 1 reports the failed store and answers twice |

[Lab 3](03-when-an-instruction-fails.md) saves x0 through x30, the old
SP, ELR, SPSR, ESR and FAR before calling C. It interprets FAR only when
valid. TPIDR_EL1 and TPIDRRO_EL0 are reserved for entry. Programs run at EL0,
and their SIMD registers are saved when another one gets the processor. A fault
during a report writes one line and stops. Audit the x86 assembly in
[the history guard](../../monitor/aarch64/guard.S) before bringing up
SQLite. Build guarded recovery around the AArch64 calling convention.

## 3. What two processors can tell us

The [board reader](../../boot/virt/tree.c) accepts a narrow contract.
It expects the boot CPU first, one to four affinities, PSCI via HVC and
one contiguous range of GICv3 redistributors with a 128 KiB stride.
The lab checks the running CPU against the affinity in GICR_TYPER.
Only the first 4 KiB of the distributor, each redistributor and each
local interrupt register window are mapped. SGI targets require Aff0
below 16. This is a trusted QEMU device tree. Other topologies, multiple
redistributor regions, shared peripheral IRQs and MSI need separate work.

| Trial | Required observation | What this leaves open |
|---|---|---|
| [timer](07-the-first-frame.md) | PPI 27 waits behind the mask. Two deadlines yield exactly two IRQs and returns | Physical latency |
| [smp](05-two-kernels.md) | CPU_ON starts slot 1. Event 4 belongs to CPU 1, event 5 to CPU 0. The reply comes after the first return | Arbitrary concurrent producers |
| [masked](06-when-a-kernel-hangs.md) | CPU 1 reports SGI 1 pending. After 10 ms both slots are still empty | Guaranteed remote stop and recovery from uncooperative code |

The host compares stopped registers with separate interrupted snapshots.
Only one snapshot per CPU is retained. The event ring preserves both
timer entries. The two producers in the SGI experiment are deliberately
ordered. Test concurrent writes, wrap and suspension midway through a
record before using a live ring for recovery.

### What protects the second kernel?

The [two-kernel exercise](05-two-kernels.md) leaves the nucleus on
CPU 0. [partition.c](../../boot/virt/partition.c) places the second
boot record at the top of RAM, starts CPU 1 with its own raw image
and waits for readiness before the nucleus enters shared startup.
Only the boot code has access to both regions in the physical view.
The same nucleus binary runs with or without that second kernel.

[The monitor](../../monitor/observer/main.c) has a separate TTBR1,
a private writable page and a read-only, execute-never window on the
first 2 MiB of RAM. Its [reader](../../monitor/observer/look.c) accepts
only the linked nucleus range. The [build](../../tools/aarch64/build.py)
provides the expected symbol addresses and full build ID. A mismatched
ID fails before startup. This check detects a stale observer layout.
It makes no authenticity claim about either image.

A normal end or a fatal exception publishes a terminal word after the
last log and event stores. A paused writer that never publishes leaves
CPU 1 able to service a serial question without claiming a stable
snapshot. [The host](../../tools/aarch64/peer.py) compares both replies
with independent physical reads. The virtual UART is shared. These
trials take turns transmitting. Unexpected concurrent output could mix.
The boot handshake crosses the moment at which each processor switches its caches
on. The code cleans and invalidates what the manual demands, but QEMU has no
caches, so it shows nothing there. KVM on a Cortex-X925 does not either: it
caches all memory of the guest. That leaves the first start without a hypervisor.

KVM did find another mistake. The compiler had joined a register of the GIC
with the calculation of its address (`ldr w10, [x9, #12]!`). A hypervisor
cannot imitate a device for such an instruction. All registers of devices go
through [device.h](../../arch/aarch64/device.h) since then.

### What replacement needs

These were the open questions. [monitor/aarch64/others.c](../../monitor/aarch64/others.c)
answers them for the full monitor: the signal is an FIQ, the order is a word in the nucleus's
memory, and PSCI says whether a processor is off.

1. Give each request an identity and distinguish a live poll, a held
   context and a fully quiescent processor. The terminal word only
   publishes completed records. It does not surrender the CPU.
2. For a cooperative stop, save a resumable context and acknowledge the
   request after leaving all code and stacks that would be replaced.
   Hold a known image, inspect its PC, resume it and verify progress.
3. Repeat with IRQs masked. Keep the previous image and RAM intact if
   an acknowledgement is missing. A timeout cannot prove quiescence.
   Only after a successful handoff should the observer need a restricted
   write path, cache maintenance and a new start number. Both kernels
   run at EL1. A malicious remap or a DMA write requires a stronger
   boundary than either installed tree provides.

## 4. What to learn from Linux

Use Linux in three ways. Read the order of operations for a working
driver. Capture what Linux actually discovered. Turn each observation
into a small test for Glimmung. Keep a specification and a failure case
next to each driver. These are source navigation links into upstream
Linux **v6.12**, a fixed baseline. A vendor kernel can differ. Record
the exact kernel, package revision and firmware on each machine before
using its sources to explain an observation.

| Open these files together | Question for the port | First test |
|---|---|---|
| [arch/arm64/kernel/head.S](https://github.com/torvalds/linux/blob/v6.12/arch/arm64/kernel/head.S) and [arch/arm64/kernel/entry.S](https://github.com/torvalds/linux/blob/v6.12/arch/arm64/kernel/entry.S) | What state must exist before C or an exception? | Breakpoint at a known location, resume exactly once |
| [arch/arm64/mm/proc.S](https://github.com/torvalds/linux/blob/v6.12/arch/arm64/mm/proc.S) and [arch/arm64/mm/mmu.c](https://github.com/torvalds/linux/blob/v6.12/arch/arm64/mm/mmu.c) | When are table stores visible and which mappings survive the switch? | Protect code through every alias and fault on a guard page |
| [drivers/irqchip/irq-gic-v3.c](https://github.com/torvalds/linux/blob/v6.12/drivers/irqchip/irq-gic-v3.c) and [drivers/clocksource/arm_arch_timer.c](https://github.com/torvalds/linux/blob/v6.12/drivers/clocksource/arm_arch_timer.c) | How is a timer delivered to this CPU? | One tick, then no tick until rearmed |
| [arch/arm64/kernel/smp.c](https://github.com/torvalds/linux/blob/v6.12/arch/arm64/kernel/smp.c) and [drivers/firmware/psci/psci.c](https://github.com/torvalds/linux/blob/v6.12/drivers/firmware/psci/psci.c) | Which CPU ID and physical entry reach firmware? | Start a sparse secondary ID and reject duplicates |
| [drivers/tty/serial/amba-pl011.c](https://github.com/torvalds/linux/blob/v6.12/drivers/tty/serial/amba-pl011.c) | What do access width and transmit flags imply? | Correct output with polling and a missing-console case |
| [drivers/acpi/arm64/iort.c](https://github.com/torvalds/linux/blob/v6.12/drivers/acpi/arm64/iort.c) and [drivers/iommu/arm/arm-smmu-v3/arm-smmu-v3.c](https://github.com/torvalds/linux/blob/v6.12/drivers/iommu/arm/arm-smmu-v3/arm-smmu-v3.c) | Which requester reaches which translation unit? | Resolve one PCI device offline before enabling DMA |
| [drivers/virtio/virtio_mmio.c](https://github.com/torvalds/linux/blob/v6.12/drivers/virtio/virtio_mmio.c) and [drivers/virtio/virtio_ring.c](https://github.com/torvalds/linux/blob/v6.12/drivers/virtio/virtio_ring.c) | Which memory changes ownership at publication and completion? | Reject malformed buffer lengths and replay indices across wrap |
| [drivers/acpi/cppc_acpi.c](https://github.com/torvalds/linux/blob/v6.12/drivers/acpi/cppc_acpi.c) and [drivers/cpufreq/cppc_cpufreq.c](https://github.com/torvalds/linux/blob/v6.12/drivers/cpufreq/cppc_cpufreq.c) | Is there a standard ACPI performance interface here? | Compare advertised capabilities and measured counter deltas if present |
| [drivers/firmware/arm_ffa/driver.c](https://github.com/torvalds/linux/blob/v6.12/drivers/firmware/arm_ffa/driver.c) | Where does the standard FF-A transport end? | Inventory endpoints and compare the downstream driver separately |

For the actual three-cell interrupt specifier, read the
[timer binding](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/timer/arm,arch_timer.yaml)
beside the [GICv3 binding](https://github.com/torvalds/linux/blob/v6.12/Documentation/devicetree/bindings/interrupt-controller/arm,gic-v3.yaml).
Compare [register offsets](https://github.com/torvalds/linux/blob/v6.12/include/linux/irqchip/arm-gic-v3.h)
with [gic.c](../../arch/aarch64/gic.c), then [PSCI function IDs](https://github.com/torvalds/linux/blob/v6.12/include/uapi/linux/psci.h)
with [two.c](../../nucleus/aarch64/two.c). The guest uses its own small
drivers. These are references for checking ordering and encodings.

Linux's internal driver interfaces, scheduler, memory allocator and device
model bring their own dependencies. Use the specifications to implement
the small contracts Glimmung needs. Check the SPDX header of any file
before taking implementation text. The [Linux licensing
rules](https://docs.kernel.org/process/license-rules.html) distinguish
kernel code from userspace API definitions. This lab adds no Linux code.

## 5. Move through UEFI before trying either machine

In a disposable VM, replace the raw image entry with AArch64 EDK II
firmware and an EFI application named `EFI/BOOT/BOOTAA64.EFI`. Use a
private copy of the VM's variable store. The
[UEFI processor binding](https://uefi.org/specs/UEFI/2.11/02_Overview.html)
and [boot manager](https://uefi.org/specs/UEFI/2.11/03_Boot_Manager.html)
specify the interface and file name. Do not inherit x86 `ms_abi`, `cli`,
CR3 switching, jump registers or hand-coded low-memory startup.

Start by returning to firmware with a report. Read the memory map and
ACPI configuration pointer, validate bounds and checksums and print the
current exception level. Check the serial interface or framebuffer before
depending on either for recovery. In a later VM run, allocate all
handoff data, refresh the memory-map key immediately before
`ExitBootServices` and handle a changed key. No boot-service calls after
success. Preserve runtime descriptors if implementing runtime services.

Extend [boot/acpi.c](../../boot/acpi.c) carefully. Check every pointer
against a known readable range before following it. Bound lengths before
summing bytes. Start with the ACPI 2.0+ RSDP and XSDT. A table named
`APIC` on Arm can describe GIC components. Decoding it as x86 local APICs
will give the wrong topology.

| Table | First useful facts | Error to catch |
|---|---|---|
| FACP (FADT) | ARM_BOOT_ARCH at byte 129, PSCI availability and HVC/SMC | Assuming the VM conduit applies on hardware |
| APIC (MADT) | Enabled GICC entries, MPIDR, GICD, GICR ranges and ITS | Truncating high affinity bits or using per-CPU GICR bases when ranges are present |
| GTDT | Nonsecure and virtual EL1 timer interrupts and flags | Hard-coded virtual board interrupts |
| SPCR, DBG2 | Interface, address space, width, possible debug port | Treating a table as proof of an accessible connector |
| PPTT | Processor and cache relationships | Inferring topology from the order CPUs appeared |
| MCFG and ACPI resources | PCI segments, bus ranges, root bridge windows | Assuming segment zero and a single base |
| IORT | DMA remapping, stream and interrupt routing relationships | Allowing devices to DMA before understanding isolation |

Read [ACPI 6.6 chapter 5](https://uefi.org/specs/ACPI/6.6/05_ACPI_Software_Programming_Model.html),
[SPCR](https://learn.microsoft.com/en-us/windows-hardware/drivers/bringup/serial-port-console-redirection-table)
and [Linux's Arm ACPI usage](https://docs.kernel.org/arch/arm64/acpi_object_usage.html).
The [host inventory](../../tools/aarch64/hostcheck.py) checks headers
for the eight named tables. It decodes selected FACP, APIC, GTDT, SPCR
and MCFG fields. It does not resolve IORT paths or execute AML.

## 6. Two physical targets, two sets of evidence

Use a directory per computer. From a normal shell run the commands in
[the Arm handbook](README.md#tools). Record whether a forced KVM run
actually finishes. An API version from `/dev/kvm` alone cannot demonstrate
a working virtual interrupt controller. Check access as the user who
runs QEMU. A missing or restricted ACPI file is unknown.

If you already have uncompressed table files named `APIC`, `FACP` and so
on, point `python3 tools/aarch64/hostcheck.py --tables DIR` at the copies.
If Linux restricts these reads, after reviewing the script you can collect
only that part with additional privileges.

```sh
sudo /usr/bin/python3 -I tools/aarch64/hostcheck.py \
    --tables /sys/firmware/acpi/tables >out/tables.json
```

The report contains hardware details and physical addresses. Review before
sharing. No machine-specific dump belongs in this public walkthrough.

- **RTX Spark laptop, including the N16.** Keep EC, charging, thermal and
  GPU control with Ubuntu. Compare the installed downstream kernel with
  the upstream baseline. Look for `drivers/platform/arm64/nvidia-ffa-ec.c`
  in the matching Ubuntu source. Follow a read-only report from the ACPI
  method through its operation region and transport. An AML literal or
  VM event cannot establish that a physical EC transaction happened.
- **DGX Spark GB10.** Collect its own FADT, MADT, timer and I/O topology.
  Confirm the available recovery console independently. Start with the
  same guest tests and a small host CUDA service. Laptop controller
  assumptions do not transfer to the desktop.

Canonical documents [different platform defaults](https://ubuntu.com/docs/nvidia-workstation/explanation/dgx-desktop-defaults/)
and [enablement packages](https://ubuntu.com/docs/nvidia-workstation/reference/hardware-enablement/).
See also [NVIDIA's DGX Spark overview](https://docs.nvidia.com/dgx/dgx-spark/system-overview.html).
Neither product name establishes the KVM state of a particular installation.

Before a standalone trial, demonstrate recovery to the existing OS, a
usable output path and a return-to-firmware inventory on that machine.
Start with an approved removable EFI application and no disk writes.
Keep ownership of physical DMA, graphics, suspend and power changes out
of the first boot. Until measured, native behavior on each system is open.
