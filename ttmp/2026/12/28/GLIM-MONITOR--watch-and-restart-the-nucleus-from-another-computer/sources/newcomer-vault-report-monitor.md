# A model's reading of the draft "Holding, reading and replacing a running kernel"

deepseek-4.1-flash, 28 December 2026, with nothing but the draft. The report was revised once afterwards.

## What it solves and how

A kernel that waits forever with interrupts disabled produces no crash and no record. The report’s solution is a second kernel, the monitor, on its own CPU. It can:

1. Hold a nucleus CPU using an **NMI**, which `cli` cannot block.
2. Read the held CPU’s registers and interrupted instruction pointer from shared memory (`the_stop`).
3. Resolve that address to a function name using the nucleus ELF still held by the monitor, and to a source line using per-build debug files on the developer’s machine.
4. Unwind the nucleus stack by following saved `RBP` frame pointers.
5. Read the nucleus’s memory by walking its page tables as data, without loading them into the monitor CPU.
6. Resume and, later, replace the nucleus without rebooting: stop all nucleus CPUs with INIT, park them in a monitor loop, overwrite nucleus memory, then start the new image.

The key design choice is that the observer does not depend on the observed kernel still working.

## Normal use trace

1. The monitor starts on CPU 0, prepares the nucleus image, starts nucleus CPU 1, and listens for `tools/glim` requests.
2. `tools/glim freeze` sends `POST /freeze`.
3. The monitor sets `wanted = 1` in the shared `the_stop`, then sends an NMI only to nucleus CPUs whose state is `RUNNING`.
4. The nucleus NMI handler saves registers and the interrupted address, sets state `STOPPED`, and waits in `stop_wait()`.
5. The monitor reads the state and registers, prints the function/line/call chain, and leaves the CPU held.
6. `tools/glim memory <symbol> <n>` walks the nucleus page tables and prints bytes.
7. `tools/glim continue` clears `wanted`, waits until no CPU is `STOPPED`, and lets the nucleus resume at the interrupted instruction.
8. `tools/glim start out/nucleus.elf ...` validates the ELF, sends INIT and a start message to each nucleus CPU so it parks in monitor code, writes the new nucleus and its page tables/stack, then starts CPU 1 in the new image.

## Failure trace

The planted failure is `trial_hang()`: it disables interrupts and loops while `answer` is never written. `freeze` stops CPU 1 inside that loop and reports `trial_hang` at `nucleus/trials.c:76`. `memory trial_hang.answer 4` shows zero, confirming what it waits for.

A second failure happened during replacement: the first implementation overwrote the old nucleus’s memory before sending INIT to nucleus CPU 1. CPU 1 kept executing old instructions/page tables while they were being overwritten, could not continue or report a fault, and reset the machine. The script reported:

```text
qemu.sh: the machine restarted without a crash record
```

The corrected order is INIT/park all nucleus CPUs first, then overwrite memory.

## What ran, what is only proposed

**Actually ran, per the report:** QEMU 8.2.2 with KVM, three virtual CPUs, one running nucleus CPU. Holding was observed in 101 looks with 3–8 µs latency. The 100-replacement test kept free-page counts equal. A 2,067-round network run made 4,134 requests with no failures and a 67 ms maximum. A headless browser test had 20 checks; screenshots exposed additional issues. A hand-inserted script was blocked by CSP.

**Proposed or absent:** SQLite run history; checksum/ABI validation of `stop.h`; nucleus stopping its own sibling CPUs after a crash; stopping DMA devices before replacement; per-CPU NMI handler stacks; any bare-metal laptop run; any timing or firmware behavior on the real machine; protection of the monitor from a nucleus that deliberately writes wrong page tables.

## What I would try first

Follow the “Try it” section:

```text
tools/build.sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on trial=hang &
tools/glim freeze
tools/glim memory trial_hang.answer 4
```

Then change `trial_hang`, add the `ticks()` include, run `tools/build.sh && tools/glim start out/nucleus.elf trial=hang`, and check the log says `start 2` and `boot 1`. For the harder question, freeze the corrected nucleus twice and compare where it stops and whether its log grows; a single freeze only shows where it is, not that it is stuck.

## Where I first had to guess or jump ahead

