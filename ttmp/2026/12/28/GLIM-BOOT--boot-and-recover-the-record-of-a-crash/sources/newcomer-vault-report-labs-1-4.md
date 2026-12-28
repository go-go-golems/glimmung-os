## What problem it solves, how

A kernel must hand out memory, but the map it gets from firmware and loader can be wrong. A missing "in use" entry produces no immediate error: two owners get the same frame and something crashes later. The report's fix is to compare two sources that were produced independently — the loader's used-frame list plus firmware ranges (→ one bit per frame) and the page tables built by `map()` — at every boot. A frame mapped by the kernel but marked free stops the boot with the frame named. Around that it fixes the early CPU state (own GDT, full register writes, WP bit, IDT, guard/double-fault stack) so the kernel can enforce and report faults instead of silently depending on firmware leftovers.

## Normal use

Firmware gives a 139-entry range list → loader picks a physical base, builds two page-table sets (one identity-mapped low half, one high-only), records used ranges (kernel 36, stack 16, boot record/EFI list/settings 5, tables 15, AP trampoline 2 = 74) in the boot record → `ExitBootServices` → switch CR3 → jump → nucleus installs its own GDT, writes CR0/CR4/EFER/CR3 whole, switches to high-only tables, builds the bitmap (all taken → open usable → close known-in-use), walks its own tables and checks each frame's bit, counts free frames, runs trials.

## Failure trace

1. Loader omits the stack: those 16 frames open as usable; the check finds the stack frame mapped but bit 0 and prints `page at 2024000 is in use as the kernel's stack, but the boot record calls it free` (workstation test).
2. Forbidden write: store to `...4ad0`, page fault #14, IDT entry 14 (`0008`, type `8e`, IST 0), handler decodes "write", prints `page fault at ...: writing to ..., which this page does not allow`; `tools/where` maps the return address to `trials.c:43`.
3. Stack runs into the unmapped guard page → fault while delivering a fault → #DF entry uses `...8e01` (IST 1) to switch to a separate stack.

## Ran vs proposed vs try first

Ran: truncated-ELF rejection; QEMU/OVMF tag `lab-09` 4-CPU run and log; stopped-machine reads of CR3 chain and IDT; workstation 64 MiB test with each of four boot-record entries removed; low-address-removal restart; `lab-03` experiment 2 (#DF); `tools/where`.

Proposed / not shown here: anything on the laptop ("Nothing has run on the laptop yet", "That step is open"); the claim that the real-machine trial misses the missing stack; "worked unchanged for the second kernel"; the "If we began again" reorderings; the "Try it" remove-`USE_STACK` outcome is predicted, not shown.

Try first: `tools/build.sh`, `tools/qemu.sh trial=memory`, `trial=constant`, then read `nucleus/memory/frames.c` `frames_agree()` and `tests/memory.c`, then do the `place_kernel()` removal exercise and compare the QEMU refusal with the workstation messages.

## Where I first had to guess or jump ahead

- First jump, in the opening log: `goes to 1bddc000 and starts at ffffffff80000000` — two addresses before physical/virtual is defined. Needed earlier: one clause that one is where bytes land and the other is what code uses.
- `It still belongs to the loader, and the loader lies at a low address, where the firmware has put it. From this moment that address is translated with our tables.` I read this as: the next instruction fetch itself goes through CR3, so the loader's own low PC must be mapped or the CPU faults on the switch. Needed earlier: fetch is a memory access through the new tables.
- `Only the first set also translates low addresses to themselves.` I had to guess "identity map." Needed earlier: a plain sentence that these addresses map to the same number.
- `It keeps everything else that the firmware had set. If the kernel needs one of those bits, it works, and nobody learns that it needs it.` I read this as: a read-modify-write leaves unknown firmware bits, hiding a real kernel requirement. Needed earlier: registers exist and firmware's values are not a contract.
- `In lab 1 the number of this segment was 38.` I cannot tell decimal 38 from hex 0x38 (index 7 in selector terms). Needed: `0x38`, and a line that long mode still needs a valid GDT descriptor for CS/SS.
- `it writes a second list into the boot record` and later `The boot record is visible only through the addresses that show all memory` — "boot record" is undefined here and "addresses that show all memory" is opaque. Needed earlier: what the boot record is, who reads it, and that the second (identity) table set is what exposes it.
- `Bit 16 of CR0 matters for our frame.` I guessed this is WP making read-only pages read-only for supervisor writes; the mechanism is only shown later in lab 3. Needed earlier: name the bit and the consequence.
- `the page below it is left out of the tables on purpose` — guard page introduced without naming it.

Also `We also believed that a trial on the real machine would find this kind of mistake` contradicts "Nothing has run on the laptop yet." Either "real machine" means the QEMU target (say so) or it is a hardware claim with no evidence.

## Claims beyond the evidence shown

- `the trial ... passes with a missing entry for the stack, and it even passes while it destroys the stack` — asserted here, deferred to another report.
- `The comparison ... has worked unchanged for the second kernel that came later` — later work, not in this report.
- `Only the laptop showed the mistake` and `the laptop's [firmware] does not [set the bit]` — earlier-project observations, unattributed here.
- `The first set of tables shows the first 4 GiB completely` — the 4 GiB figure is not derived in the text.
- `the firmware has left a list of ranges ... 139 entries` — no sample of the list.

## Numbers that do not fit or need a word

- Bitmap: `126,816 frames ... 15,856 bytes`. 126,816 bits = 15,852 bytes. 15,856 only if rounded up to an 8-byte multiple; say so, otherwise it reads as arithmetic error.
- Range table: `109,567 + 6,541 + 5,176 = 121,284`, but the total is `126,816`. The remaining 5,532 frames (about 22 MiB) are never mentioned — presumably non-usable types; one sentence is needed.
- `The 227th call reaches ffffffff bffeff90`, 288 bytes/call, 16-frame (65,536-byte) stack. 227×288 = 65,376, which fits, but the stated address is only 112 bytes below a 64 KiB boundary, i.e. near the top of the stack, not near the overflow. With base `ffffffffc0000000` the 227th frame should land around `bfff00a0`. The stack base is never stated; check the figure.
- `38` (segment) hex/decimal ambiguity noted above.
- `with one processor we got 121,230` vs four-processor `121,205`: a 25-frame difference is given without the per-processor breakdown, so it can only be accepted, not checked.

<summary>
This turn: Reviewed the GLIMMUNG-OS labs 1–4 draft for a C-developer newcomer; explained goal/flow, traced normal and failure paths, separated run vs proposed, listed confusing quotes and unsupported claims, and flagged number mismatches.
Session so far: Single analysis-only turn; no files modified.
Issues: "real machine" contradicts "nothing ran on the laptop"; undefined "boot record"/"identity map"; bitmap 15,852 vs 15,856; range table leaves 5,532 frames unaccounted; 227-call address vs stack size; segment "38" base ambiguous.
Next steps: If wanted, verify against the code (frames_agree, tests/memory.c, stack layout) or turn these notes into review comments.
</summary>
