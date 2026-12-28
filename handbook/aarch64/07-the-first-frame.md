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

The board reader recognizes the UART, memory, PSCI and chosen
boot arguments. Only the console has a device page today. Inspect that
mapping with `python3 tools/aarch64/walk.py out/session/hang
0xffff800009000000` for the recorded PL011 at `0x09000000`. The following extension is still to build.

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

## How long is a millisecond?

In the [first run](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/qemu-tcg.txt)
the counter ran at 62,500,000 ticks per second. A millisecond
was 62,500 ticks. Read `CNTFRQ_EL0` in each VM and convert durations
using that frequency. CPU clock speed is a separate quantity. Timer
interrupts require an interrupt controller in a later lab.

## Try it

```sh
qemu-system-aarch64 -M virt,gic-version=3,dumpdtb=out/board.dtb \
    -cpu cortex-a72 -accel tcg -smp 1 -m 256M -nodefaults -nic none \
    -display none -monitor none -serial null
python3 -c 'b=open("out/board.dtb","rb").read(); print(b.count(b"virtio,mmio\0"))'
```

Counting strings is a quick observation. A driver must walk the nodes,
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
