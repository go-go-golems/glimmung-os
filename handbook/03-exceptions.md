# Lab 3: Exceptions and crash reports

In lab 1 you removed one line from the loader, and the machine restarted
without a word. Something had gone wrong, the processor knew exactly what, and
nobody was listening.

In this lab, you will learn:

- what the processor does when an instruction fails, and what it puts on the stack
- how to set up the IDT, the GDT and the TSS
- how to write the code that receives all 256 exceptions and interrupts
- how to print a crash report with the instruction, the reason and the line of source code
- why some exceptions need a stack of their own

## Expected output

```text
$ tools/qemu.sh trial=null
nucleus: page fault at ffffffff80002676: writing to 10, where nothing is mapped
nucleus: called from ffffffff80002585 ffffffff80002423 ffffffff80000008
$ tools/where
nucleus: page fault at ffffffff80002676: writing to 10, where nothing is mapped
    ffffffff80002676  trial_null, nucleus/trials.c:35
nucleus: called from ffffffff80002585 ffffffff80002423 ffffffff80000008
    ffffffff80002585  trial_start, nucleus/trials.c:88
    ffffffff80002423  kernel_main, nucleus/main.c:43
    ffffffff80000008  start, arch/x86_64/entry.S:8
```

Line 35 of `nucleus/trials.c` is `nobody->free = 1;`, and `nobody` is a null
pointer. We follow this one instruction through the whole lab.

## Background

### Exceptions

The instruction at `ffffffff80002676` is

```text
movq  $0x1, 0x10(%rax)      write 1 to the address RAX + 0x10
```

and RAX is 0. The field `free` lies 16 bytes after the beginning of its
structure, so the processor wants to write to address `10`. It walks through the
page tables and finds no entry, because since lab 2 our tables have nothing at
low addresses. It cannot finish the instruction.

The processor calls this an **exception**. There are 32 numbers for them
([Intel manual, volume 3A, table 7-1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3352)),
and
each stands for a kind of problem. 0 is a division by zero, 6 is an
instruction that does not exist, 14 is an address without a usable page, called
a **page fault**. More numbers, from 32 to 255, are for devices. They interrupt
the processor when they have something to report. We call all 256 of them
**traps**.

For each trap, the processor calls a function whose address it finds in a
table. The table is ours. The call differs from an ordinary one in two ways:
the program that gets interrupted did not ask for it, and it must be possible
to continue it afterwards as if nothing had happened. So the processor saves
where it was, on the stack.

### Exception stack frame

This is the stack of the nucleus right after the fault, read with
`tools/ask-qemu`. The addresses grow downwards in the list. The last five
values and the error code were written by the processor, everything above by us:

```text
ffffffffbffffe40: 000000001c201030 ffff80001c201000    r15, r14
        ...                                            and so on to rbx
ffffffffbffffeb0: 0000000000000000                     rax: the null pointer
                                   000000000000000e    14: a page fault
ffffffffbffffec0: 0000000000000002                     the error code
                                   ffffffff80002676    rip: the instruction
ffffffffbffffed0: 0000000000000008                     cs: which code segment
                                   0000000000010046    flags
ffffffffbffffee0: ffffffffbffffef0                     rsp: its stack
                                   0000000000000010    ss: which stack segment
```

`struct trap` in `arch/x86_64/traps.h` describes exactly these 22 values. A
pointer to the first one is all that the C code needs.

For a page fault the error code is a set of bits. Bit 1 is set, so it was a
write. Bit 0 is clear, so there was no page at all, rather than a page with the
wrong rights. The address that could not be translated is in the register CR2.
That is where the report's sentence comes from: *writing to 10, where nothing
is mapped*.

### IDT and GDT

The table with the 256 functions is called the **interrupt descriptor table**,
IDT ([section 7.14.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3370)).
Entry 14 of ours looks like this:

```text
000800f0 80008e00 ffffffff 00000000

function   ffffffff 8000 00f0   in three pieces
segment    0008
own stack  0
kind       8e                   present, for the kernel only
```

