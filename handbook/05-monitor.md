# Lab 5: Monitor: a second kernel

The reports of lab 4 come after the crash. While a kernel is running, you cannot
ask it anything, and if it stands still without a crash, you learn nothing at
all. A debugger inside the kernel would share its fate. So you start a second
kernel beside it, the **monitor**.

In this lab, you will learn:

- how to divide processors and memory between two kernels
- how to find the machine's processors, and how to start one of them
- how a processor gets from its first instruction in 16-bit mode to 64-bit code
- how one kernel can load and start another one
- how the monitor reads the nucleus's log from its memory

## Expected output

```text
$ tools/qemu.sh monitor=on
loader: Glimmung OS
loader: monitor.elf, 37080 bytes, goes to 8f5e000 and starts at ffffffff80000000
monitor: build 6eebff8ff7e6e6f0
monitor: processor 0 is mine, and 255 MiB
monitor: the nucleus begins on processor 1
nucleus: build 907afc18f451ac5c
nucleus: boot 1, 3 processors, 37 ms after the loader began
nucleus: 55670 of 126816 frames are free, 217 MiB
nucleus: end of run
```

Both kernels are running at the end. The nucleus's lines were not written by the
nucleus. The monitor found them in its memory.

## Background

### Separate resources of the monitor

The monitor is only useful if it still works when the nucleus does not. For
everything that both could use, ask: can a mistake in the nucleus take it away?

| | Shared? | Why |
|---|---|---|
| Processor | no | An endless loop with interrupts off never gives it back. |
| Memory | no | A wrong pointer could hit the monitor. |
| Page tables | no | The nucleus changes its own. |
| Serial port | no, the monitor's | Two writers would mix their letters. |
| The firmware's functions | no, the monitor's | They are not made for two callers at once. |
| Source code | yes | A copy of the *code* in each kernel is no connection at run time. |

There are things that the monitor cannot protect itself from. A device can
write to any memory if the nucleus tells it to. And the processors share one
power switch: a triple fault on any of them restarts the whole machine.

![Both kernels are linked for the same address. Each processor uses the page tables of its own kernel.](pictures/05-two-kernels.svg)

### Boot record from loader or monitor

It is tempting to build a special nucleus for development. Then you would test
one kernel and ship another. Here the file is the same. What differs is the boot
record that it receives:

| Field | From the loader | From the monitor |
|---|---|---|
| `processors` | all | all but the first |
| kept back in `used` | nothing | all of the monitor's memory |
| `serial_port` | `3f8` | 0: do not use it |
| `firmware_services` | their address | 0: do not call the firmware |

The nucleus follows these fields. It does not know who wrote them or why. A
nucleus that must not call the firmware leaves its crash record in memory and
stops. Whoever forbade it will know where to look.

### Starting another processor

The loader and the nucleus have used one processor so far. The others wait in a
loop of the firmware. The first processor can send messages to the others, by
means of a small device beside each of them, the **local APIC**
([Intel manual, volume 3A, section 13.6.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3589)).
We need two kinds now:

- **INIT**: stop, forget everything, wait.
- **Start**: begin at this page.

The start message has 8 bits for the page. So it can only name one of the first
256 pages, which is memory below 1 MiB. And the processor that wakes up behaves
like one from 1978. It executes 16-bit instructions and knows no page tables.
Every PC processor still begins its life this way.

`launch.S` leads it into the present (sections
[12.9.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3533)
and
[12.8.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3531)):

```text
16 bits  -- load a GDT, set bit 0 of CR0, far jump -->        32 bits
32 bits  -- CR4 bit 5, CR3, EFER bit 8, CR0 bit 31, far jump --> 64 bits
64 bits  -- the kernel's CR3, stack, argument, jump -->       the kernel
```

A *far jump* loads a new code segment together with the address. You know the
reason from lab 3.

### Example: starting processor 1

The loader has found a free page at `9c000`. The monitor copies the code from
`launch.S` to its beginning, and at offset `100` it puts the values that the
code needs. This was read from the machine afterwards:

```text
9c000: fa fc 8c c8 8e d8 ...    cli; cld; mov %cs,%ax; mov %ax,%ds
9c100: 0009c022 0008            far jump 1: address, segment
9c108: 0009c057 0018            far jump 2
9c110: 001f 0009c140            the GDT: last byte, address
9c118: 0009d000                 page tables for the change
9c11c: 00000001                 "I have read everything"
9c120: 0000000018f98000         the nucleus's page tables
9c128: ffffffffc0000000         its stack
9c130: ffffffff80000000         its entry
9c138: 0000000018f92000         its boot record
9c140: 0000000000000000 00cf9b000000ffff
       00cf93000000ffff 00af9b000000ffff
```

