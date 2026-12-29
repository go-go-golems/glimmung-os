# Lab 7: USB network adapter

So far our machine only talks through a log. In lab 6 the orders for the
monitor stood in a file on the card, and each new order needed a restart. A
developer wants to ask from another computer, so the monitor needs a network.

In this lab, you will learn:

- how to find a device on the PCI bus, and how to reach its registers
- how a device reads and writes memory by itself (DMA)
- how a driver and a USB controller exchange work through rings in memory
- how to set up a USB device, here a network adapter
- how to read an Ethernet frame, byte by byte
- how to measure the speed of the processor's clock

## Expected output

```text
$ KEEP=1 WAIT=60 PROCESSORS=2 tools/qemu.sh monitor=on &
...
monitor: a network adapter, 40:54:00:12:34:56

$ curl -m 2 http://$(cat out/run/main/address)/
monitor: a frame of 60 bytes
monitor:   ff ff ff ff ff ff 52 55 0a 00 02 02 08 06
monitor:   00 01 08 00 06 04 00 01 52 55 0a 00 02 02
monitor:   0a 00 02 02 00 00 00 00 00 00 0a 00 02 0f
```

`curl` gets no answer. Answering is the subject of lab 8. But these 60 bytes
were made outside of the machine, and at the end of this lab you know what each
of them says.

## Background

### USB and our own driver

The laptop has no socket for a network cable. A cable is plugged into an
adapter, and the adapter into a USB socket. Wireless would need a large driver,
and firmware from the manufacturer.

The nucleus will get a USB driver as well, much later, in a program outside of
it. The monitor cannot use that one. It has to work exactly when everything else
does not. So it has a small one, which knows a single kind of device.

### Finding the controller (PCI)

Devices inside of a PC are connected to the PCI bus. Each has 4096 bytes of
**configuration registers**. They say who made it, what kind of device it is,
and at which address its other registers are. All of them lie side by side in
the address space, for bus 0 like this:

```text
address = start + device * 8 * 4096 + function * 4096
```

