# Changelog

## 2026-12-28

Planned a small experiment alongside the first two milestones. The F12
stays the main machine.

Added a QEMU virt guest and a Linux observer. Shared the leak and tidy
trials, checked the x86 nucleus link and tested the Arm guest under TCG.
Added a read-only host survey and a local HTML comparison. Wrote the
nine Arm companion labs and the guide for the rest of the port.

## 2026-12-28 · Shared nucleus

Boot kernel_main at a high address. Check the active TTBR1 tree and
the bitmap before a trial. The host saves translations as well as the
events and log. Updated all nine Arm chapters and checked the main
handbook links. The original four-boot transcript describes the earlier
fixture. The 15-boot run is in sources/nucleus-tcg.txt.

## 2026-12-28 · Interrupts and two CPUs

Added EL1 integer exception frames, fault trials and an exact breakpoint
return. Discovered and mapped GICv3, delivered two virtual timer IRQs,
started CPU 1 with PSCI and checked SGI 1 in both directions. Added a
second boot keeping the interrupt masked. The Linux reader checks
both CPUs and shows interrupted and paused state separately. Updated
the nine companion labs, porting guide and [evidence](sources/irq-tcg.txt).

## 2026-12-28 · Two independently linked Arm kernels

Reserve CPU 1 and the last 2 MiB on paired boots. CPU 0 runs the
same nucleus. The observer reads the failed store, last event, log
and integer context through a bounded read-only window. A fresh serial
poll works even if the writer never publishes a terminal record. Added
two-root inspection to the shell and offline viewer and refreshed
the nine Arm labs. See the [28 boots](sources/monitor-tcg.txt) and
[stale build check](sources/monitor-mismatch.txt).
