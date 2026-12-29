# Lab 1: Initial boot: loader + nucleus

Between the power button and the first line of an operating system lie several
million instructions that somebody else wrote. In this lab you take over from
them. You write a program that the laptop's firmware is willing to start, and
that program starts a kernel. The kernel does almost nothing: it says who it is
and stops. But from then on every instruction is yours.

## Expected output

<!-- x86 -->

```text
$ tools/build.sh
build.sh: out/card/EFI/BOOT/BOOTX64.EFI, 9216 bytes
build.sh: out/card/nucleus.elf, 12728 bytes
$ tools/qemu.sh
loader: Glimmung OS
loader: nucleus.elf, 12728 bytes, goes to 1c1dc000 and starts at ffffffff80000000
nucleus: build b0f67d64b34b9ed6
nucleus: boot 0, 1 processors
nucleus: end of run
```

<!-- arm -->

```text
$ python3 tools/aarch64/build.py
$ UEFI=1 tools/aarch64/qemu.sh trial=tidy
loader: Glimmung OS
loader: 1 processors, GIC at 8000000 and 80a0000, timer 27, PSCI by HVC
loader: PCI at 4010000000, SMMU at 0, ITS at 8080000
loader: nucleus.elf, 79192 bytes, goes to 7c199000 and starts at ffffffff80000000
nucleus: build 2d5a8a5505054c5e
nucleus: boot 1, start 1, 1 processors, 39 ms after the loader began
nucleus: 260063 of 524288 frames are free, 1015 MiB
trial tidy: 260063 frames are free
nucleus: 1 processors run programs
nucleus: end of run, 260063 frames are free
```

This is the version of today, and not that of this lab. So it says more than you
will need: later labs explain free frames, and devices such as the SMMU. The lines
for this lab are the fourth and the fifth.

<!-- both -->

Two programs speak here. The line that begins with `loader:` twice is printed
with the help of the firmware. When the first `nucleus:` line appears, the
firmware is gone.

In this lab, you will learn:

- how to compile and boot our initial loader + nucleus
- how virtual memory is set up
- how to find the build ID in memory

The **build ID** is a hash that the linker computes over the finished kernel and
stores inside it. In the logs above it is `b0f67d64b34b9ed6`, and on Arm
`2d5a8a5505054c5e`. Your number will differ, because your kernel differs.

## Prerequisites

You need a computer with Linux. On Ubuntu, this installs the tools that build and test
the system, for both processors:

```sh
sudo apt install clang lld llvm mtools unzip python3 curl
```

| Package | What it is for |
|---|---|
| `clang`, `lld`, `llvm` | the compiler, the linker, and tools to look into their output |
| `mtools` | copies files into a disk image without mounting it |
| `unzip` | unpacks the source of the database SQLite, which later versions contain |
| `python3`, `curl` | for our own small tools and tests |

Our system runs in **QEMU**, a program that simulates a whole computer, until the
laptop's turn comes. QEMU also needs firmware for that computer, the program that starts
ours. Both are different for each processor:

<!-- x86 -->

```sh
sudo apt install qemu-system-x86 ovmf
```

`ovmf` is the firmware. The simulated PC needs a real processor from Intel or AMD in
your computer, because our script always uses KVM (see below).

<!-- arm -->

```sh
sudo apt install qemu-system-arm qemu-efi-aarch64
```

`qemu-efi-aarch64` is the firmware. Any computer will do. If its processor is one from
Intel or AMD, QEMU reads each Arm instruction and does what an Arm processor would do.
On a computer with an Arm processor, the script uses that one, by KVM.

<!-- both -->

**KVM** is an interface of Linux. With it, QEMU lets your real processor execute the
instructions of the simulated computer. This works only if both have the same kind of
processor, and you need the right to use it:

```sh
test -w /dev/kvm && echo yes
```

If that does not say `yes`, run `sudo usermod -aG kvm $USER`, log out and in
again, and repeat the test. If the file `/dev/kvm` does not exist, virtualization
may be switched off in your computer's firmware settings.

<!-- arm -->

**You write this lab's files for Intel, and read and run the version for Arm.** The
folder that you prepare below has the source as it was at the end of this lab, and
there was no version for Arm yet. So run the commands for Arm in the repository
itself.

<!-- both -->

Now prepare a folder to work in. Run this in the folder of this repository, and
it makes a new one beside it:

```sh
tools/lab 1 ../my-lab-1
```

