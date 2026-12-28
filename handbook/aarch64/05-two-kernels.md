# Lab 5 · Two kernels in one machine

[Arm handbook](README.md) · [Main lab 5](../05-two-kernels.md) · [Previous](04-a-record-that-survives.md) · [Next](06-when-a-kernel-hangs.md)

A guest says it has six events. How can another program check those
events without asking the guest to translate an address for it?

## What you will see

The saved hang has 248 bytes of events. On this build the ELF symbol
`the_events` is at `0x40087000`. The address is inside guest RAM.

## What you need to know

Read [main lab 5](../05-two-kernels.md) on memory that the nucleus must
leave alone. The main experiment has two kernels, a monitor and a nucleus.
Here the first independent observer is a Linux process. There is only one
guest CPU. QEMU translates a guest physical address into the host memory
backing this VM. Dereferencing that number in the Python process would
make no sense.

## Building it

[build.py](../../tools/aarch64/build.py) reads symbols from the linked
ELF. Virtual and physical addresses coincide for this guest. Once the VM
stops, `pmemsave` can use the symbol value directly. Replacing the guest
with a higher-half kernel will break that shortcut. The observer will
need a physical handoff or a bounded walker of the saved translation
tables. Every intermediate table must lie in known RAM. An unexpected
entry must never cause a read from a device.

For a second guest kernel, begin with two virtual processors. Reserve
separate memory, stacks and page tables. Start the other CPU through
PSCI using its physical entry and affinity identifier. Let it publish
a ready flag with a release store. Read that flag with acquire ordering
before inspecting anything the CPU initialized. Test that both sides
see the expected exclusions before attempting replacement.

## Try it

```sh
python3 - <<'PY'
import json, os
s = json.load(open("out/session/manifest.json"))["symbols"]
print(hex(s["the_events"]), hex(s["pool"]))
print(os.stat("out/session/hang/events.bin").st_size)
PY
```

## Questions

1. Why is the prefix 248 bytes when the ring holds 4,096 entries?
2. Could a broken EL1 kernel change its own page tables?

## How we know

[run.py](../../tools/aarch64/run.py) pauses the VM before reading RAM.
Compare `inspect` there with [look.c](../../monitor/look.c) in the
main system. The second-CPU design is future work.

## Answers

1. We inspect only the first six entries and the eight-byte count.
   A general reader must handle wrapping, gaps and interrupted writes.
2. Yes. Keeping the monitor out of the direct map catches accidental
   references. Protection against an arbitrary EL1 writer needs an
   independently enforced boundary, such as stage 2 at EL2.
