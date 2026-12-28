# Lab 4 · A record that survives

[Arm handbook](README.md) · [Main lab 4](../04-a-record-that-survives.md) · [Previous](03-when-an-instruction-fails.md) · [Next](05-two-kernels.md)

A run is over and the VM has disappeared. Can we still decide whether
its fourth event was complete? Start with the bytes Linux kept.

## What you will see

In the saved leak trial the 40 bytes at offset 128 were

```text
7e bc 22 40 00 00 03 00  6e e1 22 00 00 00 00 00
00 a0 00 40 00 00 00 00  14 fd 00 00 00 00 00 00
03 00 00 00 00 00 00 00
```

Your counter and seal will differ. The reconstructed number should be 4.

## What you need to know

[Main lab 4](../04-a-record-that-survives.md) makes a crash record survive
a guest reset. In this exercise the host saves a prefix of the event ring
before ending the VM. The guest never asks firmware to write a variable.
A snapshot answers what was in RAM when the host stopped the processor.
It cannot recover an earlier crash after RAM is gone.

## Building it

The first eight bytes count events begun. Each entry in
[events.h](../../lib/kernel/events.h) occupies another 40 bytes. The
fourth starts at `8 + 3 × 40`. Read four little-endian 64-bit words, then
two 16-bit fields and four unused bytes. Glimmung combines the number
with the clock, both arguments, kind and processor. Applying the same
exclusive-or operations again recovers the number.

## Try it

```sh
python3 - <<'PY'
import struct
p = open("out/session/leak/events.bin", "rb").read()
seal, t, a, b, k, cpu, _ = struct.unpack_from("<QQQQHHI", p, 128)
print(seal ^ t ^ a ^ b ^ (k << 48) ^ (cpu << 32), hex(a), b)
PY
```

For the recorded build expect `4 0x4000a000 64788`. The take succeeded.
The next event takes another page. The returns begin at event 104.

Try the same offset in `out/session/smp/events.bin`. Event 4 has kind
6, CPU 1 and a second argument of `0x41`. That is the trap number
for "another processor has something for this one", the same as on x86-64. Its first argument is the interrupted PC. The seal includes
the CPU, which matters now that two processors can write events.

## What happens when a ring wraps?

In `watch-memory` the nucleus recorded 64,277 takes and as many returns.
Add start, frames, trial and end for 128,558 events begun. The ring has
4,096 slots. The last event occupies slot `(128558 − 1) % 4096 = 1581`.
CPU 1 looks there and verifies the final seal. Linux checks all 4,096
surviving entries in order. Earlier entries have been overwritten.

```sh
python3 - <<'PY'
import struct
data = open("out/session/watch-memory/events.bin", "rb").read()
n, = struct.unpack_from("<Q", data)
i = (n - 1) % 4096
print(n, i, struct.unpack_from("<H", data, 8 + 40*i + 32)[0])
PY
```

The last number should be 7, the end event. A ring position alone
does not identify a particular run or event.

## Questions

1. Could changing two fields together fool this check?
2. What should the real Arm crash record keep across a reset?

## How we know

Run `python3 -B tools/aarch64/test.py out/session -v`. The test
`test_valid_seal_wrong_payload` flips the same bit of the seal and the
address. The decoder still rejects the wrong trial address.
`test_wrong_irq_with_valid_seal` changes an interrupt number or CPU and
repairs the seal. The reader still rejects the inconsistent route.

## Answers

1. Yes. The seal detects many incomplete records and carries the sequence
   number. Field checks and independent ownership accounting still matter.
2. Keep the build ID, run identity, architecture tag, saved state, fault
   description and a bounded log. [crash.h](../../boot/crash.h) holds all of it,
   with the registers of either processor. What is missing on Arm is a place that
   survives: the kernel has no firmware to give it to. Test read, validation, one-time consumption
   and repeat-crash limits with disposable VM firmware storage first.