- **How the monitor “starts” another kernel.** Quote: “The monitor prepares the nucleus's memory, starts processor 1 in it.” As someone who knows C but not x86 startup, I do not know what “starts” means until the replacement section introduces INIT and a start message. I needed a short explanation of reset/SIPI/INIT and the physical layout early in “Who is where.”
- **Where `the_stop` actually is.** Quote: “It is one structure in the nucleus, `the_stop` in `lib/kernel/stop.h`.” I can see the agreement, but not how the monitor finds its address, how it is initialized before use, or what prevents stale state after a previous nucleus. This must come before the sequence diagram.
- **How the monitor knows which CPUs are nucleus CPUs.** Quote: “The monitor interrupts only processors in this state.” Good rule, but I need the CPU-ID mapping and where the per-CPU state lives before I can follow the NMI step.
- **How a stack is unwound from an interrupt.** Quote: “Each function saves the register RBP at its beginning and points it at the saved value, and next to it lies the address to which the function returns.” I know C, not x86 calling conventions. I needed: which register, which direction the stack grows, how the handler saves the interrupted `RSP`, and whether frame pointers are guaranteed.
- **The split between names and lines.** Quote: “The names come from the monitor. It still has the file from which it started the nucleus…” and “The lines come from the developer's computer… `tools/glim` looks up the build…” This is central architecture, but arrives after the first trace. I needed it in “Who is where,” including what a build ID is and how it is embedded in the nucleus.
- **The page-table example mixes number bases.** Quote: “four numbers of 9 bits and one of 12 bits: 511, 510, 0, 16, and 790 in hexadecimal.” Only `790` is labeled hexadecimal; the first four read as decimal. I needed every value in hex or a clear note that `511` means `0x1ff`.
- **Page-table flag explanation is wrong or at least misleading.** Quote: “The last three digits of an entry and its highest bit are no part of the place. They say, for example, whether the page may be written.” The high bit is the no-execute bit, not the write bit; write permission is a low bit. I needed the actual bits named and separated.
- **“Real memory” is not defined.** Quote: “The table has to lie in real memory… and the page has to be memory, too.” I need the exact predicate: RAM range, not MMIO, not monitor memory? What about huge pages, encrypted memory, or a table entry pointing at valid RAM containing garbage?
- **The page’s per-line build tracking.** Quote: “The page remembers for each line which build wrote it.” I do not know how a log line carries or implies a build ID, or how the page reconstructs that from the monitor’s log format. Needed earlier.
- **Replacement concurrency.** Nothing says whether `freeze`, `continue`, and `start` are serialized. Since replacement is multi-step, I need to know what happens if a request arrives while CPUs are parked or memory is half-written.
- **Browser security.** Quote: “Whoever reaches the monitor could replace the kernel. So every request… needs a key of 32 digits.” I needed: is this over plain HTTP or TLS, where is the key stored, is it compared safely, and can a stale key be replayed? The hash-fragment trick protects the key from the HTTP request line, not from a network observer.

## Claims that go beyond the evidence shown

- Quote: “It never loads them, so damaged tables lead to an answer and not to a fault.” A page table pointing at ordinary RAM full of garbage can produce a wrong mapping or wrong bytes without faulting. The report shows boundary checks, but not that every damaged-table case yields a truthful “nothing mapped” answer.
- Quote: “A processor that has destroyed its table of functions never answers, and then the monitor says ‘does not answer’.” Earlier the report says an NMI with no usable entry can reset the whole machine. A destroyed nucleus IDT seems more likely to reset than to produce a clean timeout, so these two passages conflict or need a sharper distinction. The report also admits this timeout case was never produced.
- Quote: “If something were left behind in each round, it would fall.” The free-page count only detects leaks that reduce the reported free-page accounting. Leaked bookkeeping, overwritten structures, or memory not counted as free would not show.
- Quote: “None of the 4,134 requests failed.” That is one long run under unspecified conditions; it does not establish reliability on a loaded or real machine. The report gives the test conditions only vaguely.
- Quote: “We inserted a program into the page by hand, and the browser refused to run it.” One injection attempt does not prove the CSP policy covers all script sources or that the DOM construction is safe. The actual policy and the injected case are not shown.
- Quote: “No test that existed at the time found any of the first four mistakes.” This is a claim about test history; no test logs or versions are shown here.
- The security model is narrower than the prose suggests. The key protects HTTP endpoints only under unstated assumptions about transport, key secrecy, and network exposure. And “the nucleus has no page table entry for the monitor's memory” protects only against ordinary pointers; the report correctly admits wrong page tables could reach it, but does not say that a malicious nucleus could also map and corrupt the shared `the_stop`.

## Figures I cannot see

I cannot see `_assets/glimmung-monitor-held.png`, so I cannot verify the screenshot claims about the held-state text, log layout, processor panel, memory field, color strip, or buttons. The two Mermaid diagrams are visible only as source in this text, not as rendered figures.
