# The Glimmung lab handbook for AArch64

Can we find a missing frame of memory after a kernel has stopped answering?
You can do that on a Linux computer today. You can also take the same
guest to an Arm Linux machine and try hardware virtualization. You need
neither a spare disk nor a change to the boot order.

The [main handbook](../README.md) builds Glimmung for the Framework Laptop
12. Keep it open. Each Arm chapter has the same number and points to the
part of the original that stays true. The [porting guide](porting.md)
names the next pieces of code, Linux sources and hardware checks.

## What we are building

The F12 and Arm now call the same [kernel_main](../../nucleus/main.c).
Both call `kernel_start`, build a frame bitmap, check page tables, read
settings and dispatch a trial. On Arm the [bootstrap](../../arch/aarch64)
hands over one CPU with a high stack and an upper-half address space.
The loader still boots directly from an Arm64 Image under QEMU.

The [Arm walker](../../arch/aarch64/walk.c) rejects a contradiction
before the first frame is handed out. An independent
[Linux reader](../../tools/aarch64/walk.py) translates addresses after a
hang. Linux is still the observer in chapters 5–9. The F12 EFI loader,
general crash handler and second kernel have yet to move to Arm.

## The labs

| Arm chapter | What you can try now | Still to build |
|---|---|---|
| [1. The first line](01-the-first-line.md) | Boot a raw Arm64 Image | Arm UEFI loader |
| [2. Which memory is free?](02-which-memory-is-free.md) | Walk TTBR1 and test every free frame | Firmware memory map on real hardware |
| [3. When an instruction fails](03-when-an-instruction-fails.md) | Take one precise breakpoint and return | General trap frames and fault trials |
| [4. A record that survives](04-a-record-that-survives.md) | Check saved bytes after QEMU exits | Guest crash record across reset |
| [5. Two kernels in one machine](05-two-kernels.md) | Translate high symbols using captured page tables | A second kernel and CPU startup |
| [6. When a kernel hangs](06-when-a-kernel-hangs.md) | Locate a masked wait from Linux | Independent native stop and replacement |
| [7. The first frame from outside](07-the-first-frame.md) | Inspect the virtual device tree | Receive a packet via virtio-net |
| [8. Ask from another computer](08-ask-from-another-computer.md) | Follow a local QMP request | Glimmung's network protocol |
| [9. Watch in the browser](09-watch-in-the-browser.md) | Compare two runs offline | Live controls and persistent history |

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

Open `out/frames.html` in a browser. It reads no network resources. Keep
`out/session` for the worked examples. Each new capture needs a new path.
On the project's shared desk machine use `SHORT=1 tools/careful.sh` before
the simulator command. Tests start one VM at a time with 256 MiB of RAM.
Do not run the VM as root.

## Tools

`build.py` uses Clang, LLD and GNU binutils. With native Arm GNU binutils,
`CROSS_COMPILE='' python3 tools/aarch64/build.py` uses the unprefixed tools.
If CC or LD are set globally, select `CC=clang LD=ld.lld`. Use Python 3.9+
on Linux. The [recorded run](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/nucleus-tcg.txt)
used Clang and LLD 19.1.7, binutils 2.44 and QEMU 10.0.13 on x86-64.

`run.py` starts 15 disposable guests. Four complete normally, three stop
for inspection and eight must refuse deliberately inconsistent tables
or reservations. A refusal only passes if its specific diagnostic appears
before any memory trial and the VM exits cleanly. A timeout fails. The
host stops `hang`, `leak` and `tidy`, reads their memory, then ends those
VMs. `--test hang` selects a single trial. Use `--timeout 45` on a slow
host. You can also run without `--save`. QEMU's human-readable register
format can change. The check fails explicitly if it cannot recognize it.

Walk a symbol from Linux and compare one valid boot with a broken one.

```sh
python3 tools/aarch64/walk.py out/session/hang kernel_main
python3 tools/aarch64/run.py --accel tcg --test memory
python3 tools/aarch64/run.py --accel tcg --test missing
```

Older 4 MiB lab captures have a different event sequence and address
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
