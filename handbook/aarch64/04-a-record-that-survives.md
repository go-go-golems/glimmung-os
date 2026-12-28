# Lab 4 · A record that survives

[Arm handbook](README.md) · [Main lab 4](../04-a-record-that-survives.md) · [Previous](03-when-an-instruction-fails.md) · [Next](05-two-kernels.md)

A run is over and the VM has disappeared. Can we still decide whether
its third event was complete? Start with the bytes Linux kept.

## What you will see

In our captured hang the 40 bytes at offset 88 were

```text
6c 53 09 40 00 00 03 00  9a f0 04 00 00 00 00 00
00 a0 0d 40 00 00 00 00  f5 03 00 00 00 00 00 00
03 00 00 00 00 00 00 00
```

Your counter and seal will differ. The reconstructed number should be 3.

## What you need to know

[Main lab 4](../04-a-record-that-survives.md) makes a crash record survive
a guest reset. In this exercise the host saves a prefix of the event ring
before ending the VM. The guest never asks firmware to write a variable.
A snapshot answers what was in RAM when the host stopped the processor.
It cannot recover an earlier crash after RAM is gone.

## Building it

The first eight bytes count events begun. Each entry in
[events.h](../../lib/kernel/events.h) occupies another 40 bytes. The
third starts at `8 + 2 × 40`. Read four little-endian 64-bit words, then
two 16-bit fields and four unused bytes. Glimmung combines the number
with the clock, both arguments, kind and processor. Applying the same
exclusive-or operations again recovers the number.

## Try it

```sh
python3 - <<'PY'
import struct
p = open("out/session/hang/events.bin", "rb").read()
seal, t, a, b, k, cpu, _ = struct.unpack_from("<QQQQHHI", p, 88)
print(seal ^ t ^ a ^ b ^ (k << 48) ^ (cpu << 32), hex(a), b)
PY
```

For the recorded build expect `3 0x400da000 1013`. The take succeeded.
The next event returns the same page.

## Questions

1. Could changing two fields together fool this check?
2. What should the real Arm crash record keep across a reset?

## How we know

Run `python3 -B tools/aarch64/test.py out/session -v`. The test
`test_valid_seal_wrong_payload` flips the same bit of the seal and the
address. The decoder still rejects the wrong allocation.

## Answers

1. Yes. The seal detects many incomplete records and carries the sequence
   number. Field checks and independent ownership accounting still matter.
2. Keep the build ID, run identity, architecture tag, saved state, fault
   description and a bounded log. Give [crash.h](../../boot/crash.h)
   a register format for Arm. Test read, validation, one-time consumption
   and repeat-crash limits with disposable VM firmware storage first.
