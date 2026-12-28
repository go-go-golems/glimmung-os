---
Title: Diary
Ticket: GLIM-ARM64
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Arm guest experiments, observed errors, decisions and retests.
LastUpdated: 2026-12-28T17:19:00-05:00
WhatFor: Follow the AArch64 lab from the first instruction to a stopped guest.
WhenToUse: When working on the Arm port or comparing it with the x86 labs.
---

# Diary

## 28 December 2026 · Why start outside the guest?

The first question was how much can run while Linux still owns the
physical computer. I read the roadmap, the nine main labs and the build,
startup, memory and monitor paths at `143948a91`. The version 4 handoff
carries an x86 port and APIC numbers. The image check assumes machine 62.
Even the two byte-copy routines use x86 instructions. I chose a raw Image
for the first test. EFI and a real boot record come later.

## The first fault arrived before the first character

A prototype built with Clang 19 stopped without output. QEMU's
`-d int,guest_errors` reported a data abort at EL1. In that earlier build
ESR was `0x96000021`, FAR `0x48000174` and ELR `0x40081c40`. Disassembly
of `pair` showed `ldr x8, [x0]`. I had expected two cell loads. The
compiler combined them into one unaligned 64-bit access. Strict alignment
fixed it. I kept `-mstrict-align` for the early translation unit as well
as the rest of this tiny program.

The next trace reported `PL011 data written to disabled UART` even though
QEMU had printed the characters. I enabled the UART and transmitter
explicitly. The next normal run showed the intended breakpoint,
exception return and PSCI call.

## The observer

The first QMP socket reported `Failed to create Unix socket: Operation
not permitted` in the isolated test environment. QEMU is already a child
of the observer. Two private pipes suffice. When QMP stops the VM, save
its PC and PSTATE, a short ring prefix, and exactly as much log as the
UART printed. DWARF diagnostics in the mixed assembly and C build led to
using DWARF 4 line tables for C and no debug lines for the entry assembly.
`addr2line` then located the three instructions of the wait loop.

## Moving the experiment into the tree

An early standalone build adapted staged source copies. The reviewed
tree compiles the shared C files directly. I moved the memory balance
trials into `nucleus/memory/balance.c`. The first comparison timed out
with `FAILED: waiting for guest marker`. The log contained a literal
backslash and n. Fixing the newline in the test protocol let all four
runs finish.

I used the x86 flags and the shared and nucleus object lists from
`tools/build.sh` to compile and link the F12 nucleus. The ELF contained
`kernel_main`, `frames_agree` and both balance trials. I did not run the
x86 KVM suite. The Arm evidence came from one QEMU 10.0.13 TCG vCPU on
a separate x86-64 Linux worker, one VM at a time at low priority.
Clang and LLD were 19.1.7 and binutils was 2.44.

## Evidence and limits

- [Four boots](../sources/qemu-tcg.txt) and [ten checks](../sources/tests.txt).
  Guest Image SHA-256 was
  `e18cbbc25440ca3b29be21030a7467dec84985df4da6f212840598e32e410dcc`.
- The stalled PC was `0x400816c0`. The independently read PSTATE had the
  masks set. The host replayed 206 and 207 events for the two trials.
  Only allocation 41 remained in the first run.
- I ran the shell examples from the nine companion chapters. The device
  tree contained 32 transport strings with no NIC attached. The tidy
  return of `0x40103000` was event 148.
- The ACPI tests use constructed bytes. There is no physical-machine dump
  in this ticket. Forced KVM was rejected on this x86 host as intended.
  Native boot, real Arm KVM and guest firmware persistence remain open.

## 28 December 2026 · The same nucleus on both processors

The next question was whether the real memory trial could run without
giving away a page of its own stack. We went from a 4 MiB fixture to the
256 MiB described by QEMU. The physical Image starts at 0x40080000 and
its ELF starts at 0xffffffff80000000. Low instructions set up both views,
branch high and turn off low walks. Both targets enter nucleus/main.c.