```mermaid The start of processor 1. What it needs lies in one page below 1 MiB, code and values.
sequenceDiagram
    participant M as Monitor (processor 0)
    participant P as Page at 9c000
    participant X as Processor 1
    M->>P: copy the code of launch.S
    M->>P: write the nucleus's tables, stack, entry, boot record
    M->>X: INIT
    Note over X: forgets everything, waits
    M->>X: start at page 9c
    P->>X: 16-bit code, then 32, then 64
    P->>X: the nucleus's tables, stack, boot record, entry
    Note over X: now it uses the nucleus's<br/>page tables and stack
    X->>P: "I have read everything"
    Note over M: may use the page again
    Note over X: jumps to ffffffff80000000
```

The monitor sends INIT to processor 1 and then *start at page 9c*. The processor
begins with `CS = 9c00` and address 0 in it. In 16-bit mode an address is
`CS * 16` plus a number, so `CS * 16 = 9c000` tells the code where it is. It
cannot know that from anywhere else.

A detail in the last two lines: we had written `9a`, `92` and `9a`, not `9b`,
`93` and `9b`. The processor sets the lowest bit of a segment when it uses it.
So all three have really been used.

Why does the change need page tables of its own at `9d000`? In 32-bit mode CR3
has only 32 bits. The nucleus's tables could lie above 4 GiB, where it cannot
point. So the monitor copies their first page to a place below. As soon as the
processor runs with 64 bits, it loads the real address.

### Reading the nucleus's memory

The monitor's tables show all of memory at `DIRECT`. But the nucleus's variable
`the_log` has a virtual address, for example `ffffffff80012000`, and in the
*monitor's* tables this address is something else, because both kernels are
linked for the same place.

So the monitor translates by hand. It knows the physical address of the
nucleus's tables from the boot record it wrote, and walks through them as you
did in lab 1. It never loads them into CR3. The nucleus may have damaged them,
and then a step of the walk leads nowhere. `look()` answers *there is nothing*,
and the monitor lives on.

And how does it know the address of `the_log`? A kernel's file contains the
names of its functions and variables with their addresses, the **symbols**.
Until now `tools/build.sh` removed them from the copy on the card. Now it
removes only the line numbers.

## Implementation

**Given** by `tools/lab 5 FOLDER`: the headers and the tests. `boot/elf.h` has
the format of symbols, and `boot/bootinfo.h` has new kinds of used memory.

**You write** `boot/acpi.c`, `boot/symbols.c`, `arch/x86_64/apic.c`,
`arch/x86_64/launch.S`, `arch/x86_64/launch.c` and the three files in
`monitor/`. The loader and `boot/image.c` change. `lib/kernel/` is given: what
both kernels need has moved there.

### Step 1: Find the processors

