# Porting Glimmung to AArch64

How much of an operating system can we build on an RTX Spark laptop or
DGX Spark while continuing to use Ubuntu? Start with the part that makes
failures understandable. A guest can have its own exception vectors,
translation tables, allocator and eventually processes while the host
keeps the GPU, disks, charger and keyboard working.

Start with the [Arm lab commands](README.md#how-to-work-through-a-lab).
Use this guide to choose the next change after the four runs work.
The [main handbook](../README.md) and
[project roadmap](../../ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/index.md)
remain the source of the milestones. This track exercises M1 and M2.
We have not booted the full nucleus, monitor or an Arm UEFI application.

## 1. Two ways to run alongside Linux

| Environment | Who controls what | What it can settle |
|---|---|---|
| QEMU virt with TCG | QEMU translates guest Arm instructions in a Linux process | Repeatable software tests on x86-64 and Arm Linux |
| QEMU virt with KVM | Linux runs Arm virtual CPUs with hardware assistance on a capable Arm host. QEMU still presents the virtual board | Same tests on each host, memory ordering and later multi-CPU behavior |
| Virtual UEFI on virt | An Arm firmware image starts an EFI application inside a VM | Loader handoff, ACPI parsing and reset handling before touching hardware |
| Native UEFI | The machine starts Glimmung directly. Linux is absent for that boot | Real device discovery, memory ownership and physical power behavior |

Keep a host terminal and editor next to the VM. The guest gets one
vCPU and 256 MiB. It can hang without taking the editor down. Hardware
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

## 2. From the lab to the same nucleus

The starting point for the source audit was
[143948a](https://github.com/go-go-golems/glimmung-os/tree/143948a91a06e250aded3868a790e13dff45c81f).
The previous F12 project demonstrated how the pieces worked together.
Keep Glimmung's smaller separation between boot, nucleus, monitor and
workstation. Bring later runtime behavior over with its tests. A port
of the old integrated kernel would entangle the first boot with devices
and services.

The first useful integration test is a normal call to
[kernel_main](../../nucleus/main.c) on both architectures. On Arm, arrange
for `kernel_start` to consume a real record, then run `trial=memory`,
`trial=leak` and `trial=tidy`. Make a corrupted reservation fail before
the memory trial writes its first frame.

| Boundary in the current tree | Carry forward | Arm change |
|---|---|---|
| [Build](../../tools/build.sh) and [QEMU](../../tools/qemu.sh) | Separate loader, kernels, symbols and run files | Distinct target directories, Arm toolchain, virt, GICv3, AAVMF for the later firmware path |
| [ELF](../../boot/image.c#L13-L21) | Segment bounds, symbols and load validation | Check the selected target. x86-64 machine 62 and AArch64 183 are different. Reject cross-loading in both directions |
| [Boot record](../../boot/bootinfo.h) | Physical ranges, exclusions, settings and run identity | New version, architecture tag, CPU identities, console description and counter frequency |
| [Startup](../../lib/kernel/start.c) | Validate the record and print build identity | Drop COM1 fallback on Arm, select the right vectors and switch translation tables safely |
| [Frames](../../nucleus/memory/frames.c) and [look](../../monitor/look.c) | Ownership rules and bounded reads | Implement Arm translation and independent checks of tables, blocks, pages and permissions |
| [Event ring](../../lib/kernel/events.h) | Record order, seals and dense processor slots | CNTVCT and CNTFRQ. Map MPIDR affinities to slots. Stress concurrency on real Arm |
| [Crash](../../boot/crash.h) and [layout](../../lib/kernel/layout.c) | Build ID, history and refusal of mismatched structures | Version the saved state and include architecture and concrete offsets in layout verification |
| [Monitor](../../monitor/nucleus.c) | Observe, stop, inspect and replace | Separate a cooperative request from a guaranteed stop. Acknowledge each CPU explicitly |

### Define the handoff once

[Boot record v4](../../boot/bootinfo.h#L105-L143) names APIC IDs, a
port number and the x86 calling convention. For the next version, keep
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

In the raw Image protocol `x0` points at a DTB. In the proposed
loader-to-nucleus protocol `x0` will point at Glimmung's boot record.
Those are two distinct entry points. Preserve the original DTB until
the loader has copied or reserved everything the nucleus needs.

### Replace the temporary memory policy

The lab uses a 39-bit input range, TTBR0, a 4 KiB granule, 2 MiB blocks
and 32-bit physical output addresses. RAM is writable and executable.
These choices only cover this VM and its deliberate test. Do not use
the lab image for native boot.

For the nucleus, check the supported granule and physical address size.
Build an upper-half kernel map and a separate direct map of eligible
RAM. Give code read/execute permission, constants read-only permission
and writable data no execute permission. Check aliases too. A writable
alias of a code page defeats its primary mapping. Keep a guard below
each stack. Map device registers as Device memory. Respect firmware
reservations, shareability, translation invalidation and instruction
cache maintenance when loading new code.

Test a pure walker against byte fixtures before making it read live
tables. Include a 2 MiB block, a 4 KiB page, invalid descriptors,
an output outside known RAM and an excluded frame hidden inside a block.
The monitor must survive damaged tables. The allocator's present bitmap
scales with the highest page number. On a sparse map calculate the cost
before deciding whether to index each RAM range separately.

### Get back to the main fault tests

| Main exercise | Arm demonstration |
|---|---|
| Breakpoint | Recover only from a registered BRK site. The lab already does this |
| Null, constant, data and stack | Trigger translation, write-permission, execute-permission and guard faults. Check syndrome and symbolized instruction |
| Divide | AArch64 integer division by zero produces zero. Use an explicit undefined-instruction test for the synchronous fault path |
| Hang or damaged vectors | Verify a stopped PC externally. Preserve an honest failure when only cooperative stop is available |
| Neighbour | Keep the monitor's pages out of the nucleus map. Exercise violations only in a disposable guest |

Save x0 through x30, the interrupted SP, ELR, SPSR, ESR and valid FAR
before calling C. Preserve any additional state the kernel permits.
Compile early code without SIMD. Audit the x86 assembly in
[the history guard](../../monitor/history/guard.S) before bringing up
SQLite. Build guarded recovery around the AArch64 calling convention.

## 3. Add interrupts, then a second CPU

1. Parse the virtual GIC distributor, redistributors and timer interrupt
   from the DTB. Start the architected virtual timer on one CPU. Require
   exactly one interrupt, acknowledgement and return to the interrupted
   code before enabling periodic delivery.
2. Use the advertised PSCI conduit. Give CPU 1 a dedicated stack, vector
   base and startup argument. Verify its affinity, then exchange a message
   via a software-generated interrupt. Deliberately withhold a reply.
3. Publish saved registers before the stopped flag. Verify the reader
   with acquire ordering. Test ring wrap and a producer suspended midway
   through a record. The current single-CPU seal check cannot settle
   visibility with concurrent writers.
4. A masked CPU may ignore a normal SGI. PSCI CPU_OFF is requested by
   the calling CPU. Never reclaim pages on the strength of a timeout.
   For the VM use QMP as the independent observer. For a native design
   test a watchdog or a separately privileged EL2 monitor only after
   establishing which level firmware grants. Nested virtualization is
   unnecessary for the current lab.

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
  same four guest tests and a small host CUDA service. Laptop controller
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
