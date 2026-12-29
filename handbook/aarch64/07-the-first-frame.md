# Lab 7 · The first frame from outside

[Arm handbook](README.md) · [Main lab 7](../07-the-first-frame.md) · [Previous](06-when-a-kernel-hangs.md) · [Next](08-ask-from-another-computer.md)

The virtual computer describes 32 transports and has no network card.
What exactly have we discovered? That distinction comes before the first
Ethernet frame.

## What you will see

The exercise below found 32 occurrences of `virtio,mmio` on QEMU 10.0.13
with `-nic none`. No packet was sent or received.

## What you need to know

[Main lab 7](../07-the-first-frame.md) discovers a USB controller and
an Ethernet adapter. Keep its questions about queue ownership and when a
buffer can be used again. In a VM we can first work on virtio-net.
A transport provides registers that let the guest discover and operate a
device. A transport can have no device attached.

## Building it

The [board reader](../../boot/virt/tree.c) recognizes PL011, RAM,
PSCI, CPUs, GICv3, the virtual timer and the chosen boot arguments.
The console and selected interrupt controller registers have Device
mappings. We can exercise interrupts before adding a network driver.
To reach the first packet, the following work remains.

1. Collect the `reg` and interrupt properties of every `virtio,mmio` node.
   Validate ranges and map registers as device memory. Read the magic,
   version and device ID. Skip ID zero. Look for the network device ID 1.
2. Negotiate a modern interface and only the features implemented by this
   driver. Start with split queues and polling. Keep the descriptor table,
   available ring, used ring and data buffers in guest-owned RAM.
3. Publish a receive buffer, order descriptor writes before the available
   index, then notify as required. Wait for a used entry and order reads
   before touching the buffer. Validate the index and length.
4. Remove the negotiated virtio network header. Only then interpret the
   destination, source and type of the Ethernet frame. Compare the bytes
   with a packet captured from an isolated QEMU test link.

The [monitor](../../monitor/observer/main.c) already receives single
bytes by polling PL011. It needs neither interrupts nor a network
driver to answer [lab 8](08-ask-from-another-computer.md). The
nucleus uses the UART first. These trials arrange for only one
writer at a time.

## How long is a millisecond?

In the [timer run](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt)
the counter ran at 62,500,000 ticks per second. A millisecond
was 62,500 ticks. Read `CNTFRQ_EL0` in each VM and convert durations
using that frequency. CPU clock speed is a separate quantity. The
third timer interrupt in this device tree has three cells, `1 11 4`.
That describes a private peripheral interrupt (PPI) with relative
number 11 and a high level trigger. Add 16 for interrupt ID 27.

[gic.c](../../arch/aarch64/gic.c) sets up the distributor, brings the
local redistributor out of sleep, assigns Group 1 and enables the CPU
interface. The driver writes the deadline to `CNTV_CVAL_EL0`. With IRQs
masked the timer asserts but the event count stays zero. On unmask the
handler reads `ICC_IAR1_EL1`, disables the timer to remove the source,
records an event and writes `ICC_EOIR1_EL1`. It returns to the same PC.

```text
timer: pending while masked, count=0
timer: IRQ 1 deadline=1704593 fired=1748430 returned
timer: IRQ 2 deadline=2047987 fired=2052365 returned
```

These are counter ticks. The first interrupt was deliberately held.
The second test rearmed the timer for another 125,000 ticks, or 2 ms.
Each delivery must occur at or after its deadline and stay quiet for
another interval. A duplicate fails the trial. The nucleus uses
the same timer to end a program's turn ([Programs on Arm](programs.md)). Software emulation cannot predict physical interrupt latency.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test timer
python3 tools/aarch64/walk.py out/session/timer 0xffff800008000000
python3 tools/aarch64/walk.py out/session/smp 0xffff8000080c0000
qemu-system-aarch64 -M virt,gic-version=3,dumpdtb=out/board.dtb \
    -cpu cortex-a72 -accel tcg -smp 2 -m 256M -nodefaults -nic none \
    -display none -monitor none -serial null
python3 -c 'b=open("out/board.dtb","rb").read(); print(b.count(b"virtio,mmio\0"))'
```

The two translations reach the distributor and the second CPU's
redistributor. Counting strings is a quick observation. A driver must walk the nodes,
validate their properties, and read the registers.

## Questions

1. Can the driver reuse a receive buffer once it has notified the device?
2. Does the virtual transport describe the N16's physical network chip?

## How we know

[QEMU virt](https://www.qemu.org/docs/master/system/arm/virt.html)
describes the available transports. Read sections 2, 4.2 and 5.1 of
[Virtio 1.2](https://docs.oasis-open.org/virtio/virtio/v1.2/virtio-v1.2.html)
for queue, register and network formats.

## Answers

1. No. The device may still own the buffer. Wait for a valid completion.
2. No. It describes the VM. A physical controller has its own discovery,
   interrupt and DMA requirements.
