# The Glimmung lab handbook for AArch64

Can we still find a bad store when the kernel has lost its stack? Can a
second processor answer an interrupt? Will it answer if we keep IRQs
masked? You can try all three on Linux without changing the boot order.
You can also take the same guest to an Arm Linux machine and try KVM.

The [main handbook](../README.md) builds Glimmung for the Framework Laptop
12. Keep it open. Each Arm chapter has the same number and points to the
part of the original that stays true. The [porting guide](porting.md)
names the next pieces of code, Linux sources and hardware checks.

## What we are building

The F12 and Arm now call the same [kernel_main](../../nucleus/main.c).
Both call `kernel_start`, build a frame bitmap, check page tables, read
settings and dispatch a trial. On Arm the [bootstrap](../../arch/aarch64)
boots a raw Arm64 Image under QEMU. One CPU starts the nucleus.
The two-CPU trials bring up the other via PSCI, sharing one address
space and using private normal and exception stacks.

The [Arm walker](../../arch/aarch64/walk.c) rejects a contradiction
before the first frame is handed out. An independent
[Linux reader](../../tools/aarch64/walk.py) translates addresses after a
hang. We can now save integer state, deliver virtual timer interrupts,
and exchange software interrupts on GICv3. Linux is the independent
observer in chapters 5–9. The EFI loader, persistent crash records
and separate monitor image have yet to move to Arm.

## The labs

| Arm chapter | What you can try now | Still to build |
|---|---|---|
| [1. The first line](01-the-first-line.md) | Boot a raw Arm64 Image | Arm UEFI loader |
| [2. Which memory is free?](02-which-memory-is-free.md) | Walk TTBR1 and test every free frame | Firmware memory map on real hardware |
| [3. When an instruction fails](03-when-an-instruction-fails.md) | Explain six fatal faults and resume one breakpoint | Nested recovery and user state |
| [4. A record that survives](04-a-record-that-survives.md) | Check saved bytes after QEMU exits | Guest crash record across reset |
| [5. Two kernels in one machine](05-two-kernels.md) | Start CPU 1, exchange IRQs and walk captured tables | Separately mapped monitor |
| [6. When a kernel hangs](06-when-a-kernel-hangs.md) | Leave an IRQ pending and inspect both CPUs | Independent native stop and replacement |
| [7. The first frame from outside](07-the-first-frame.md) | Trace the virtual timer through GICv3 | Receive a packet via virtio-net |
| [8. Ask from another computer](08-ask-from-another-computer.md) | Recover both saved contexts over QMP | Glimmung's network protocol |
| [9. Watch in the browser](09-watch-in-the-browser.md) | Read twelve snapshots and compare memory use | Live controls and persistent history |

## How to work through a lab

Use the current checkout. The numbered `tools/lab` tags belong to the main
handbook. Work from the repository root. On Ubuntu the tools are available
as packages.

```sh
sudo apt install python3 qemu-system-arm clang lld binutils-aarch64-linux-gnu
python3 tools/aarch64/build.py
python3 tools/aarch64/run.py --accel tcg --save out/session
python3 -B tools/aarch64/test.py out/session -v
python3 -B tools/aarch64/view.py out/session >out/frames.html
```

Open `out/frames.html` locally. Compare `smp` with `masked` first. Keep
`out/session` for the worked examples. Each new capture needs a new path.
On the project's shared desk machine use `SHORT=1 tools/careful.sh` before
the simulator command. Tests start one VM at a time with 256 MiB of RAM.
Do not run the VM as root.

## Tools

`build.py` uses Clang, LLD and GNU binutils. With native Arm GNU binutils,
`CROSS_COMPILE='' python3 tools/aarch64/build.py` uses the unprefixed tools.
If CC or LD are set globally, select `CC=clang LD=ld.lld`. Use Python 3.9+
on Linux. The [recorded run](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/irq-tcg.txt)
used Clang and LLD 19.1.7, binutils 2.44 and QEMU 10.0.13 on x86-64.

`run.py` starts 24 disposable guests, one at a time. Four ordinary
boots finish by themselves and eight must refuse a specific broken
map before running a trial. Linux stops the other twelve via QEMU's
machine protocol (QMP), verifies the registers, memory and events,
and ends each VM. Six of these have intentional fatal faults. The
others demonstrate a timer, two interrupt routing cases, a hang, a
leak and its fix. Only `smp` and `masked` request two CPUs.

Compare delivery with a pending interrupt that stays masked.

```sh
python3 tools/aarch64/run.py --accel tcg --test smp
python3 tools/aarch64/run.py --accel tcg --test masked
```

`--test hang` selects the single-CPU wait. Use `--timeout 45` on a slow
host. You can also run without `--save`. QEMU's human-readable register
format can change. The check fails explicitly if it cannot recognize it.

Walk a symbol from Linux and compare one valid boot with a broken one.

```sh
python3 tools/aarch64/walk.py out/session/hang kernel_main
python3 tools/aarch64/run.py --accel tcg --test memory
python3 tools/aarch64/run.py --accel tcg --test missing
```

Earlier captures have a different event sequence and address
layout. Use a fresh capture and the matching ELF for these chapters.

On a Linux AArch64 host, check the machine separately from the guest.

```sh
python3 tools/aarch64/hostcheck.py >out/host.json
python3 tools/aarch64/run.py --accel kvm --save out/accelerated
```

A forced KVM run reports an error if unavailable. Automatic selection
prefers KVM on Arm when the user has access and picks TCG otherwise. A
successful software run says nothing about host virtualization support.
Read the [porting guide](porting.md) before interpreting hardware results.
