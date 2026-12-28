# Lab 8 · Ask from another computer

[Arm handbook](README.md) · [Main lab 8](../08-ask-from-another-computer.md) · [Previous](07-the-first-frame.md) · [Next](09-watch-in-the-browser.md)

Suppose no code in the stopped system will run again. Which program can
still answer our request to read its memory?

## What you will see

```text
QMP stopped guest; reading log and events by physical address
PASS host recovered 3 sealed events and matched log
```

## What you need to know

[Main lab 8](../08-ask-from-another-computer.md) carries a request through
Ethernet, IP, TCP and HTTP to the monitor. On Arm today a local Python
program sends JSON to the QEMU process over two private pipes. This is
QEMU's machine protocol, QMP. The VM has no network interface. The
request terminates in QEMU even after the vCPU stops.

## Building it

Read `Monitor.receive`, `request` and `inspect` in
[run.py](../../tools/aarch64/run.py) in that order. The host reads a
greeting and enables QMP capabilities. It checks the VM is running,
requests a stop, waits for confirmation and requests the physical bytes.
QMP can send events between replies. The reader skips those messages and
handles partial lines. Only one command is outstanding at a time.

In this build `the_events` is at `0xffffffff80014008`. The observer
first saves the tables. The [previous walk](05-two-kernels.md) resolves
the event buffer to `0x40094008`. The hung trial has only three records,
`start`, `frames` and `trial`. The read covers 128 bytes.

```python
size = 8 + 3 * 40
pa = check_span(pages, s, "the_events", size)
request(stream, "pmemsave", val=pa, size=size, filename="events.bin")
```

The QEMU process writes that file in its private working directory. The
runner copies results to the requested capture directory after validation.
This is a powerful local control channel. Keep it private.

For `smp`, the host also requests `info registers` twice through
`human-monitor-command`. The `cpu-index` argument selects each CPU.
It checks the reported CPU number, high stack, PC and interrupt mask.
Then it reads 608 bytes at `last_trap`. The first 304 belong to CPU 0,
the next 304 to CPU 1. The [decoder](../../tools/aarch64/frames.py)
compares those slots with events 5 and 4 respectively. The JSON file
presents contexts in interrupt order, CPU 1 followed by CPU 0. The
current register reports are in `regs.txt` and `regs-1.txt`.

## Two waiting times

The first timeout waits for a marker on the serial port. The second bounds
a reply from QEMU. The first can fail before the guest reaches C. The
second can fail after the guest stopped correctly. Knowing which deadline
expired determines which process to inspect.

## Try it

```sh
python3 tools/aarch64/run.py --accel tcg --test hang --save out/one-hang
wc -c out/one-hang/hang/events.bin
python3 tools/aarch64/walk.py out/session/smp last_trap
grep -E 'CPU#|PSTATE=' out/session/smp/regs*.txt
cmp out/one-hang/hang/serial.log <(tail -c +9 out/one-hang/hang/log.bin)
```

Use Bash for the last command. A successful `cmp` prints nothing.

## Questions

1. Why skip eight bytes of the RAM log?
2. Which operations can a later network monitor reuse?

## How we know

[QMP reference](https://www.qemu.org/docs/master/interop/qemu-qmp-ref.html)
defines `stop`, `query-status` and `pmemsave`. The guest-side
[log structure](../../lib/kernel/log.h) specifies the prefix.

## Answers

1. The first word counts bytes written. This short log fits before wrap.
   The host checks the count as well as every character.
2. Keep the sequence of identifying the build, stopping, reading and
   validating. For a remote version implement Glimmung's own authenticated
   operations from the main lab. Do not expose the QMP channel on a network.
