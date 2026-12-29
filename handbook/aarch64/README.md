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

The F12 and Arm run the same nucleus. Both call
[kernel_main](../../nucleus/main.c), build a frame bitmap, check page tables,
read settings and start a trial or the first program. What a processor has to
provide for that is written down once, in [arch/](../../arch/README.md). On Arm
the [bootstrap](../../boot/virt) boots a raw Arm64 Image under QEMU. One CPU
starts the nucleus, and up to three more run programs with it.
The `smp` and `masked` trials bring up CPU 1 in the same address space.
Four more trials use PSCI to start a [second kernel](../../monitor/observer)
on CPU 1. It has its own address space, stack, boot record, log and
exception vectors.

The [Arm walker](../../nucleus/aarch64/walk.c) rejects a contradiction
before the first frame is handed out. An independent
[Linux reader](../../tools/aarch64/walk.py) translates addresses after a
hang. We can now save integer state, deliver virtual timer interrupts,
and exchange software interrupts on GICv3. The monitor answers
questions over PL011. Linux stops both processors afterwards and checks
the answers.

**[Programs on Arm](programs.md)** goes further: isolated programs that send each
other messages, are replaced while others wait, and run JavaScript. With
`UEFI=1` the machine starts by firmware and our own loader, keeps the record of a
crash across a restart, and answers over a USB network adapter. With
`monitor=on` the [full monitor](../../monitor/README.md) of the main handbook runs, and
its labs 5 to 9 work on Arm as well.

## The labs

| Arm chapter | What you can try now | Still to build |
|---|---|---|
| [1. The first line](01-the-first-line.md) | Boot a raw Arm64 Image, or by UEFI | A start without a hypervisor |
| [2. Which memory is free?](02-which-memory-is-free.md) | Walk TTBR1 and test every free frame | Firmware memory map on real hardware |
| [3. When an instruction fails](03-when-an-instruction-fails.md) | Explain six fatal faults and resume one breakpoint | Recovery in the middle of a kernel |
| [4. A record that survives](04-a-record-that-survives.md) | Check saved bytes after QEMU exits, and `UEFI=1 … trial=null` for a record across the reset | The same on real firmware |
| [5. Two kernels in one machine](05-two-kernels.md) | Fault on a store to the monitor and compare both roots. `monitor=on` replaces | A start without a hypervisor |
| [6. When a kernel hangs](06-when-a-kernel-hangs.md) | Ask the monitor about a masked wait. `monitor=on trial=hang` holds it | A stop of a processor that hears nothing |
| [7. The first frame from outside](07-the-first-frame.md) | Trace the virtual timer through GICv3. `network=on` receives with the USB driver | A network chip of a real computer |
| [8. Ask from another computer](08-ask-from-another-computer.md) | Ask CPU 1 over serial, then check with QMP. `tools/glim` asks the nucleus over HTTP | |
| [9. Watch in the browser](09-watch-in-the-browser.md) | Read sixteen snapshots and compare memory use | Live controls and persistent history |

## How to work through a lab

Use the current checkout. The numbered `tools/lab` tags belong to the main
handbook. Work from the repository root. On Ubuntu the tools are available
as packages.

```sh
sudo apt install python3 qemu-system-arm clang lld llvm
python3 tools/aarch64/build.py
python3 tools/aarch64/run.py --accel tcg --save out/session
python3 -B tools/aarch64/test.py out/session -v
python3 -B tools/aarch64/view.py out/session >out/frames.html
```

If you are not root, `tools/aarch64/get-qemu.sh` unpacks the simulator into
`out/arm-sim`, and the tools find it there.

Open `out/frames.html` locally. Compare `neighbour` with `watch-hang` first. Keep
`out/session` for the worked examples. Each new capture needs a new path.
On the project's shared desk machine use `SHORT=1 tools/careful.sh` before
the simulator command. Tests start two VMs at a time with 256 MiB of RAM each,
or as many as `--jobs` says. `tests/run.sh arm_labs` does all of this at once.
Do not run the VM as root.

## Tools

`build.py` uses Clang, LLD and LLVM's tools for object files. With
`CROSS_COMPILE=aarch64-linux-gnu-` it takes GNU binutils instead.
If CC or LD are set globally, select `CC=clang LD=ld.lld`. Use Python 3.9+
on Linux. The [recorded run](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt)
used Clang and LLD 18.1.3 and QEMU 8.2.2 on x86-64. The pull request that began
this track had used Clang 19.1.7 and QEMU 10.0.13.

`run.py` starts 28 disposable VMs. Four ordinary boots
complete and eight must refuse a specific inconsistent map. The host
stops sixteen others through QEMU's machine protocol (QMP). Four of
those run the same nucleus Image with a separate monitor. These are the
quickest way to see why the second kernel matters.

```sh
python3 tools/aarch64/run.py --accel tcg --test neighbour
python3 tools/aarch64/run.py --accel tcg --test watch-hang
```

| Trial | Nucleus | Monitor |
|---|---|---|
| `neighbour` | Store to a page kept back | Reports the instruction and intact private word |
| `watch-stack` | Fault in a stack guard | Copies the 320-byte trap record |
| `watch-hang` | Wait with IRQs masked and no terminal flag | Answers the host and declines to claim a snapshot |
| `watch-memory` | Write and return every free frame | Checks the final event after ring wrap |

The loader places `out/arm64/Monitor` at `0x4fe01000` in those four VMs.
The associated ELF is `monitor.elf`. The standalone kernel still uses
`Image` and `lab.elf`. The build emits both sets. Keep each capture
and both matching ELFs together.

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