How to use that folder is explained in the [handbook's introduction](README.md).

## Background

### UEFI firmware

When the laptop gets power, its processor starts executing a program from a
chip on the main board. This program is the **firmware**. It makes the memory
usable, finds the disks and shows the maker's logo. Then it looks for an
operating system.

The laptop's firmware follows a specification called
[UEFI](https://uefi.org/specs/UEFI/2.10/), and so does the
firmware that QEMU uses. UEFI fixes what the firmware looks for
([section 3.5.1.1](https://uefi.org/specs/UEFI/2.10/03_Boot_Manager.html#removable-media-boot-behavior)):
on a disk with a partition in the FAT format
([section 13.3](https://uefi.org/specs/UEFI/2.10/13_Protocols_Media_Access.html#file-system-format)),
the file

```text
EFI/BOOT/BOOTX64.EFI
```

<!-- arm -->

A computer with an Arm processor can have UEFI, too. Then everything here is the
same: the partition, the folder and the way in which the file is started. Laptops and
servers usually have it, and so does the firmware that QEMU uses for Arm. Phones and
many small boards do not. They start in ways of their own, and our loader would not
run there.

Only the name of the file is another one. The same section of the specification says:

```text
EFI/BOOT/BOOTAA64.EFI
```

Both of our loaders are compiled from the same `boot/uefi/main.c`. What each
processor needs for itself is in `boot/uefi/x86_64.c` and `boot/uefi/aarch64.c`.

<!-- both -->

It loads this file into memory and calls it like a function. That is the whole
trick of starting an operating system: put a file with this name in the right
place.

### Loader and kernel

We could make the kernel itself the file that the firmware starts. We do not,
because the two have opposite needs:

| | The loader | The kernel |
|---|---|---|
| File format | PE, the format of Windows programs, because UEFI demands it | ELF, the format of Linux programs, because our tools handle it well |
| Address | Wherever the firmware finds room | Always the same one |
| Help | Can ask the firmware to read files and print text | Has nobody to ask |
| Lifetime | A second | Until the machine is switched off |

There is a second reason. In lab 5 a different program will put a kernel into
memory, many times without restarting the machine. If the kernel knew about
the firmware, that program would have to imitate one.

### Virtual and physical addresses

This section has what you need for this lab. The additional document
[Virtual memory](additional-documents/virtual-memory.md) explains the subject as a
whole, for both processors.

The numbers in this lab are from our runs. On your machine, physical addresses, sizes and
the build ID can be different.

The log says that the kernel *goes to* `1c1dc000` and *starts at*
`ffffffff80000000`. Both are addresses of the same byte. Why are there two?

`1c1dc000` is a **physical address**: it numbers the bytes in the memory
chips. The firmware chose it. In another run it was `1c1de000`, and on the
laptop it is something else again. A program that contains the addresses of its
own functions and variables cannot be moved around like that.

So the processor has a translation built in. A program uses **virtual
addresses**, and for every access the processor looks up which physical address
is meant. The tables for this lookup are called **page tables** ([Intel manual,
volume 3A, section
5.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3280)),
and the kernel decides what is in them. Memory is translated in pieces of 4096
bytes, called **pages**. Our kernel is linked for `ffffffff80000000`, and the
loader writes tables that translate this address to wherever the kernel really
is.

<!-- x86 -->

Here is one translation, read from a running machine. The build ID is stored at
the virtual address `ffffffff80001218`. The processor cuts this number into
pieces:

```text
 ffffffff80001218
 = 1111111111111111 111111111 111111110 000000000 000000001 001000011000
   not used         511       510       0         1         0x218
                    table 1   table 2   table 3   table 4   place in the page
```

Each table is one page with 512 entries of 8 bytes. The first table's physical
address is in a register of the processor named [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281). Each of the four numbers
selects an entry, and the entry says where the next table is
([section 5.5.4](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3282)):

| Table at | Entry | Contents | Meaning |
|---|---|---|---|
| `1bfdd000` (CR3) | 511 | `000000001bfde023` | the next table is at `1bfde000` |
| `1bfde000` | 510 | `000000001bfdf023` | the next table is at `1bfdf000` |
| `1bfdf000` | 0 | `000000001bfe0023` | the next table is at `1bfe0000` |
| `1bfe0000` | 1 | `800000001c1dd021` | the page is at `1c1dd000` |

The last step adds the place in the page: `1c1dd000 + 218 = 1c1dd218`. And
there they are:

```text
1c1dd218: 0xb0 0xf6 0x7d 0x64 0xb3 0x4b 0x9e 0xd6
```

[Virtual memory](additional-documents/virtual-memory.md#page-tables) shows the same
translation as a diagram.

An address of a page always ends in three hexadecimal zeros, which are 12 bits.
So an entry can use its lowest 12 bits for something else, and its highest bits
too. These are the ones that we set:

| Bit | Name here | Meaning if it is 1 |
|---|---|---|
| 0 | `PRESENT` | The entry is valid. If it is 0, using the address is an error. |
| 1 | `MAP_WRITE` | The page may be changed. |
| 7 | `LARGE` | There is no further table: this entry stands for 2 MiB at once. |
| 63 | `MAP_NO_RUN` | Instructions in this page may not be executed. |

The last entry in our example has bit 63 set (`8…`) and bit 1 clear
(`…021`): the build ID can be neither changed nor executed. Bit 5 is set in all
four entries. The processor sets it when it uses an entry.

<!-- arm -->

An Arm processor cuts the address into the same four pieces ([Arm, *AArch64 memory
management*, chapter 5](https://documentation-service.arm.com/static/68e680a2587fd957f5efd742#page=21)).
This is the build ID from the log for Arm, at `ffffffff8000d458`:

```text
 ffffffff8000d458
 = 1111111111111111 111111111 111111110 000000000 000001101 010001011000
   which root       511       510       0         13        0x458
                    table 1   table 2   table 3   table 4   place in the page
```

The first 16 bits have a use here. There are two first tables, each with a register
for its address. [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) is for addresses that begin with ones, such as those of the
kernel. [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) is for addresses that begin with zeros.

| Table at | Entry | Contents | Meaning |
|---|---|---|---|
| `7c418000` (TTBR1) | 511 | `200000007c41a003` | the next table is at `7c41a000` |
| `7c41a000` | 510 | `200000007c41b003` | the next table is at `7c41b000` |
| `7c41b000` | 0 | `200000007c41c003` | the next table is at `7c41c000` |
| `7c41c000` | 13 | `006000007c1a6787` | the page is at `7c1a6000` |

And at `7c1a6000 + 458` there it is:

```text
7c1a6458: 0x2d 0x5a 0x8a 0x55 0x05 0x05 0x4c 0x5e
```

The idea of an entry is the same, an address and some bits for the rights. The bits
are different ones:

| Bit | Name here | Meaning if it is 1 |
|---|---|---|
| 0 | `PRESENT` | The entry is valid. |
| 1 | | It leads to a table or, in the last table, to a page. If it is 0, the entry stands for 2 MiB at once. |
| 7 | `PTE_READ_ONLY` | The page may **not** be changed. |
| 10 | `PTE_USED` | The entry has been used. If it is 0, the first use is an error. |
| 53, 54 | `PTE_NO_KERNEL_RUN`, `PTE_NO_USER_RUN` | The kernel, or a program, may not execute instructions in this page. |

Look at bit 7. On Intel a 1 *allows* writing, and here a 1 *forbids* it. So our
kernel never sets such a bit directly. It calls `page_entry(address, MAP_WRITE)`,
and `arch/x86_64/paging.h` and `arch/aarch64/paging.h` each make their own bits of
it.

<!-- both -->

### TLB

This walk costs four reads from memory. So the processor keeps the results, in the
**TLB** (*translation lookaside buffer*), and asks there first.

It does not notice when you change an entry in memory, and may go on using the old
translation. Whoever changes page tables has to tell it. For our loader that is easy,
because it changes to a whole new set at once:

<!-- x86 -->

[Loading CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=1321) with the address of the new first table also empties the TLB.

<!-- arm -->

Writing [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) or [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) leaves the TLB as it is. So the loader empties it with the
instruction [`tlbi vmalle1`](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Instructions/TLBI-VMALLE1--TLBI-VMALLE1NXS--TLB-Invalidate-by-VMID--All-at-stage-1--EL1).

<!-- both -->

More about this, with a diagram:
[Virtual memory, TLB](additional-documents/virtual-memory.md#tlb).

### Mapping the kernel

An entry in these tables connects a virtual address with a physical one. The
loader has to know both before the kernel has executed anything. This is the
whole way, before we look at the parts:

1. The firmware copies the loader to any free place and calls it. It passes a
   pointer to a table of its functions
   ([UEFI, section 4.1](https://uefi.org/specs/UEFI/2.10/04_EFI_System_Table.html#uefi-image-entry-point)).
2. With these functions the loader reads the file `nucleus.elf`.
3. The file says where the kernel wants to be in virtual memory, and how much
   memory it needs.
4. The loader asks the firmware for that many pages. The answer is their
   physical address.
5. It copies the kernel there.
6. It writes page tables that connect the two addresses.
7. It leaves the firmware, puts the address of the first table into [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281) (on Arm:
   of two first tables into [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-) and [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-)) and jumps to the virtual address.

```mermaid Who does what until the kernel's first instruction. The numbers are from the log above.
sequenceDiagram
    participant F as Firmware
    participant L as Loader
    participant M as Memory
    participant K as Kernel
    F->>M: copy BOOTX64.EFI to a free place
    F->>L: efi_main(self, table of functions)
    L->>F: read nucleus.elf
    F-->>L: its bytes
    Note over L: image_check: it wants to be at<br/>ffffffff80000000 and needs 19 pages
    L->>F: AllocatePages: 19 pages, please
    F-->>L: they are at 1c1dc000
    L->>M: copy the kernel's parts to 1c1dc000
    L->>M: write page tables:<br/>ffffffff80000000 is at 1c1dc000
    L->>F: ExitBootServices
    Note over F: gone, except for a few functions
    Note over L: CR3 = 1bfdd000<br/>from here on our tables count
    L->>K: jump to ffffffff80000000
```

**The virtual address is in the kernel's file.** We chose it, in the linker
script `arch/x86_64/kernel.ld`: `. = 0xffffffff80000000;`. The linker used it
to calculate the address of every function, and wrote it into the ELF file as
well. At its beginning, the file has a list of its parts, and `llvm-readelf -l
out/nucleus.elf` prints it:

```text
        in the file  virtual address     size      rights
code       0x1000    ffffffff80000000    0xd04     read, run
constants  0x2000    ffffffff80001000    0x22c     read
variables  0x3000    ffffffff80002000    0x10030   read, write
```

Who reads this list? There are two files here, and each has its own reader:

| File | Format | Read by |
|---|---|---|
| `BOOTX64.EFI`, the loader | PE | the firmware, which knows only this format |
| `nucleus.elf`, the kernel | ELF | our loader, with code that we write ourselves |

For the firmware, `nucleus.elf` is a file like any other. The loader asks for
its bytes, and the firmware delivers them without looking at them. Then
`image_check` in `boot/image.c` looks for the list. These are the first 24 bytes
of its first entry, at place `0x40` in the file:

```text
01 00 00 00                a part to load
05 00 00 00                it may be read (4) and run (1)
00 10 00 00 00 00 00 00    it is at 0x1000 in the file
00 00 00 80 ff ff ff ff    and wants to be at ffffffff80000000
```

The lowest byte of a number comes first, so the last line has to be read
backwards. That is the place from which the loader knows the address.

So the loader contains no address of the kernel. If you change the number in
the linker script and nothing else, the loader follows, as long as the address
stays in the range that `image_check` accepts.

**The physical address comes from the firmware.** The loader asks for so many
free pages ([AllocatePages](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#efi-boot-services-allocatepages))
and gets `1c1dc000`. It copies the parts there and keeps the
distances between them. The constants begin `1000` bytes after the code in
virtual memory, so they begin `1000` bytes after it in physical memory too, at
`1c1dd000`.

**The tables are ordinary pages.** The loader takes them from its free memory,
fills them with 0 and writes numbers into them, like into any other array. This
is what it does for the first two pages of the kernel. Compare it with the
table above:

```text
map ffffffff80000000 to 1c1dc000: indexes 511, 510, 0, 0
    first table,  entry 511 is 0: take a page, 1bfde000, and enter it
    second table, entry 510 is 0: take a page, 1bfdf000, and enter it
    third table,  entry 0   is 0: take a page, 1bfe0000, and enter it
    fourth table, entry 0 = 1c1dc000 + PRESENT
map ffffffff80001000 to 1c1dd000: indexes 511, 510, 0, 1
    the first three tables exist already, so follow them
    fourth table, entry 1 = 1c1dd000 + PRESENT + MAP_NO_RUN
```

All this time the processor still uses the firmware's own tables, in which
every address is translated to itself; the UEFI specification demands it for
64-bit PCs ([section 2.3.4](https://uefi.org/specs/UEFI/2.10/02_Overview.html#x64-platforms)). That is why the loader can write to a
physical address without any preparation. Our tables have no effect until the
loader puts the address of the first one into [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281). The code is `map` in
`boot/image.c`, and you write it in step 3.

<!-- arm -->

On Arm the specification leaves it open whether tables are in use while the
firmware is there. If they are, they translate every address to itself as well
([section 2.3.6](https://uefi.org/specs/UEFI/2.10/02_Overview.html#aarch64-platforms)).
So the loader can write in the same way.

<!-- both -->

### The kernel's address space

The boot record's header file `boot/bootinfo.h` fixes what is where for the
kernel. You can ask QEMU for the result:

```text
ffff800000000000-ffff800000030000 -rw    all of RAM once more,
ffff800000050000-ffff80000009e000 -rw      at DIRECT + its physical address
ffff800000100000-ffff80001eaed000 -rw
ffff80001eb6d000-ffff80001f000000 -rw
ffffffff80000000-ffffffff80002000 -r-    the kernel's code and constants
ffffffff80002000-ffffffff80013000 -rw    its variables
ffffffffbfff0000-ffffffffc0000000 -rw    its stack
```

A kernel often knows only a physical address, for example that of the next
page table. The **direct map** at `DIRECT` gives it a virtual address for each
of them: add one constant. The page below the stack is not mapped. A function
that calls itself without end hits that gap and causes an error, instead of
quietly overwriting something else. A diagram of this is in
[Virtual memory](additional-documents/virtual-memory.md#address-space-of-the-kernel).

### Switching page tables

<!-- x86 -->

The loader's last act is to load [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281) with its new tables and jump into the
kernel. Between those two instructions lies a trap. Look at the order:

```text
mov  %0, %cr3      now the new tables are in use
mov  %1, %rsp      where does the processor fetch this instruction from?
jmp  *%2
```

The loader itself runs at a low address, where the firmware put it. From the
moment CR3 changes, that address too is translated with the new tables. If they
do not contain it, the processor cannot fetch the next instruction.

<!-- arm -->

On Arm the same trap is there, and one more. Two registers say what the bits of an
entry mean and how long an address is ([MAIR](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/MAIR-EL1--Memory-Attribute-Indirection-Register--EL1-) and [TCR](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TCR-EL1--Translation-Control-Register--EL1-)). They must not change while
tables are in use. So `boot/uefi/aarch64/enter.S` switches the translation off,
writes all four registers, and switches it on again. This is the middle part,
shortened:

```asm
	msr	sctlr_el1, x5		/* translation off */
	isb
	mov	x6, #0xff00
	msr	mair_el1, x6		/* what the bits mean */
	msr	tcr_el1, x2		/* how long an address is */
	msr	ttbr0_el1, x0		/* firmware_tables */
	msr	ttbr1_el1, x1		/* tables */
```

In between, every address is a physical one. The code goes on all the same, because
its address means the same place in the firmware's tables, without tables, and in
our `firmware_tables`.

Without translation the processor does not use its cache for data either. What the
loader has just written may still be only there. So it sends all of it to memory
before (`clean` in `boot/uefi/aarch64.c`). **No test of ours can show whether this
is right:** the simulator has no caches, and on the Arm computer that we use, a
mistake there stayed without effect.

<!-- both -->

So the loader builds two sets of tables. Both contain everything the kernel
sees. The first one, `firmware_tables`, also translates every low address to
itself, so the jump works. The second one, `tables`, has no low addresses
at all. A kernel that uses it notices a null pointer, because that causes an
error. Our kernel stays with the first set in this lab and changes to the second
at the beginning of lab 2. In lab 4 the kernel goes back to the first set for a
moment, because it needs to call the firmware once more.

### ExitBootServices

While the loader runs, the firmware is still active and uses memory. It gives
up the machine when the loader calls `ExitBootServices`. From then on the
loader owns everything, except a few areas that the firmware's **memory map**
marks as reserved.

The firmware wants to be sure that we know the newest map. Reading the map
returns a key, and `ExitBootServices` accepts only the current key. The first
call may shut down a part of the firmware and change the map, which makes our
key invalid. Then we read the map again and try once more. The UEFI
specification asks for exactly this in
[section 7.4.6](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#efi-boot-services-exitbootservices). It adds a rule that is
easy to overlook: after the first attempt, successful or not, the loader may
call only the firmware's memory functions. It must not even print why the
attempt failed. So `say()` in our loader falls silent from then on.

## Implementation

**Given** by `tools/lab 1 FOLDER`: `lib/base/` (number types, `memcpy`, text
output into a buffer), the serial port, the linker script, all headers, the
tools and the tests.

**You write** six files: `arch/x86_64/entry.S`, `nucleus/main.c`,
`nucleus/log.c`, `nucleus/build_id.c`, `boot/image.c` and `boot/uefi/main.c`.

Read two headers first. `boot/bootinfo.h` is the agreement between the loader
and the kernel, and `boot/image.h` the one between the loader and the code that
prepares a kernel. `boot/uefi/efi.h` has the firmware's functions, copied from
the specification. Look things up in it when you need them.

This is the state in which the loader hands over, whatever kernel it is:

<!-- x86 -->

| What | Value |
|---|---|
| RDI | the boot record's **physical** address |
| RSP | `STACK_TOP`, the end of a stack of 16 pages |
| [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281) | the first set of page tables, `firmware_tables` |
| interrupts | off |
| the instruction to begin with | the entry address in the kernel's file |

<!-- arm -->

| What | Value |
|---|---|
| x0 | the boot record's **physical** address |
| SP | nothing. The kernel's first instructions set it to `STACK_TOP` |
| [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-), [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-) | `firmware_tables` for low addresses, `tables` for those of the kernel |
| interrupts | off |
| the instruction to begin with | the entry address in the kernel's file |

<!-- both -->

### Step 1: Kernel

Begin at the end, with the program that is to be started. Three files say how
it is laid out and where it begins.

`arch/x86_64/kernel.ld` is given. It tells the linker the address and the order.
Each kind of content gets its own pages, because the rights in a page table hold
for a whole page:

```text
ENTRY(start)
PHDRS {
	text PT_LOAD FLAGS(5);          /* readable 4 + executable 1 */
	rodata PT_LOAD FLAGS(4);        /* readable */
	data PT_LOAD FLAGS(6);          /* readable 4 + writable 2 */
	note PT_NOTE FLAGS(4);
}
SECTIONS {
	. = 0xffffffff80000000;
	.text : { *(.text.start) *(.text .text.*) } :text
	. = ALIGN(4096);
	.rodata : { *(.rodata .rodata.*) } :rodata
	.note.gnu.build-id : {
		build_id_note = .;
		*(.note.gnu.build-id)
	} :rodata :note
	. = ALIGN(4096);
	.data : { *(.data .data.*) } :data
	.bss : { *(.bss .bss.*) *(COMMON) } :data
	/DISCARD/ : { *(.comment) *(.eh_frame*) }
}
```

<!-- x86 -->

`arch/x86_64/entry.S` has the first instructions. The loader leaves the boot
record's address in the register RDI, which is where C code compiled for our
kernel expects its first argument. So the assembly has nothing to do but call
C:

```asm
	.section .text.start, "ax"
	.globl start
start:
	cld
	xor	%ebp, %ebp	/* a debugger stops walking the stack here */
	call	kernel_main
1:	cli
	hlt
	jmp	1b
```

<!-- arm -->

The version for Arm is `boot/uefi/aarch64/start.S`. The address arrives in x0, and
that is also where C code for Arm expects its first argument. These instructions
have a little more to do: they set the stack, and they empty [TTBR0](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR0-EL1--Translation-Table-Base-Register-0--EL1-), so that a null
pointer is noticed from the beginning.

<!-- both -->

`nucleus/main.c` is the kernel. Write `kernel_main(u64 record)` so that it

1. makes a usable pointer from its argument: `DIRECT + record`,
2. calls `serial_start()`,
3. logs its build ID, in the form `nucleus: build b0f67d64b34b9ed6`,
4. checks `magic`, `version` and `size` of the boot record and, if one of them
   is wrong, says so and stops,
5. logs the boot number and the number of processors, then the line
   `nucleus: end of run`, and stops with `stop_here()`. `tools/qemu.sh` waits
   for these words.

Why check the record? The loader and the kernel are compiled separately. If you
change the record and copy only one of the two files to the card, all fields
after the change are at the wrong place. The three checks turn a baffling crash
into one line of text.

It needs two helpers. `nucleus/log.c` formats a line with `put_list()` from
`lib/base` and gives it to `serial_write()`. It also keeps the text in memory,
which lab 4 and the monitor will use.

Where does `serial_write()` send the bytes? Not to the firmware. The loader has
ended the firmware's services, so from here on the kernel talks to the devices
itself. A **serial port** is about the simplest device there is: a chip that
sends one byte after the other over a wire.

<!-- x86 -->

On a PC the first one has been at
the same place since 1981. Its registers are not in memory but in a second,
small address space, the **I/O ports**, which only the instructions `in` and
`out` reach ([Intel manual, volume 1, section
20.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=435)).
For each byte, `arch/x86_64/serial.c` does this:

```text
in  3fd      wait until bit 5 is set: the chip can take another byte
out 3f8      the byte
```

<!-- arm -->

Arm has no I/O ports. The registers of a device are at addresses like memory. The
chip is another one, a PL011, and the loader finds its address in a table of the
firmware: `9000000` in QEMU. For each byte, `arch/aarch64/serial.c` does this:

```text
read  9000018    wait until bit 5 is 0: the chip can take another byte
write 9000000    the byte
```

Again the same bit with the opposite meaning. There a 1 says "there is room", and
here it says "I am full".

<!-- both -->

At the other end of the wire is the simulator. `tools/qemu.sh` starts it with
`-serial file:out/run/main/serial.txt`, so each byte that our kernel writes to
port `3f8` ends up in this file, and the script shows it to you.

`serial_start()` first tries whether the chip exists. It writes `5a` into a
register that does nothing, and reads it back. Where no device answers, the
value is a different one, and the kernel stays silent. The laptop has no such
chip. There the log is only in memory, and we need the monitor to read it.

`nucleus/build_id.c` finds the build ID: the linker script defined the symbol
`build_id_note` at its start, and 16 bytes of header come before the hash.

```c
extern const u8 build_id_note[];
const u8 *build_id(void) { return build_id_note + 16; }
```

Those 16 bytes are visible in the file. Three numbers (4, 20 and 3), then the
name `GNU`, then the hash that you know:

```text
ffffffff80001208 04000000 14000000 03000000 474e5500  ............GNU.
ffffffff80001218 b0f67d64 b34b9ed6 b1aa4a8f a067e6cf
```

### Step 2: Boot record

`boot/bootinfo.h` is the contract between the loader and the kernel. A
kernel can find out much by itself, for example how fast its processor is.
What it cannot find out is what others know: where the loader has put it, which
memory is taken, what the firmware said before it left. That goes into
`struct boot_info`. Several fields are used only in later labs.

All addresses in it are physical, like the address of the record itself. The
kernel adds `DIRECT` to each of them. The loader does not: while it runs, the
firmware's own tables translate every address to itself.

Some fields need a source:

| Field | Where the loader gets it |
|---|---|
| `boot_number` | 1. Lab 4 counts. |
| `processor_count`, `processors` | 1, and the number of the processor we are on: `cpuid(1, 0).b >> 24`. Lab 5 finds the others. |
| `settings` | the file `glimmung.cfg` as it is, in a page of its own with a 0 behind the text. A missing file is an empty text. |
| `ticks_per_ms` | `ticks()` before and after the firmware's function `stall` |
| `acpi_root` | the firmware's list of tables, entry `ACPI_ID` |
| `firmware_services` | the address of the firmware's `runtime` structure |

### Step 3: Loading the ELF file

`boot/image.c` does the work that does not depend on the firmware. It has
five functions. Their contracts are in `boot/image.h`.

**`image_check`** decides whether a file can be started. An ELF file begins
with a header, and the header says where a list of *parts* is. Each part has a
place in the file, a virtual address, and two sizes:

```text
offset   address           in the file  in memory  rights
0x1000   ffffffff80000000  0xd04        0xd04      read, run     code
0x2000   ffffffff80001000  0x22c        0x22c      read          constants
0x3000   ffffffff80002000  0            0x10030    read, write   variables
```

The third part takes no room in the file but 64 KiB in memory. These are the
variables that start as 0; storing the zeros would be a waste. The memory has
to be cleared before the kernel begins, because C relies on it.

Refuse a file whose parts reach beyond its end. This is the most likely kind of
damage: somebody pulled the card out while the file was being copied. A size
check that adds two numbers from the file can overflow, so compare by
subtracting:

```c
if (p->offset > bytes || p->in_file > bytes - p->offset)
    return "the end of the file is missing";
```

**`take_pages`** hands out pages from a region of memory, one after the other,
each filled with 0. **`image_copy`** takes as many pages as the image needs and
copies each part to its place. The parts keep their distances: if the pages
begin at physical address `to`, a part with the virtual address `v` goes to `to
+ (v - image->start)`.

Two kinds of addresses meet here. Everything in `struct region` and in page
tables is physical. To write to a physical address, this code calls
`at(r, address)`. In the loader that adds 0. In lab 5 another program uses the
same code and adds `DIRECT`.

**`map`** writes page tables. It is the heart of the lab, so write it yourself
before you compare:

```c
/* Makes bytes bytes from virtual address v on show the memory at physical
 * address p. All three are multiples of 4096. 0: r has no page left. */
int map(struct region *r, u64 root, u64 v, u64 p, u64 bytes, u64 rights);
```

For each page, walk from the root as in the example above. If an entry on the
way is 0, take a page for the missing table and enter it. Then write the last
entry. If `v` and `p` are both multiples of 2 MiB and at least that much is
left, stop one table earlier and set the bit `LARGE`. Without large pages, a
machine with 32 GiB would need 8 million entries for the direct map, which is
64 MiB of tables.

The rights of a page are the ones in the last entry, limited by every entry on
the way. So give the entries on the way all rights, and let the last one
decide. An entry on the way is `next | MAP_WRITE | 1`: the address of the next
table, may be changed, is valid. Without bit 63 it allows running. The last
entry is `p | rights | 1`.

**`map_image`** calls `map` for each part, with the rights that the file asks
for.

The loader then fills the two sets of tables:

| Virtual address | Physical | Rights | In `tables` | In `firmware_tables` |
|---|---|---|---|---|
| from `IMAGE_BASE` | the image | from the file | yes | yes |
| 16 pages below `STACK_TOP` | the stack | write | yes | yes |
| `DIRECT` + each range of memory in the firmware's map | that range | write | yes | yes |
| 0 to 4 GiB, and all memory above | the same address | write, run | no | yes |

The last row includes the registers of devices, because the firmware's functions
may use them.

### Step 4: Loader

`boot/uefi/main.c` puts it together. The firmware calls `efi_main` with a
table of its functions. The order matters:

```text
open the partition that we were started from
read nucleus.elf, image_check it, give up with a reason if it is damaged
allocate memory: record, stack, image, page tables
fill in the boot record; read glimmung.cfg into it
image_copy
read the memory map, build both sets of page tables
repeat: read the memory map, exit_boot_services
allow bit 63 in page tables (register EFER, bit 11)
load CR3, set the stack pointer, jump
```

Some lines need an explanation. The map is read twice, because building the
tables needs it, but allocating the tables changes it. That is harmless: an
allocation changes how the memory is divided and not where memory exists.

<!-- x86 -->

And EFER ([section
2.2.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3215)):
a processor treats bit 63 of an entry as an error unless this register allows
it. The simulator's firmware had already set it. We set it anyway. Devloop once
relied on a register bit that the simulator's firmware sets and the laptop's
does not, and that mistake shows only on the laptop.

<!-- arm -->

On Arm the bits 53 and 54 need no permission.

<!-- both -->

Build it, run it, then run the checks:

```sh
tools/build.sh && tools/qemu.sh && tests/run.sh
```

## Experiments

**1. Damage the kernel.** Predict the last line of the log, then try it:

```sh
head -c 6000 out/card/nucleus.elf >out/half && cp out/half out/card/nucleus.elf
tools/qemu.sh
```

**2. Find your own build ID in memory.**

<!-- x86 -->

Leave the machine standing and repeat
the walk from above with your own numbers. Start with [CR3](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3281):

```sh
tools/build.sh
KEEP=1 WAIT=300 tools/qemu.sh &
tools/ask-qemu "info registers" | grep CR3
tools/ask-qemu "xp /1xg 0x1bfddff8"     # CR3 + 511 * 8, eight bytes
```

`xp` reads physical memory. `x` reads virtual memory with the machine's
current tables, so you can check your result: `tools/ask-qemu "x /8xb
0xffffffff80001218"`. End the machine with `tools/ask-qemu quit`.

<!-- arm -->

QEMU does not print [TTBR1](https://developer.arm.com/documentation/ddi0601/2025-09/AArch64-Registers/TTBR1-EL1--Translation-Table-Base-Register-1--EL1-), so you cannot begin the walk by yourself on Arm. But it
can do the walk for you. The number that `llvm-nm` prints is the beginning of the
note, and the build ID is `10` bytes (16) behind it:

```sh
python3 tools/aarch64/build.py
llvm-nm out/arm64/card/nucleus.elf | grep build_id_note
UEFI=1 KEEP=1 WAIT=300 RUN=arm tools/aarch64/qemu.sh trial=tidy &
RUN=arm tools/ask-qemu "gva2gpa 0xffffffff8000d458"      # where is it?
RUN=arm tools/ask-qemu "x /8xb 0xffffffff8000d458"       # and what is there?
```

`RUN=arm tools/ask-qemu quit` ends the machine.

<!-- both -->

**3. Remove the low addresses.** In `build_tables`, delete the line that maps
the first 4 GiB in `firmware_tables`. What will the log say? Decide before you
run it.

## Questions

1. The log prints `goes to 1c1dc000`. Why does the kernel never need this
   number to call one of its own functions?
2. The kernel's stack is 64 KiB. What happens when it is full, and what would
   happen if the page below it were mapped?
3. Two builds have the same build ID. What do you know about them?
4. In experiment 3 the machine went through an error, and nobody reported it.
   What would have to exist for that?
5. Somebody writes only an address and the bits for "valid, a page" into the last
   table: `7c1a6003` on Arm, `1c1dd001` on Intel. May the kernel change that page?

## Sources

- The log, the page-table walk and the memory layout are from runs on
  28 December 2026, in QEMU 8.2.2 with KVM and the firmware OVMF.
- `tests/run.sh` starts the real kernel and three damaged ones: half a file, a
  text file and no file.

<!-- arm -->

- The log for Arm is from 28 December 2026, and the walk through its page tables from
  the day after, with the same build, by KVM on a Cortex-X925 with QEMU 10.2.1. TTBR1
  was read with a debugger. The bits are from the "Arm Architecture Reference Manual
  for A-profile", "VMSAv8-64 translation table format descriptors".

<!-- both -->

- The format of page-table entries is from the *Intel 64 and IA-32
  Architectures Software Developer's Manual* (325462-093US), volume 3A,
  [section 5.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3280),
  and the register EFER from
  [section 2.2.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3215).
  What removes something from the TLB is in
  [section 5.10.4.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3308).
  These links open Intel's own copy at the right page. It has 5364 pages and
  27 MB, so the first one takes a moment.
- The firmware's functions are from the UEFI specification 2.10, sections
  [7.2](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#memory-allocation-services) and
  [7.4](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#image-services).
- That specification is online, and these four sections are short:
  - [2.1.1 UEFI Images](https://uefi.org/specs/UEFI/2.10/02_Overview.html#uefi-images):
    the firmware puts a program like our loader wherever it finds room. A
    program can bring a list of addresses that have to be corrected then. In our
    loader this list is empty, because its instructions name distances and no
    addresses (`llvm-readobj --coff-basereloc out/card/EFI/BOOT/BOOTX64.EFI`).
  - [2.3.4 x64 Platforms](https://uefi.org/specs/UEFI/2.10/02_Overview.html#x64-platforms):
    "Paging mode is enabled and any memory space defined by the UEFI memory map
    is identity mapped (virtual address equals physical address)". This is the
    state in which our loader runs.
  - [7.2.1 AllocatePages](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#efi-boot-services-allocatepages):
    how the loader gets the pages for the kernel, and why the firmware chooses
    the address.
  - [7.4.6 ExitBootServices](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#efi-boot-services-exitbootservices):
    how the firmware leaves.
- **Not yet known:** nothing in this lab has run on the laptop. The repeated
  call of `ExitBootServices` has never been needed, so our code for it is
  untested.

## Answers

**Experiment 1.** `loader: nucleus.elf, 6000 bytes: the end of the file is
missing`. The list of parts is at the beginning of the file and intact; the
first part should reach to byte 0x1d04, which is 7428.

**Experiment 3.** The log ends with the loader's last line. The simulator
closes, because the machine wanted to restart. The processor could not fetch
the instruction after `mov %0, %cr3`. For such an error it looks up a function
to call in a table that the firmware had set up, and that table is at a low
address as well. Failing to report an error is a second error. The third one in
a row makes the processor give up and reset the machine.

1. Its functions are called by virtual addresses, which the linker fixed.
   Only the page tables contain the physical ones.
2. The next push goes to an address without an entry. In this lab that restarts
   the machine without a word. From lab 3 on we can report it. If the page were
   mapped, the stack would overwrite whatever lies there, and the damage would
   show up much later somewhere else.
3. The linker computes the hash over everything it writes, so code, constants
   and symbols are the same. (`tools/build.sh` removes the symbols from the copy
   for the card afterwards. The number inside stays.) In particular, an address
   from a crash report of one can be looked up in the symbols of the other. Lab
   3 uses this.
4. A table of our own that says which function to call for each kind of error,
   at an address that is always mapped. That is lab 3. But first the kernel
   needs to know which memory it may use.
5. On Intel it may not: the bit that allows it is missing. On Arm nothing forbids
   it. Still, the first use is an error there, because bit 10 is missing, too. A
   forgotten bit takes a right away on one processor and gives it on the other.