### Two chances to use a high address too early

The first normal boot printed nothing. QEMU reported a data abort from
EL1 with ESR 0x96000000, ELR 0x40081c90 and FAR 0xffffffff80006018.
Disassembly showed a load through the global offset table. The compiler
had fetched a high pointer to board even though translation was off.
The small static code model and a linker check for a nonempty GOT fixed
that case.

Normal boot worked. A named trial still faulted. With instruction tracing
enabled the store in the format writer at 0x40082a20 was going to
0xffffffff80042380. A local initializer had supplied the high address of
the settings buffer. I copied the bounded name into the boot record
directly. Both addresses above concern the failing development builds.

### What passed

The [new transcript](../sources/nucleus-tcg.txt) uses the same simulator
and compiler versions as the first experiment. The Image SHA-256 is
030d7d72f8913fe6b18e4d1d39e9dbae40f486e985ec029fbf09e9074993e82f.
We ran 15 boots including eight specific refusals. The shared memory
trial returned 64,921 pages. Omitting the last stack page led to the
expected refusal at 0x400dc000. The stopped VM's table dump translated
kernel_main to 0x40083394. The independent reader also checked every
page of the requested event and log spans.

The [offline checks](../sources/nucleus-tests.txt) include a corrupted
second page and the nine companion links. I ran the chapters' shell
examples on a fresh build. The x86 nucleus linked with the repository
flags. I ran the memory and event functions from tests/run.sh on the
[host](../sources/x86-shared.txt). LeakSanitizer failed under tracing,
so the memory rerun used ASAN_OPTIONS=detect_leaks=0 with ASan and UBSan
still enabled. No x86 KVM suite, hardware or Arm KVM run took place.

## Two stacks and one interruption

The guard trial places SP sixteen bytes inside the missing page. Saving
the first register there would cause a second fault. The vector now
borrows TPIDRRO_EL0 for x0, gets its own stack top from TPIDR_EL1 and
saves SP before any C code runs. QMP found the interrupted SP and FAR
both at 0xffffffffbffefff0 and the current SP in the exception stack.
Another trial uses the same BRK immediate at a different PC. It stops.

The first one-CPU timer run showed pending state before any IRQ. I
armed the timer twice, with a quiet interval after each delivery. The
host can compare the final interrupted PC with the second event.
The two-CPU trace then showed a PSCI call on CPU 0, IRQ and exception
return on CPU 1, then IRQ and exception return on CPU 0. Both parked
inside wait_here afterwards. The two saved stack pointers were different.

At f3adcbf, 23 TCG boots and 22 offline checks passed. That leaves a
gap in the claim about stopping a CPU. A reply from a processor that
agreed to unmask interrupts tells us nothing about one that refuses.
The next experiment withholds the reply while keeping routing the same.

### Keeping the interrupt pending

In the second boot CPU 1 waited after finding the pending bit. CPU 0
heard nothing for 10 ms. Both copies of last_trap stayed zero and the
four event records were start, frames, trial and end. A timeout alone
would also pass if we had never routed the interrupt. Requiring HELD
after reading the pending bit makes that mistake observable.

The first diagnostic printed a literal backslash and n before the
end marker. A substring check accepted the marker. I corrected the
newline and made the two-CPU check require the marker on its own line.

### Reproducing the final evidence

Clang and LLD 19.1.7, GNU binutils 2.44 and QEMU 10.0.13 on Linux x86-64.
The Image SHA-256 is
9d6f02d3db8f21c3949091168d4ad577c2367ede9130b7e307c2a31a61f61ed5.
ELF build ID prefix ec088e2ceeef5177. The [24 boots](../sources/irq-tcg.txt)
include 8 refusals before a trial. Linux inspected 12 VMs with QMP.
The guest returned all 64,893 free frames in the memory trial. The
missing stack reservation was detected at 0x400f8000. The two CPU
trial added mappings for the second redistributor and SGI window.