The function's address is spread over the entry, because the format grew over
decades and old fields had to stay where they were. The *segment* is another
relic. Before page tables existed, programs were kept apart by segments, and a
second table, the **global descriptor table** or GDT, lists them. In 64-bit mode
a segment does almost nothing. But the processor still looks into the GDT for
every trap, so it has to be there.

The nucleus had been running with the *firmware's* GDT until now. You can see it
in lab 1: ask QEMU for the registers, and CS is `0038`, a number that we never
chose. That table lies in memory that the firmware no longer needs. Our list of
free frames calls it free, and the memory trial in lab 2 overwrote it. Nothing
happened, because the processor keeps a copy of the segments it has loaded. At
the first trap it would have read the table again, and found the trial's
numbers. So the nucleus needs a GDT of its own before it can handle anything.

### Double faults and separate stacks

Imagine a function that calls itself without end. The stack grows downwards
until it reaches the page that lab 1 left out. The next push fails: a page
fault. To report it, the processor has to put five values on the stack, and the
stack is full. That fails too.

A trap that occurs while another one is being delivered is a **double fault**,
number 8. If the function for the double fault had to use the same stack, it
would fail as well, and after the third failure the processor restarts the
machine. That is the silent restart from lab 1.

So an entry of the IDT can name one of seven extra stacks
([section 7.14.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3373)).
The processor
changes to it before it saves anything. Ours does this for three traps: the
double fault, the **machine check** (the hardware is broken) and the
**non-maskable interrupt**, which can come at any instruction, even in the
middle of changing a stack. Lab 6 uses it to stop a kernel that hangs.

The places of the extra stacks are in one more structure from the old days, the
**task state segment**
([section 10.7](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3461)).
We fill in the three addresses and otherwise leave it
empty.

This is the whole way of a trap, with the addresses of our example. On the right
is what happens if the stack is full:

![From the instruction to our function, what is on the stack then, and why a double fault needs a stack of its own.](pictures/03-a-trap.svg)

## Implementation

**Given** by `tools/lab 3 FOLDER`: the headers, the tests and `tools/where`,
which asks LLVM's symbolizer for lines. It is worth reading for one detail, see
question 3.

**You write** `arch/x86_64/traps.S` and `arch/x86_64/traps.c`,
`nucleus/faults.c`, and the new trials in `nucleus/trials.c`. Begin with
`arch/x86_64/traps.h`. It has the layout of `struct trap` and the two functions
that connect these files: `traps_start()`, which you call, and `trap()`, which
your assembly code calls.

### Step 1: 256 entry points

They differ only in their number, so let the assembler write them, 16 bytes
each. For some exceptions the processor puts an error code on the stack and for
others it does not. To give `struct trap` one layout, push a 0 where there is
none:

```asm
trap_entries:
	.set number, 0
	.rept 256
	.p2align 4
	.set has_code, number == 8 || (number >= 10 && number <= 14)
	.if !(has_code || number == 17 || number == 21)
	push	$0
	.endif
	push	$number
	jmp	save_all
	.set number, number + 1
	.endr
```

`save_all` does the rest:

1. Push the 15 other registers. The stack grows downwards, so begin with the
   *last* one in `struct trap`, RAX, and end with R15.
2. Copy the stack pointer to RDI, the first argument of a C function. Clear the
   direction flag with `cld`, because C relies on it. Call `trap`.
3. Pop the registers in the opposite order. Add 16 to the stack pointer, for the
   number and the error code.
4. `iretq` returns to the interrupted instruction.

A C function also relies on a stack pointer that is a multiple of 16 when it is
called. The processor rounds it down before it pushes. After that come 22 values
of 8 bytes, which is again a multiple of 16.

Every register has to be saved, also those that a function may normally
overwrite. An ordinary caller knows that it is calling something and keeps what
it needs. A program that gets interrupted does not know.

