## What it solves

A kernel that faults has lost the machine: the processor resets, memory is gone, and the laptop has no serial port. The milestone makes the next boot report **which build crashed and at which instruction**, then maps that address to source on the developer machine. The key move is to store only a small binary record in a UEFI firmware variable; names and line numbers stay offline.

## How it works

- The loader starts first. It checks a UEFI variable for a crash record, then loads and jumps into the nucleus.
- The nucleus first runs under permissive page tables containing low addresses, then switches to stricter tables. Address `0x10` is now unmapped, so a null write faults instead of silently working.
- The fault handler captures the processor’s exception frame, register state, CR2, and a bounded RBP backtrace.
- To call UEFI runtime services, it temporarily restores firmware-compatible state: permissive tables, SSE configuration, a reserved stack, and the Microsoft calling convention.
- It writes the 512-byte record with `SetVariable`, then calls `ResetSystem`.
- On the next start the loader prints the record, appends it to a disk file, clears the variable, and starts the nucleus. `tools/where` combines the build ID and address with saved symbols.

## Normal use and failure path

A clean boot has no record. The loader jumps to the nucleus, which switches to the strict tables and runs.

The failure path is: a planted write to `0x10` causes a page fault; the handler records the fault address and callers; it prints and stores the record; the machine resets; the loader sees the record and reports it; the developer runs `tools/where <build> <address>` and gets `trial_null, nucleus/trials.c:37`.

## What ran, and what is still proposed

From the draft, the demonstrated work ran in **QEMU with KVM**, including the null fault, the crash record, the loader report, address lookup, the memory-range trials, the missing-stack-entry failure, the optimized-away division, the tail-call backtrace error, and checksum bit flips. Most of these are described rather than shown as commands and output.

Still untested or explicitly open:

- The Framework Laptop itself. Only QEMU firmware is demonstrated.
- A power failure during `SetVariable`.
- A kernel that hangs rather than faults; that is the next milestone.
- Real flash-endurance behavior for the three-crash limit.
- Whether the laptop’s runtime services tolerate the restored page tables or refuse the variable write.

## What I would try first

Run `tools/build.sh`, then `tools/qemu.sh trial=null`, and check both the loader report and `tools/where`. Then run `trial=stack`, because it exercises the reserved stack and the backtrace limit. After that I would deliberately break a passing check—remove an entry from the used-memory list or suppress the `end of run` marker—to confirm the test now fails.

## Where I had to guess or jump ahead

> “The processor looks for a function that handles the mistake. If it finds none, it tries to report that, fails again, and resets the machine.”

I read “function” as an entry in the interrupt descriptor table and the second failure as a double fault escalating to a reset. But neither the table nor the double/triple-fault sequence has been introduced. I needed that mechanism earlier.

> “We build two sets. Both contain the nucleus at the top of the address space. Only the first one also contains the low addresses.”

I read this as two page-table trees: one maps firmware/loader low memory and the nucleus; the strict one maps only the nucleus. The nucleus switches trees, and the handler switches back. What is missing earlier is how page tables form a tree, how the switch is performed, and why the handler still has access to the permissive set.

> “The processor puts five values on the stack, among them the address of the instruction, and for a page fault also a number that says what was tried. Our first instructions add the 15 general registers.”

I interpreted this as the hardware interrupt frame followed by an assembly entry stub saving general registers. But the count is ambiguous: are there five values plus the error code, or five including it? Which stack is used? In what order? A C reader needs the exact frame layout and the entry stub before the backtrace section.

> “For "called from", the handler follows a chain on the stack: each function begins by saving the register RBP and pointing it to the saved value, and next to it lies the address to which the function returns.”

I read this as a frame-pointer chain, with the handler trusting only addresses inside the stack and walking toward callers. I needed a small stack diagram, the compiler flag that guarantees frame pointers, and the direction of “further up.” The later tail-call problem makes more sense only after that.

> “The record is filled in and printed first, and the tables change afterwards. A second fault during all this does not try to store anything. It restarts the machine immediately.”

I read “printed” as console output before the UEFI call, and the table change as preparation for that call. But where does console output go while the strict tables are active? And how is a second fault detected—presumably a guard flag, but that is not named? If “printed” instead means written into the record buffer, the wording is misleading.

> “The loader prints the record, appends it to a file on the disk, and erases it, in this order.”

Then later:

> “A kernel that crashes at every start would write the flash chip again and again, so the record counts. After three crashes in a row the loader starts nothing.”

I cannot make the crash streak persist from this description. If the loader erases the record before starting the next nucleus, where is the previous count kept for the next crash? There must be a second persistent counter or a different update order, but the text never names it. I also needed the rule for resetting the streak after a successful boot and the recovery procedure after three failures.

> “The page tables also say which memory the kernel uses, and they are made in another way, by the code that maps the nucleus. Every page that they show as part of the nucleus or its stack has to be in the list of used ranges.”

I read this as a cross-check between the allocator’s “used” ranges and the page-table mappings for known kernel regions. What is unclear is how a page-table entry identifies itself as “nucleus” or “stack,” and which regions qualify. The draft admits that used-but-unmapped memory needs a manual entry; that limit should be more prominent.

## Claims that go beyond the evidence shown

- The three-crash shutdown is asserted and explained only by a calculation that is not shown; no two- or three-crash run appears, and the counter-persistence problem above is unresolved.
- The claim that the earlier kernel “had switched SSE on long before, for other purposes” is historical and causal, but no code, commit, or trace is shown. “We could not see the reason” followed by an explanation is still an inference.
- The old-build symbol lookup after changing the source by ten lines is stated without output. It also depends on the claim that the build script keeps symbols for “every build,” which is not demonstrated.
- The checksum result—4,096 bits flipped and every change detected—and the repaired test checks are stated as completed, but no commands or results are shown. In particular, there is no before/after run showing the repaired check failing on the bad case.
- The line count, course-lab experiments, and “QEMU’s firmware kept every record” are broad assertions rather than evidence presented in the draft. The laptop behavior is correctly left open, so the headline capability remains a simulation result.

<summary>
This turn: Reviewed the milestone draft as a C/kernel newcomer, tracing the design, failure path, first-run steps, confusing passages, and evidence gaps.
Session so far: Single document review; no repository changes or commands run.
Issues: Crash-streak persistence is unexplained, the CPU exception-frame and page-table transitions need earlier detail, and several claims rely on unshown test output or hardware not yet tried.
Next steps: Reproduce the null trial, try the stack trial, deliberately break a check, and clarify the crash-counter lifecycle and runtime-call ordering.
</summary>
