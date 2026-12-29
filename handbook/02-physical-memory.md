# Lab 2: Physical memory: free pages

A kernel needs memory all the time: for a program's stack, for a page table,
for a message. It has to pick pages that nobody else uses. If it picks wrongly,
nothing happens at first. Two owners write into the same page, and minutes later
something fails that has nothing to do with the mistake.

In this lab, you will learn:

- how to read the firmware's memory map, and which memory a kernel may use
- which parts of memory our loader and kernel already occupy
- how to keep track of free memory with one bit for each page, and how to take pages
  and give them back
- how to set the processor's control registers, instead of relying on what the firmware
  left in them
- how to find mistakes in the list of used memory by comparing it with the page tables
- why a memory test can succeed although the kernel gives away its own stack

## Expected output

```text
$ tools/qemu.sh trial=memory
nucleus: build 07d71f2e9d702107
nucleus: boot 0, 1 processors, 34 ms after the loader began
nucleus: 120713 of 126816 frames are free, 471 MiB
trial memory: 120713 of 120713 frames kept what was written, 120713 are free again
nucleus: end of run
```

A page of physical memory is called a
[**frame**](additional-documents/virtual-memory.md#page-tables). The word
[*page*](additional-documents/virtual-memory.md#page-tables) then means what a
[virtual address](additional-documents/virtual-memory.md#physical-and-virtual-addresses) shows. Two pages can show the same frame. The machine
here has 512 MiB.

## Background

### UEFI memory map

When the nucleus begins, memory is not empty. Three parties have put something
into it:

- **The firmware.** Some of its functions stay callable after the start, and
  their code and data must not be touched.
- **The loader.** It is gone, but it left things for us: the kernel itself, its
  stack, the page tables and the boot record.
- **The machine's maker.** Some addresses do not belong to memory at all. They
  lead to the registers of a device.

The firmware's **memory map** describes the first and the third
([UEFI, section 7.2.3](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#efi-boot-services-getmemorymap)).
It is a list
of ranges with a type. This is the list from the run above, with neighbours of
one type added up:

| Type | Frames | May we use it? |
|---|---|---|
| free | 110,076 | yes |
| firmware code and data for the start only | 6,540 | yes, the firmware is gone |
| loader code and data | 4,668 | **careful** |
| firmware code and data that stay | 512 | no |
| tables about the machine, and memory for them | 4,922 | no |
| reserved | 69,798 | no; most of it is not even memory |

The list describes addresses, not only memory chips. That is why it adds up to
far more than 512 MiB, which are 131,072 frames. The nucleus keeps track of the
addresses from 0 up to the end of the highest range that it may use, here
126,816 frames.

![The same memory map by address. Below is the end of memory, enlarged.](pictures/02-memory-map.svg)

The firmware puts itself and what it loads at the end of memory, so most of the free
memory is in one piece. The picture leaves out some small ranges below `1a10000`, and two
reserved ranges far above the end of memory, at `e0000000` and `feffc000`. They have
65,540 of the 69,798 reserved frames, and they are the registers of devices.

The first three rows add up to 121,284 frames. The nucleus says that 120,713 are
free. Where are the other 571?

### Memory used by the loader

The specification allows an operating system to use the loader's memory. It
means that the *firmware* does not need it. But this is where our kernel lies.
The firmware cannot know which of these pages still matter, because the loader
only asked for memory and did not say what for.

So the loader keeps a list, and puts it into the boot record:

| What | Frames |
|---|---|
| the kernel's image | 20 |
| its stack | 16 |
| room for page tables | 512 |
| the boot record, the memory map, the settings | 18 |

That is 566. Four more frames hold the nucleus's own list of free frames, and
the frame at address 0 is never handed out, because 0 means "none". Together
571. The numbers fit.

![The frames that the firmware allows us to use, and the 571 of them that are in use.](pictures/02-who-uses-memory.svg)

### Frame bitmap

How do we remember which frames are free? The simplest structure is a row of
bits, one for each frame, with 1 for *taken*. We keep them in groups of 64, so
for 512 MiB that is 15,856 bytes. For the laptop's 48 GiB it is about 1.5 MB.

There is a second usual way: a chain in which every free frame contains the
address of the next one. It needs no extra memory, and taking a frame is one
step. We do not use it, for two reasons. A chain cannot answer the question *is
this frame free?* without walking through all of it, and that question lets us
notice when somebody gives a frame back twice. And if a program writes into a
frame after giving it back, it destroys the chain itself.

### Checking the bitmap

Suppose somebody extends the loader and forgets to add an entry. The nucleus
reads the list, marks what it finds, and calls everything else free. It cannot
see that something is missing. A list does not contain the information that it
is incomplete.

But there is a second source, and it does not come from the list: the page
tables that the nucleus is running on. They say, for every address of the
kernel's code, data and stack, which frame is behind it. And the tables
themselves are frames. All of those must be taken. If one of them is marked
free, then list and tables contradict each other, and one is wrong.

This is worth remembering beyond this lab. **To check a statement, compare it
with something that was produced in a different way.** Checking the list against
itself would always succeed.

## Implementation

**Given** by `tools/lab 2 FOLDER`: the headers and the tests, among them
`tests/memory.c`, which step 5 explains. **You write** `processor_start()`,
`nucleus/memory/frames.c`, `nucleus/trials.c`, and the calls in `nucleus/main.c`
in this order: `processor_start()`, `frames_start()`, `frames_agree()`, and the
trial if the settings ask for one.

### Step 1: Control registers

Before the nucleus trusts its memory, it takes over the processor. Write
`processor_start()` in `arch/x86_64/processor.c`. It writes four registers
completely, whatever was in them. EFER is in the Intel manual, volume 3A,
[section 2.2.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3215),
and the others are in
[section 2.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3219):

| Register | Bits that are 1 | What they do |
|---|---|---|
| EFER | 8, 10, 11 | 64-bit mode is allowed and is on; bit 63 in page tables may be used |
| CR3 | the address in `boot->tables` | no low addresses: a null pointer shall fail |
| CR4 | 5 | page tables have 64-bit entries |
| CR0 | 0, 31 | page tables are in use |
| | 16 | read-only pages hold for the kernel, too |
| | 5 | errors of the floating-point unit arrive like all other errors |
| | 1, 4 | the manual asks for them |

All other bits are 0. We switch something on when we first use it.

The first version of this code read each register, changed one bit and wrote it
back. That keeps everything that the firmware had set, and so the kernel can
come to depend on it without anybody noticing. Devloop had this problem: it
relied on bit 5 of CR0, which the simulator's firmware sets and the laptop's
does not.

After `write_cr3` the boot record can no longer be reached at its physical
address. Use `DIRECT + record` from the start.

### Step 2: Frame allocator

`nucleus/memory/frames.h` has the contracts. The work is in `frames_start`.
"Free after the start" are the first three rows of the table above, which
`is_free_after_boot()` recognizes:

```text
find the end of the highest range that is free after the start:
    one bit for each frame below it
find a place for the bits: whole pages, in a range that is free after the
    start, where they touch nothing in the boot record's list
set all bits to 1: taken
for each range that is free after the start:      set its bits to 0
for each range that is not:                       set its bits to 1 again
for each entry in the boot record's list:         set its bits to 1
the bits' own frames, and frame 0:                set to 1
count the zeros
```

It begins with *everything is taken* and then opens what is known to be free. A
range that the firmware forgot to mention stays closed. The second loop handles
a map with two entries for the same place that contradict each other: then the
careful one counts.

The boot record's list may be in any order. If the place that you try touches one
of its ranges, continue behind that range and compare with the whole list again.

`frame_take` looks for a word that is not all ones and takes its lowest 0. It
continues where the last search ended, so it does not pass the full words at
the beginning every time. `frame_give` refuses a frame that is not taken.

### Step 3: Check against the page tables

`frames_agree` walks through all page tables, as the processor does, but takes
every entry instead of one:

```c
static int table_agrees(f, table, v, shift, why) {
    the frame of this table must be taken
    for each entry that is present:
        if it leads to another table:  the same for that table
        if it is a page of the kernel (at or above IMAGE_BASE):
            its frame must be taken
}
```

`table` is a physical address, so read it at `f->seen_at + table`. `v` is the
virtual address that the walk has reached. `shift` says how many bits of `v` lie
below this table's index: 39, 30, 21, 12. Write the first contradiction into
`why`, as a sentence for a person.

Pages below `IMAGE_BASE` belong to the direct map, which shows all of memory,
free or not. They say nothing about use.

### Step 4: Memory trial

The nucleus reads `trial=NAME` from `glimmung.cfg` and runs a small test of
that name. `trial_memory` in `nucleus/trials.c` takes *every* free frame,
writes the frame's own address into it, then reads all of them back:

```c
for (u64 p; (p = frame_take(f)); last = p) {
    u64 *words = (u64 *)(DIRECT + p);
    words[0] = p;      /* who am I? */
    words[1] = last;   /* the frame before me, to find the way back */
}
```

If two addresses led to the same memory, the later one would overwrite the
earlier, and reading back would show it.

The way back starts at `last`. Check that `words[0]` still is the frame's own
address and count it, remember `words[1]`, give the frame back with
`frame_give`, and go on with the remembered one until it is 0. The test expects
the line that you see at the top of this lab.

### Step 5: Unit test on the workstation

A machine that starts takes a second, and it can only show the case that it
has. `tests/memory.c` compiles the same source for Linux and gives it a block
of 64 MiB that plays the machine's memory. That is possible because the code
never uses a physical address directly. It always adds `seen_at`, which is
`DIRECT` in the nucleus and the block's address in the test.

The test fills the block with the byte `cc` first. Fresh memory from Linux
contains zeros, and code that forgets to clear something would work there and
fail on the machine.

Then it removes one entry after the other from the list in the boot record that
it has built. Run it:

```sh
tests/run.sh memory && cat out/tests/memory.txt
```

```text
ok      missing entry 1: "the page at 2002000 is in use as the kernel's stack, but the boot record calls it free"
```

## Experiments

**1. Forget the stack.** In `boot/uefi/main.c`, delete the line
`use(boot, stack, STACK_PAGES, USE_STACK);`. Predict what the nucleus will say,
build it, and run `tools/qemu.sh trial=memory`.

**2. Now also remove the check.** Delete the call of `frames_agree` in
`nucleus/main.c`. The trial takes every frame, including the stack that the
trial itself is running on, and writes into it. What do you expect? Write it
down before you run it.

**3. A more thorough trial.** Let the trial fill the whole frame instead of the
first 16 bytes:

```c
for (int i = 2; i < 512; i++) words[i] = p;
```

Run it again. Look at the last line of the log, and at what is missing after
it.

## Questions

1. Why must the search for the place of the bits look at the boot record's
   list, although the bits do not exist yet?
2. The bits are set to *taken* first. What could go wrong if we began with
   *free* and then closed what is known to be in use?
3. `frames_agree` cannot notice every missing entry. Name something in the list
   that it would miss if nobody had added a line for it.
4. The nucleus hands out frames with whatever was in them. Which later part of
   the system must not accept that, and why?

## Sources

- All numbers are from runs in QEMU with 512 MiB and 4 processors on
  28 December 2026. The memory map was read from the running machine with
  `tools/ask-qemu`, and the sum in this lab was done by hand. The addresses in the
  picture are from a second run on 29 December 2026, with the same numbers of frames.
- `tests/run.sh memory frames` runs the workstation test and the trial.
- The meaning of the types is from the UEFI specification 2.10, table 7.10 in
  [section 7.2](https://uefi.org/specs/UEFI/2.10/07_Services_Boot_Services.html#memory-allocation-services).
  The control registers are from the Intel manual, volume 3A, sections
  [2.2.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3215)
  and
  [2.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3219).
- **Not yet known:** the laptop's memory map. Firmware on real machines is
  known to contain surprises. We have not looked at ours with this code.

## Answers

**Experiment 1.** `nucleus: the page at 1c1ef000 is in use as the kernel's
stack, but the boot record calls it free. I stop here.`

**Experiment 2.** The trial succeeds:

```text
nucleus: 120729 of 126816 frames are free, 471 MiB
trial memory: 120729 of 120729 frames kept what was written, 120729 are free again
nucleus: end of run
```

There are 16 frames more than before: the stack. The trial wrote to the
beginning of each of them. A stack grows downwards from its *end*, and this
kernel uses less than one page of it, so the 16 bytes at the beginning of a
page did not matter. The test covers all frames and still does not test this
mistake. It asks whether memory keeps what is written, and the answer is yes.

**Experiment 3.** The trial again reports complete success, but then
`nucleus: end of run` is missing and `qemu.sh` says that the machine has reset
itself. The trial had overwritten the address to which its own function
returns. When we first did this, we read the line with `kept what was written`
and noted the experiment as passed. `qemu.sh` did not yet complain about a
reset, so nothing contradicted us. It does now.

1. If the bits were placed on top of the page tables, filling them with ones
   would destroy the tables in use.
2. Everything that nobody mentioned would be free: holes in the map, registers
   of devices, ranges of a type that we do not know.
3. The settings from `glimmung.cfg`. No page table marks them as special, since
   they are only visible through the direct map. The comparison has lines of
   their own for the boot record and the memory map, for the same reason.
4. Whatever gives memory to a program. The frame may contain another program's
   data. It has to be cleared first.