One device can have up to 8 functions, which behave like devices of their own.
The firmware knows the start and writes it into a table with the name `MCFG`,
beside the table of processors from lab 5. The loader reads it and passes it on
in the boot record, in the new field `pci`. The specification of this table is
only for members of the PCI group. Its layout is also in the
[source of the firmware EDK II](https://github.com/tianocore/edk2/blob/master/MdePkg/Include/IndustryStandard/MemoryMappedConfigurationSpaceAccessTable.h).

In the simulator the start is `e0000000`. The USB controller is device 2, so its
registers begin at `e0000000 + 2 * 8 * 4096 = e0010000`. They say:

| Offset | Value | Meaning |
|---|---|---|
| `00` | `000d1b36` | made by `1b36`, model `000d` |
| `08` | `0c033001` | kind `0c0330`: a USB controller of the design xHCI. Revision 1 |
| `10` | `00000004` | the low half of an address. Bits 1 and 2 say: it has 64 bits |
| `14` | `00000070` | the high half |

So the controller's own registers are at `7000000000`. This is no memory. A
write to such an address makes the device do something, and a read can give
another value each time. The processor must not keep a copy in its cache. Two
bits in the page table entry forbid that, `MAP_DEVICE`
([Intel manual, volume 3A, table 14-12](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3657): 1 and 1 selects PAT3, which is
"uncacheable").

### DMA

The simplest device would have a register for each byte that arrives. At 1
Gbit/s that is a byte every 8 nanoseconds, and the processor would do nothing
else. So controllers read and write memory themselves. We write an order into
memory, "fetch up to 2048 bytes and put them at this address", and look later
whether it is done.

The controller uses physical addresses. Page tables are the processor's
business, and the controller knows nothing of them. A wrong address in an order
overwrites whatever is there, also in the nucleus, and no trap occurs. (There is
a unit that can restrict devices, the IOMMU. We do not use it yet.)

### Transfer rings

Orders come one after the other, often faster than the controller executes them.
They need a queue. Two parties work on it at the same time, and they have
nothing in common but memory.

The queue is one page with 256 places of 16 bytes, a **ring**: behind the last
place it goes on at the first
([xHCI specification, section 4.9.2](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=152)).
We write orders into one ring. The controller writes **events** into another
one, and each event names the order that it is about by its address.

![Two rings in memory after the first question. The addresses are from a real run. Events from before it are left out.](pictures/07-rings.svg)

How does the controller know which orders are new? Each has a mark, bit 0 of its
last word, the **cycle bit**. At the beginning the memory is zero, and new
orders have a 1. The controller reads on as long as it finds a 1. When we come
to the end, the last place sends the controller back to the first and tells it:
from now on, 0 is new. All places have a 1 at that time, from the first round,
so it stops exactly where we have stopped.

The mark is in the last word for a reason:

```c monitor/usb/xhci.c:72
static void hand_over(struct ring *r, struct order *o, u32 word3) {
    __atomic_store_n(&o->word[3], (word3 & ~1u) | r->cycle, __ATOMIC_RELEASE);
}
```

The controller may look at any moment. If it sees the mark, the other three
words have to be there. This is the rule of lab 6 again: write the contents
first, then the word that says that they are there.

One thing is missing. The controller does not look into memory all the time. We
wake it with a write to one of its registers, its **doorbell**
([section 5.6](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=394)). There is one for each device, and the value says which
of its rings has something new.

### Example: first control transfer

Every USB device has to answer some questions about itself, whoever made it.
They go to its **endpoint** 0. An endpoint is a numbered place in a device where
data goes in or comes out. The first question is always: "Describe yourself, in
8 bytes." It has 8 bytes itself (USB 2.0, section 9.3, in the archive [USB 2.0
Specification](https://www.usb.org/document-library/usb-20-specification)):

| Bytes | Name | Meaning |
|---|---|---|
| `80` | type | the answer comes to us; a standard question; to the whole device |
| `06` | request | give a description |
| `00 01` | value | kind 1, the device; number 0. The low byte comes first |
| `00 00` | index | not used here |
| `08 00` | length | 8 bytes, please |

Such a question needs three orders
([section 4.11.2.2](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=191)):
the question, room for the answer, and the end. `device_ask()` wrote these
into the ring of endpoint 0:

```text
address  word 0   word 1   word 2   word 3
8fd9000  01000680 00080000 00000008 00030841   the question itself
8fd9010  08fd8000 00000000 00000008 00010c21   8 bytes to 8fd8000
8fd9020  00000000 00000000 00000000 00001021   the end
```

You find the question in the first two words, `80 06 00 01 00 00 08 00`, if you
read each word from its lowest byte on. In word 3, bits 10 to 15 are the kind of
order: 2, 3 and 4. Bit 5 says: write an event when it is done. Bit 0 is the
mark.

The controller answered in the ring of events:

```text
word 0   word 1   word 2   word 3
08fd9010 00000000 01000000 01018001
08fd9020 00000000 01000000 01018001
```

Words 0 and 1 are the address of the order. The highest byte of word 2 is
the **completion code**, and 1 means success
([table 6-90](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=465)).
The rest of word 2 says how many bytes were *not* transferred: none. And at
`8fd8000` there is now:

```text
12 01 00 02 02 00 00 40
```

The description has `12`, that is 18 bytes, it is of kind 1, and the device
follows USB version `02.00`. The last byte is what we wanted: this device sends
at most `40`, that is 64 bytes in one packet at endpoint 0. The controller has
to know this number for every longer question. That is why the first one asks
for 8 bytes only. Every device can do that much.

The same again as a sequence:

```mermaid One question to a USB device. Memory is the only place where we and the controller meet.
sequenceDiagram
    participant M as Monitor
    participant R as Memory
    participant C as USB controller
    participant A as Adapter
    M->>R: three orders, the mark last
    M->>C: doorbell of slot 1: endpoint 0 has something
    C->>R: read the orders
    C->>A: 80 06 00 01 00 00 08 00
    A->>C: 12 01 00 02 02 00 00 40
    C->>R: the 8 bytes to 8fd8000
    C->>R: two events
    M->>R: look: are there events with a new mark?
    M->>C: I have read up to here
```

We have no interrupts. The monitor looks at the ring of events in its loop. A
device that interrupts us would need a table of traps that is always in order,
and the monitor should depend on as little as possible.

### Device setup

The controller must know a device before it transfers anything for it. In USB
this needs an exact order of steps ([section
4.3](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=71)):

1. **Socket.** A register for each socket says whether something is plugged in
   ([section 5.4.8](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=369)). A reset of the socket makes the new device listen.
   There must never be two devices at a time that have been reset and have no
   address yet, because both would answer to address 0.
2. **Slot.** We give the controller an order, `ORDER_ENABLE_SLOT`, in a ring
   that is only for orders to itself. It answers with a number, the **slot**.
   From now on this is the device's name between us and the controller.
3. **Address.** We describe the device in memory: which socket, which speed,
   where the ring of its endpoint 0 is. With `ORDER_ADDRESS_DEVICE` the
   controller gives it an address.
4. **Questions.** Now endpoint 0 works.

A hub is a device with sockets of its own. Behind it the same steps happen
again, only that we ask the hub with `device_ask()` where we would otherwise
read a register. `look_at()` calls `look_behind()`, and that one calls
`look_at()` for each socket. The way to a device is written down as one digit
for each hub, the `route`.

### Configurations

A device can offer several **configurations**, and we choose one of them. Each
is described by a list. Every entry begins with its length and its kind, so a
reader can skip what it does not know. This is the second configuration of our
simulated adapter, 80 bytes:

```text
09 02 50 00 02 01 07 c0 32               configuration: 80 bytes, 2 interfaces, its number is 1
09 04 00 00 01 02 06 00 05               interface 0: kind 02 06, controls an Ethernet adapter
05 24 00 10 01                             version 1.10
05 24 06 00 01                             interface 1 has the data
0d 24 0f 03 00 00 00 00 ea 05 00 00 00     its address is in text 3; frames of 1514 bytes
07 05 81 03 10 00 20                       endpoint 81: messages. We do not use it
09 04 01 00 00 0a 00 00 00               interface 1, setting 0: no endpoints
09 04 01 01 02 0a 00 00 04               interface 1, setting 1: two endpoints
07 05 82 02 40 00 00                       endpoint 82: from the adapter, 64 bytes per packet
07 05 02 02 40 00 00                       endpoint 02: to the adapter
```

`02 06` is the **Ethernet Control Model**, a standard: one transfer is one
Ethernet frame, nothing else ([USB Class Definitions for Communication
Devices](https://www.usb.org/document-library/class-definitions-communication-devices-12),
file `ECM120.pdf`, sections 3.3.1 and 5.4). An adapter that knows it needs no
driver from its maker.

The *first* configuration of the same adapter has the kind `02 02`. It is for
Windows, with a protocol of Microsoft. The adapters that we have for the laptop
do the same: one has the standard in its second configuration, another in its
third. Whoever only looks at the first finds no adapter.

We choose a configuration by the number in its sixth byte, not by its place in
the order. Here the second one has the number 1, and the first one has 2. The
request is `00 09 01 00 00 00 00 00`: set configuration 1. The setting of an
interface is chosen in the same way: `01 0b 01 00 01 00 00 00`, setting 1 for
interface 1.

Setting 0 has no endpoints, so an adapter is silent until somebody chooses
setting 1. This is easily forgotten, and the result is an adapter that accepts
every order and never sends anything.

### Ethernet frame format

Now read the 42 bytes from the beginning. The first 14 are the head of every
**Ethernet frame**:

| Bytes | Meaning |
|---|---|
| `ff ff ff ff ff ff` | to everybody |
| `52 55 0a 00 02 02` | from the adapter of the computer that asks |
| `08 06` | the content is an ARP message |

And ARP ([RFC 826](https://www.rfc-editor.org/rfc/rfc826.html)) asks for the
adapter that has a certain IP address:

| Bytes | Meaning |
|---|---|
| `00 01` `08 00` | about Ethernet and IP |
| `06` `04` | their addresses have 6 and 4 bytes |
| `00 01` | this is a question |
| `52 55 0a 00 02 02` `0a 00 02 02` | I have this adapter and the address 10.0.2.2 |
| `00 00 00 00 00 00` `0a 00 02 0f` | who has 10.0.2.15? |

`curl` wanted to connect to 10.0.2.15. Before that, its computer has to know the
adapter. Up to 60 bytes the frame is filled with zeros, because a shorter one is
not allowed.

## Implementation

**Given** by `tools/lab 7 FOLDER`: the headers, the tests and the new
`tools/qemu.sh`, which plugs in an adapter.

**You write** about 800 lines, more than a quarter of them in
`monitor/usb/device.c`. If that is too much at once, take the part about hubs
from us, from the line "hubs" to `look_behind()`:

```sh
git show lab-07:monitor/usb/device.c
```

The simulator needs it only with `BEHIND_HUB=1`. After each step, print
something and look at it.

### Step 1: Find the controller

`acpi_pci()` reads the table, and the loader fills in `pci`. `pci_find()` goes
through 32 devices with 8 functions. Where nothing is, all bits are 1.

Note the device in `kept_devices` of the boot record *before* the nucleus
starts. From this list it learns what it must leave alone. As always, it does
not learn why.

Print what is at offsets `0`, `8`, `10` and `14`, and run
`PROCESSORS=2 tools/qemu.sh monitor=on`. Compare with the table above.

### Step 2: Start the controller

The firmware has used the controller already, for the card in a USB reader or
for a keyboard. It is running, and its rings lie in memory that no longer
belongs to it. The order is ([section
4.2](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=68)):

1. Tell the firmware that we take over, and wait until it agrees
   ([sections 4.22.1](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=307) and [7.1.1](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=478)).
2. Stop, reset, wait until it is ready.
3. Give it our memory: the list of devices, the ring for orders, the ring for
   events, and some pages that it wants for itself ([section 4.20](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=304)).
4. Run.

Afterwards print the register of each socket. With one adapter, seven sockets
have `000202a0` and one has `000206e1`. Bit 0 is "something is plugged in", and
bits 10 to 13 are the speed: 1, that is 12 Mbit/s. Bit 1, "enabled", is still 0,
because the socket needs its reset.

### Step 3: Commands and events

Write `ring_start()`, `ring_order()` and `usb_look()`, then `usb_command()`. The
first order is `ORDER_ENABLE_SLOT`. It has no arguments and does not need a
device. If code 1 and slot 1 come back, both rings and the doorbell work, and
you have the hardest part behind you.

### Step 4: Control transfers

`introduce()` and `device_ask()`. Print the answer to the first question. You
know it already.

A device may refuse a question that it does not know. Then the endpoint stands
still, code 6, and every further order in its ring waits forever. Two commands
put it in order again. `ORDER_RESET_ENDPOINT` says that we have seen it, and
`ORDER_SET_NEXT` says at which place in the ring to go on, with the mark in bit
0 ([section 4.6.8](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=114)). `device_ask()`
sends both and returns -1.

### Step 5: Network adapter

`understand()` reads the list above. Trust nothing in it. The device wrote it,
and it is input from outside: an entry can be longer than what is left, or have
the length 0.

Then choose the configuration and the setting, open the two endpoints, and give
the controller 64 buffers *before* anything arrives. A frame that finds no
buffer is lost. `ethernet_receive()` lends one buffer to its caller and gives it
back at the next call.

### Step 6: Error handling

There are many ways to fail here: the plug is pulled, the adapter hangs, a
transfer ends with an error. We have one answer to all of them. Reset the
controller and begin at step 2, at most once a second, in the same memory. This
also handles the case that nothing is plugged in yet. A driver for a finished
system would not do that, because every other device at the same controller is
reset, too. We have only one.

How do we notice that the plug was pulled? On paper, the controller reports the
transfers that were under way. The simulator does not. So once a second we ask
the adapter how it is, unless a frame has come in the meantime. The question is
`80 00 00 00 00 00 02 00`, "your status, in 2 bytes". Every device has to answer
it (USB 2.0, section 9.4.5). What it says does not matter. If nothing comes
within a second, nobody is there.

At the end, `tests/run.sh frame plug` has to say `ok` twice.

## Clock calibration

The steps above wait: 100 ms for the sockets, 10 ms after a reset, a second for
an answer. The monitor has no clock. It counts the processor's ticks, and the
loader has measured how many there are in a millisecond. In our first version it
let the firmware wait for 20 ms, once, and counted.

The test that pulls the plug passed many times and then failed. Three machines
side by side showed why:

```text
machine   until it was back after plugging in
1         1.42 s
2         3.40 s   the same program
3         1.06 s   (without a hub)
```

Everything in machine 2 took more than twice as long. During those 20 ms of its
measurement, another program had the processor. The firmware's waiting ended
late, the loader counted too many ticks, and every "millisecond" of this machine
was too long until its end.

Such an error only goes in one direction. A measurement can be too long, but
never too short. So we do not take the average. The loader now waits ten times
for 2 ms and takes the smallest value:

```c boot/uefi/main.c:172
static u64 measure_clock(void) {
    enum { TIMES = 10, MILLISECONDS = 2 };
    u64 least = ~0ull;
    for (int i = 0; i < TIMES; i++) {
        u64 before = ticks();
        efi->boot->stall(MILLISECONDS * 1000);
        least = MIN(least, ticks() - before);
    }
    return least / MILLISECONDS;
}
```

After that, four machines at once needed between 1.02 and 1.11 seconds without a
hub, and between 1.41 and 1.43 with one.

## Experiments

**1. Forget the doorbell.** Remove `usb_ring_bell(0, 0)` from `usb_command()`.
What does the log say, and is it true?

**2. Only the first configuration.** In `is_adapter()`, set `configurations` to
1. Write down what you expect, then run it. Which line would you add to the log
so that the next person finds this faster?

**3. Pull the plug.** Start with `BEHIND_HUB=1 KEEP=1 WAIT=60` and use the
simulator's own console:

```sh
UNTIL="a network adapter" tools/ask-qemu "device_del adapter"
UNTIL="is gone" tools/ask-qemu \
    "device_add usb-net,id=adapter,netdev=net,bus=usb.0,port=1.2"
```

How long does it take until the log says that it is gone? Why not longer, and
why not shorter?

## Questions

1. Why is the mark in bit 0 of the *last* word? What could happen if it were in
   the first?
2. The text with the adapter's address was asked for with 64 bytes. The event
   said `0d000026` in word 2. How long is the text, and is code 13 an error?
3. The controller has 64 buffers of 2048 bytes. A frame has 1514 bytes at most.
   Why not buffers of 1514 bytes, one directly after the other?
4. The nucleus is replaced, and the network goes on. Which decision from lab 5
   makes this possible?

## Sources

- All bytes and addresses are from runs in QEMU 8.2.2 with KVM on 28 December
  2026. The adapter is QEMU's `usb-net`. It was there 111 ms after the start of
  the search, and 461 ms behind a hub.
- `tests/run.sh frame plug`.
- Sections of the xHCI specification are from revision 1.2b, those of USB 2.0
  from the archive of June 2024.
- The order of the steps, and waiting times that are in no specification, are
  from devloop, `kernel/xhci18.c`. They have worked on the laptop.
- Which configuration the laptop's adapters use was measured with devloop, with
  the chips RTL8153 and RTL8156.
- **Not yet known:** none of this has run on the laptop. Open are USB 3 hubs, a
  controller that the firmware has put to sleep, and whether the firmware leaves
  an IOMMU switched on.

## Answers

**Experiment 1.** `no network: no network adapter is plugged in`. It is not
true. The order for a slot was never read, `usb_command()` gave up after half a
second, and `device_find()` went on to the next socket as if nothing were there.
A message can only say what the program knows, and this program does not
distinguish "nothing found" from "could not ask".

**Experiment 2.** The same message, although this time every order worked. A
line for each device with its kind would help, for example `a device of kind 02,
without the Ethernet Control Model`.

**Experiment 3.** Between 1.0 and 1.8 seconds in our runs, and it can be up to
2. We ask once a second, so the next question comes after anything up to one
second. Then `device_ask()` waits a full second for an answer that cannot come.
It is never less than that second.

1. The controller could see the mark and read three words that are still from
   the previous round. It would execute an order that nobody has given.
2. `26` is 38. 64 - 38 = 26 bytes: 2 for length and kind, and 12 digits of 2
   bytes. Code 13 says that less came than there was room for. That is usual,
   and the number of missing bytes tells us the length of every frame, too.
3. A buffer could then lie across the end of a page. That is allowed as long as
   the memory is continuous, but an order must not cross a boundary of 64 KiB
   ([section 6.4.1](https://cdrdv2-public.intel.com/625472/625472_xHCI_Rev1_2b.pdf#page=427)). With 2048 bytes this never happens. And the length
   of a frame that is too long would still be noticed.
4. The monitor has a processor, memory and page tables of its own. Nothing that
   the controller reads or writes is in the nucleus's memory.