The firmware leaves tables in memory that describe the machine. `acpi_root`
points to the first. `boot/acpi.c` follows it. The three are described in the
ACPI specification, sections
[5.2.5.3](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#root-system-description-pointer-rsdp-structure),
[5.2.8](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#extended-system-description-table-xsdt)
and
[5.2.12](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#multiple-apic-description-table-madt):

```text
"RSD PTR "   bytes 24-31: address of the list
"XSDT"       after 36 bytes: addresses of all tables, 8 bytes each
"APIC"       after 44 bytes: entries. Byte 0 is the kind, byte 1 the length
    kind 0:  byte 3 the processor's number, bytes 4-7 flags
    kind 9:  bytes 4-7 the number, bytes 8-11 flags
```

Bytes 4 to 7 of every table with a name of four letters are its length. An entry
counts only if bit 0 of its flags is set. The others are empty sockets. The sum
of all bytes of a table is 0, modulo 256; use that to refuse a damaged one. The
first processor in the list that you return has to be the one that the loader
runs on. Its number is in bits 24 to 31 of EBX after `cpuid` with EAX = 1. If
the tables are missing or damaged, it is the only one in the list.

### Step 2: place_kernel()

In lab 1 the loader allocated the image, the stack and the tables one by one.
Now two programs have to do this, so it becomes a function in `boot/image.c`:
`place_kernel()` takes a region of memory, a file and a *draft* of the boot
record, and returns the finished record.

New in it: a range that the draft lists as `USE_KEPT_BACK` is left out of the
direct map. If it lies in the middle of a range of memory, map what is before it
and what is behind it.

The loader now reads the settings first. With `monitor=on` it starts
`monitor.elf` instead of `nucleus.elf`, gives it a region of 256 MiB, and puts
the file `nucleus.elf` into `bundle`. It also sets aside 32 MiB for the nucleus
(`USE_NEXT_KERNEL`) and, always, two pages below 1 MiB (`USE_START_CODE`).

### Step 3: APIC messages and start code

`apic.c` is short. Bit 10 of register `1b` switches the APIC to its newer way of
use, x2APIC, in which a message is one write to register `830`
([section 13.12.9](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3615)).
The upper 32
bits are the receiver's number:

| Bits | Content |
|---|---|
| 0–7 | for a start message: the page's number |
| 8–10 | 5 INIT, 6 start, 4 non-maskable interrupt |
| 14 | always 1 |

Put `mfence; lfence` before it. Without them the message may overtake the values
that you have just written into the page.

`launch.S` is linked at some address in the kernel, but runs at another one. So
it may not use the address of any label. Take the distance from the beginning
instead, as in `mov LOW_TABLES(%ebx), %eax`.

`processor_launch()` waits until the code has set the word at `11c`. The code
does that after it has read its last value from the page. From then on the page
is free for the next processor. If nothing
comes within a millisecond, it sends the start message again. If nothing comes
within 100 ms, it tries once more from the beginning, with 10 ms between INIT
and start, as the manual asks for. Linux leaves these 10 ms out for every Intel
processor since 1995, so we try that first.

### Step 4: Monitor

`nucleus_start()` in `monitor/nucleus.c` copies the monitor's own boot record
and changes the fields in the table above. Everything in its `used` list becomes
`USE_KEPT_BACK`, except for two entries. The start pages stay visible, because
the nucleus will wake up processors of its own with them. And the room for the
nucleus is now its own memory. Then `place_kernel`, then `processor_launch` with
the nucleus's `firmware_tables`, `STACK_TOP`, entry and record.

The monitor's main program ends in a loop that never ends:

```c
for (;;) {
    watch_for_crash();
    pass_on_log();
    relax();
}
```

It has no interrupts and no threads. Everything it will ever do gets a line in
this loop.

`the_log.written` counts all characters ever written, and the text is a ring of
64 KiB. The nucleus writes the text first and increases the number afterwards.
In the other order the monitor could read characters that are not there yet.

## Experiments

**1. A crash with a witness.** Run `UNTIL="Everything else goes on"
tools/qemu.sh monitor=on trial=null`. Compare with lab 4: which lines are
missing, and why does the machine not restart?

**2. The neighbour.** `trial=neighbour` writes to the first address of the
memory that is kept back. Run it with `monitor=on`. Then change `map_memory` in
`boot/image.c` so that it leaves nothing out, build, and run it again. What do
you expect? Which of the two results would you rather have at three in the
morning?

**3. One processor.** Run `PROCESSORS=1 tools/qemu.sh monitor=on`.

## Questions

1. The nucleus could notice by itself that its direct map contains the monitor's
   memory, and not touch it. Why do we remove it from the page tables?
2. Both kernels are linked for `ffffffff80000000` and run at the same time. Why
   is that no conflict?
3. The start page is used again for the next processor. What makes sure that the
   one before has finished with it?
4. What in the monitor would have to change if the nucleus renamed its variable
   `the_log`?

## Sources

- The log and the contents of the start page are from runs on 28 December 2026
  in QEMU 8.2.2 with KVM. The page was read with
  `tools/ask-qemu "pmemsave 0 0xa0000 FILE"`.
- `tests/run.sh two two_frames two_crash neighbour alone memory`. `two_frames`
  lets the nucleus write into every frame that it calls free while the monitor
  is running.
- Intel manual, volume 3A: the messages in
  [13.6.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3589)
  and
  [13.12.9](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3615),
  the order of loads and messages in
  [13.12.3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3611),
  the sequence of a start in
  [table 11-1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3486),
  the way to 64 bits in
  [12.8.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3531)
  and
  [12.9.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3533).
- ACPI 6.5, sections
  [5.2.5.3](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#root-system-description-pointer-rsdp-structure),
  [5.2.8](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#extended-system-description-table-xsdt)
  and
  [5.2.12](https://uefi.org/specs/ACPI/6.5/05_ACPI_Software_Programming_Model.html#multiple-apic-description-table-madt).
- Linux 7.3, `arch/x86/kernel/smpboot.c`, `smp_set_init_udelay`.
- The laptop's firmware leaves the APIC in the older mode, and the processor
  says that it knows the newer one. Devloop's logs say so in more than 500 runs.
- **Not yet known:** whether everything works on the laptop in the newer mode.
  Devloop always stayed in the older one.

## Answers

**Experiment 1.** The nucleus says `the record stays in memory, and I stop`.
Its boot record has no `firmware_services`, so it can neither store the record
nor restart the machine. The monitor sees a complete record with a correct
checksum and says so.

**Experiment 2.** At first: `page fault ... writing to ..., where nothing is
mapped`, with the line. With the change: `nucleus: end of run`. The nucleus has
written into the monitor, and nobody has noticed. The damage would show up later
and somewhere else.

**Experiment 3.** `the nucleus does not run: there is only one processor`.

1. The mistake that we are afraid of is a wrong pointer, and that does not ask
   first. The processor checks every access.
2. The address is virtual. Each processor has its own CR3 and so its own
   translation. The same address leads to two different places.
3. The code sets the word at `11c` after its last read from the page, and
   `processor_launch()` waits for it.
4. The text `"the_log"` in `monitor/nucleus.c`. It is not checked when the
   monitor is built. The symbol would not be found, `n->log` would be 0, and the
   monitor would show no log.
