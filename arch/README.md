# Two processors, one nucleus

Glimmung runs on x86-64, the processor of the Framework Laptop 12, and on AArch64, so
far in virtual machines only. A program asks its nucleus for something with one
instruction. On the first processor that is `int $0x80`, on the second `svc #0`. The registers that
carry the question are different as well. Yet the code that answers,
`nucleus/execution/calls.c`, exists once. This folder makes that possible.

## The rule

**Only the files `arch/*.h` ask which processor this is.** Each one lists in a comment
what both processors provide, and includes the file of the right one:

```text
nucleus/execution/calls.c
        | #include "../../arch/call.h"
        v
arch/call.h ------ is it x86-64? ----> arch/x86_64/call.h    int $0x80, RAX, RDI …
             \---- is it AArch64? ---> arch/aarch64/call.h   svc #0, x8, x0 …
```

`tests/run.sh one_place` searches for an `#if` about the processor anywhere else and
fails if it finds one. The reason is what we saw in pull request 1: eight shared files
had such questions in the middle. While that branch was open, the nucleus got programs.
Git merged both without a conflict, and the result did not link. A list of what a
processor has to provide would have said beforehand what was missing.

## Where code for one processor belongs

| Folder | Who uses it |
|---|---|
| `arch/*.h` | everybody: the agreement |
| `arch/x86_64/`, `arch/aarch64/` | every kernel: nucleus and monitor |
| `nucleus/x86_64/`, `nucleus/aarch64/` | only the nucleus: the unit that limits what devices reach (IOMMU), and the trials |
| `boot/uefi/`, `boot/virt/` | what runs before the kernel: with firmware (`main.c` for both, and a file for each processor), and in QEMU's machine without |
| `monitor/`, with `monitor/x86_64/` and `monitor/aarch64/` | the monitor, and what it does to the processors of another kernel (`monitor/others.h`) |
| `monitor/observer/` | a small monitor for the labs on AArch64, which only observes |

A build takes one folder of each pair. No file is compiled for both and then empty.

## The agreement

| Header | What it is about | x86-64 | AArch64 |
|---|---|---|---|
| `cpu.h` | time, waiting, order of memory | `rdtscp`, `pause`, `mfence` | `cntvct_el0`, `yield`, `dsb` |
| `bytes.h` | fill and copy memory | `rep stosb`, `rep movsb` | loops of 8 bytes |
| `paging.h` | rights in a page table entry | a bit allows writing | a bit forbids writing |
| `traps.h` | registers of what was interrupted, and why | 256 numbered functions | 16 places and a reason in `ESR_EL1` |
| `processor.h` | known state, page tables, other processors | `CR0`, `CR3`, `CR4`; INIT and start message | `SCTLR`, `TTBR0`, `TCR`; PSCI |
| `alarm.h` | one interrupt at a chosen time | the APIC's deadline | the virtual timer, through the GIC |
| `hold.h` | a signal that arrives with interrupts off, too | the non-maskable interrupt | an FIQ: interrupts of group 0, which `interrupts_off()` leaves on |
| `device.h` | registers of devices | plain loads and stores | the same with a barrier, and never joined with other work |
| `serial.h` | text for people | 16550, by ports | PL011, in memory |
| `call.h` | how a program asks | `int $0x80`, RAX, RDI, RSI, RDX, R10, R8 | `svc #0`, x8, x0 to x4 |
| `forbidden.h` | what a program must not get away with | `cli`, `out`, a bad RSP | `msr daifset`, the timer, a bad SP |

Three decisions in it are worth knowing before you change something:

- **The nucleus speaks of rights, not of bits.** `page_entry(frame, MAP_WRITE | MAP_USER)`
  is the same line on both. On x86-64 a right is the bit itself, so nothing is
  translated. On AArch64 "may write" is the absence of `PTE_READ_ONLY`.
- **Traps have the numbers of x86-64.** A null pointer in a program gives trap 14 on
  both, in the log, in an event and in `struct process_report`. The original value of
  AArch64 is kept beside it, in `esr`.
- **`ONE_ROOT` says how the nucleus stays visible while a program runs.** x86-64 has one
  root for all addresses, so every program's first table repeats the nucleus's half.
  AArch64 has a second root (`TTBR1`) for it, and nothing is repeated.

## Add something

1. Write the sentence in `arch/NAME.h` first: what does the caller get, on every
   processor? If it cannot be said without the name of a register, it does not belong
   here.
2. Write both versions. If one processor needs nothing, it gets an empty function with
   the reason (`code_ready()` on x86-64).
3. `tools/build.sh && python3 tools/aarch64/build.py` compiles both.
4. `tests/run.sh one_place arm_labs arm_programs arm_many` and the test of your change.

What QEMU cannot show has to be read in the manual. It has no caches, so a forgotten
`dc cvac` works there. It works under KVM on a new Arm processor as well, because the
hypervisor can have all memory of a guest cached. Say so in a comment.

**Reach the registers of a device through `device.h`**, and not through `volatile`. A
compiler may join such an access with the calculation of its address, and KVM cannot
imitate a register for that instruction.

**A test that passes in QEMU is half of the answer.** On 28 December 2026 everything
worked there that we had tried with devices. On a real Arm processor under KVM an answer
took 600 ms instead of 4, because no interrupt of the USB controller arrived, and one
start of 40 slept for ever. Both were our mistakes. `tools/aarch64/far.sh HOST` runs the
Arm tests on such a computer.