### Step 2: IDT, GDT and TSS

`traps_start()` in `arch/x86_64/traps.c` fills three tables and tells the
processor where they are. All of them, and the extra stacks of 8 KiB each, are
static variables. There is nothing yet that could hand out memory.

The **IDT** has 256 entries of 16 bytes. The function with number `i` begins at
`trap_entries + 16 * i`, which C sees as
`extern const u8 trap_entries[TRAPS][16]`.

| Bytes of an entry | Content |
|---|---|
| 0–1 | the function's address, bits 0–15 |
| 2–3 | its code segment, `0008` |
| 4 | the number of the extra stack, or 0 |
| 5 | `8e` |
| 6–7 | the address, bits 16–31 |
| 8–11 | the address, bits 32–63 |
| 12–15 | 0 |

The **task state segment** has 104 bytes. Only four fields matter to us. The
others stay 0.

| Bytes | Content |
|---|---|
| 36–43 | the end of extra stack 1, for the double fault |
| 44–51 | the end of extra stack 2, for the non-maskable interrupt |
| 52–59 | the end of extra stack 3, for the machine check |
| 102–103 | 104, which means: there is no list of permitted ports |

The **GDT** has five words of 8 bytes. A segment's name is its distance from the
beginning of the table.

| Name | Word | Meaning |
|---|---|---|
| `0000` | 0 | always empty |
| `0008` | `00af9a000000ffff` | code, 64 bits, for the kernel |
| `0010` | `00cf92000000ffff` | data |
| `0018` | two words | where the task state segment is |

The last one is built from the address A of the task state segment. The first
word is 103 (its last byte), plus bits 0–23 of A shifted by 16, plus `89`
shifted by 40, plus bits 24–31 of A shifted by 56. The second word is A shifted
right by 32.

Now tell the processor, in this order: `lgdt`, the new code segment, `0010` for
DS, ES and SS, 0 for FS and GS, `ltr` with `0018`, `lidt`. `lgdt` and `lidt`
want the address of 10 bytes: the number of the table's last byte (2 bytes) and
the table's address (8 bytes).

One line looks odd:

```c
"push %2\n\t"  "lea 1f(%%rip), %%rax\n\t"  "push %%rax\n\t"  "lretq\n"  "1:\n\t"
```

There is no instruction to load a new code segment. It changes only together
with a jump. So we put a segment and an address on the stack, as if somebody had
called us from there, and return.

Call `traps_start()` at the end of `processor_start()`. Every line before it
still fails silently, so it should come as early as possible.

### Step 3: Crash report

`trap()` in `nucleus/faults.c` says what happened. If it returns, the interrupted
program goes on. After a breakpoint that is right. After any other trap the same
instruction would fail again, so print the report, then the line
`nucleus: end of run`, and stop with `stop_here()`. The words that the tests
expect are in `tests/run.sh`.

Two parts deserve attention.

**The callers.** Every function that our compiler produces starts with

```text
pushq %rbp              save the caller's value
movq  %rsp, %rbp        and remember where
```

So RBP points at the saved RBP of the caller, which points at the one before
it. Beside each lies the address to return to. Following this chain gives the
list of callers. The chain lies in memory that a broken program may have
overwritten, so check at each step that the next address is inside the stack and
higher than the last one. The stack's limits are in `boot/bootinfo.h`. A report
that crashes is worse than a short report.

Two compiler options in `tools/build.sh` keep the chain complete.
`-fno-omit-frame-pointer` makes every function begin like this.
`-fno-optimize-sibling-calls` forbids a shortcut: if a function ends with a
call, the compiler may replace the call by a jump, and then the function is
missing in the list.

**A fault while reporting.** A mistake in the report leads to `trap()` again,
which starts a report. Count the calls in a static variable. At the second one,
print a single line and stop.

### Step 4: Fault trials

Add trials to `nucleus/trials.c`, one for each kind of mistake. On the line that
fails, add a comment like `/* planted: null */`:

| Trial | What it does | Expected |
|---|---|---|
| `null` | writes through a null pointer | page fault, nothing is mapped |
| `constant` | writes to a `const` variable | page fault, not allowed |
| `data` | calls a variable as if it were a function | page fault, running not allowed |
| `divide` | divides by zero | division error |
| `address` | uses `1234567800000000` | general protection fault |
| `stack` | calls itself without end | double fault, the stack is full |
| `breakpoint` | executes `int3` | a line of log, then it goes on |

The last one is not a mistake. It shows that a trap can return.

`tests/run.sh` finds the line with `planted: null` in the source, and compares
its number with what `tools/where` says. If you add lines above it, the test
still works.

The compiler is your opponent here. It knows that a null pointer must not be
used and that a function without an end makes no sense, and it may remove or
change such code. `__asm__("" : "+r"(p));` makes it forget what it knows about
the variable `p`. `volatile` makes it carry out every access.

## Experiments

**1. Two rights.** Run `trial=constant` and then `trial=data`. Which entry in
which part of the kernel's file made these two fail? Look at the table of
parts in lab 1.

**2. Without the extra stack.** In `traps_start`, set `.own_stack` to 0 for the
double fault. Predict what `trial=stack` does now, then try it.

**3. A missing line.** Remove `volatile` from the assembly statement in
`trial_divide` and run it. The log says `end of run` as if nothing had been
wrong. Use `llvm-objdump -d out/nucleus.elf` to find out where the division
went.

## Questions

1. `trial=null` writes to address `10`, not to 0. Why is it still useful that
   more than the first 16 bytes are not mapped?
2. For a page fault, RIP points at the instruction that failed. For a
   breakpoint, it points behind it. Why does this difference make sense?
3. `tools/where` subtracts 1 from each address in the line *called from* before
   it looks it up, but not from the address of the fault. Why?
4. The double fault's report says "the stack is full". What does the code check
   to know this? Which other double faults are possible?

## Sources

- The dump of the stack and the entry of the IDT are from a run of
  `trial=null` on 28 December 2026, in QEMU 8.2.2 with KVM. They will look
  different for you, because your kernel has other addresses.
- `tests/run.sh null constant data divide address stack breakpoint` checks all
  seven trials.
- The numbers of the exceptions, and which have an error code, are from the
  Intel manual (325462-093US), volume 3A,
  [table 7-1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3352).
  The IDT is described in
  [section 7.14.1](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3370),
  the extra stacks in
  [7.14.5](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3373),
  page-fault error codes in
  [5.7](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3297)
  and the task state segment in
  [10.7](https://cdrdv2-public.intel.com/929349/325462-093-sdm-vol-1-2abcd-3abcd-4.pdf#page=3461).
- **Not yet known:** a machine check has never happened, so that path is
  untested.

## Answers

**Experiment 1.** `constant` fails because the part with the constants has
only the right to be read. `data` fails because the part with the variables may
not be executed. `map_image` took both from the ELF file.

**Experiment 2.** The machine restarts without a report. The double fault
could not be delivered on the full stack either, and that was the third
failure.

**Experiment 3.** The result of the division is not used anywhere, so the
compiler left it out. `volatile` tells it that the statement has an effect that
it cannot see. This happened to us: we had written the trial without the word
and first believed that division by zero did not cause a trap.

1. Null pointers are mostly used to reach a *field* of a structure or an
   element of an array, and those lie behind address 0.
2. After a page fault, a kernel can add the missing page and try the same
   instruction again. After a breakpoint, repeating it would only cause the
   next breakpoint.
3. The address in the list is where the function returns *to*, which is the
   instruction after the call. If the call is the last thing on its line, that
   instruction belongs to the next line. One byte earlier is surely inside the
   call. The address of the fault is the failing instruction itself.
4. It checks whether the address in CR2 lies in the page that was left out
   below the stack. A damaged IDT or GDT also leads to a double fault, for
   example.
