# Changelog

## 2026-12-28

- Initial workspace created

## 2026-12-28

USB, network and storage run on AArch64 with the programs of x86-64, in the simulator and under KVM. Two mistakes that only the real processor showed are repaired: the ITS read its orders from the wrong page, and a late timer interrupt switched off the next alarm.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/arch/aarch64/gic.c — only a timer whose time is over is switched off
- /home/manuel/code/wesen/go-go-golems/glimmung-os/nucleus/aarch64/its.c — ring of orders aligned to 64 KiB