In a clean build both files matched byte for byte. I ran the examples
in all nine numbered chapters, including addr2line on the interrupted
PC and the walks through both absent guards. All [24 offline checks](../sources/irq-tests.txt)
passed. These include valid seals with wrong CPU and IRQ, a one-bit
change inside the untouched slot and the complete HTML report.

I linked the x86 nucleus and ran the hosted memory and event tests from
tests/run.sh with ASAN_OPTIONS=detect_leaks=0 under tracing. The event
stress reader can fall behind and lose overwritten history. The [run](../sources/irq-x86.txt)
reported zero torn and zero out of order. No full x86 KVM run, Arm KVM,
physical hardware, user-mode exception state or isolated monitor here.

## A question after the crash

The earlier SGI experiment told us CPU 1 could run. It shared its
translation root with CPU 0. The F12 monitor owns the boot CPU. In
this virt lab I kept CPU 0 as the nucleus to use exactly the same raw
Image in both boot modes. The loader can start a separately linked
monitor on CPU 1 before handing over to the nucleus. PSCI now receives
0x4fe01000 as the physical entry and 0x4ffff000 as the context.

### What the other CPU saw

The first direct QEMU trace showed a data abort with ESR 0x96000046
and FAR 0xffff80004fe00000. The monitor printed the same failed store
and answered two serial letters. The manual guest keeps polling for
the next question. The automated host uses QMP to pause it after both
answers and then quits the VM.

The first automated exchange failed with `FAILED: stale serial reply`.
The second receive recognized the suffix of the first response,
before reading the new bytes. Waiting only in the newly appended part
of the transcript fixed it. The host now sends distinct letters one
at a time and checks the answers against the saved private word.

### When the other CPU hears nothing

The initial hang trial also published the terminal flag on its way
to `wait_here`. It tested cooperative publication twice. I moved the
release store into `finish_run`. The hang bypasses it. After seeing
the hang line Linux sends `?`. The observer answers that no terminal
record is available. The physical word was zero in that run and one
after the fault. Only QEMU supplied a current PC for the hung CPU.

A separate direct boot changed bit zero of the first ID byte at file
offset 0x6010 in a disposable copy of Image. The observer read all
20 bytes and [refused the mismatch](../sources/monitor-mismatch.txt)
before making the bootstrap ready. That control bypasses the host
runner's earlier file checks. No original file was changed.

### What passed

The final [run](../sources/monitor-tcg.txt) used QEMU 10.0.13 TCG on
x86-64 Linux with Clang and LLD 19.1.7 and binutils 2.44. The SHA-256
of Image was 431bf151b507d13d77af2382de849b0a580b696399d1e6471b19e9b749b47daa.
Monitor was 9782ba111bfd89516b6dc7bb8bc3ddec647a54bde25845faf91560919aec2f28.
CPU 0 reported the same build in both cases. CPU 1 found the store at
0xffffffff80002aa4, recovered 0xf900001f and answered B and K. The
monitor root was 0x4fe1f000 and the nucleus root was 0x400ce000.

The 28 boots include four paired experiments. [31 offline checks](../sources/monitor-tests.txt)
include a hidden alias, permissions on the observer window and the
surviving suffix of the wrapped event ring. In a clean directory both
ELFs, both raw images and the manifest matched byte for byte. The
shell examples in all nine chapters passed. I linked x86 and ran
the [hosted tests](../sources/monitor-x86.txt) with ASan and UBSan
on memory and ASAN_OPTIONS=detect_leaks=0 under tracing. No full x86
KVM suite, Arm KVM, N16 or DGX Spark run took place.

These experiments assume a trusted loader, two cooperative EL1 address
spaces and one virtual UART whose writers take turns. They show fault
containment under the installed tables. They do not establish control
over deliberate remapping, DMA, physical cache visibility or arbitrary
kernel replacement.
