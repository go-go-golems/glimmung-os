# Lab 9 · Watch in the browser

[Arm handbook](README.md) · [Main lab 9](../09-watch-in-the-browser.md) · [Previous](08-ask-from-another-computer.md)

Which processor handled an interrupt? Which memory frame did the kernel
keep? We can answer both questions by opening a saved run and comparing
the individual events.

## What you will see

Open `out/frames.html` at `neighbour`. The two rows show each
processor's kernel and translation root. CPU 0 is waiting while
CPU 1 is listening for another question. Open the serial transcript
and find the two replies. Compare `watch-stack` and `watch-hang`.
Only the first of that pair has a completed exception snapshot.

Now follow `smp` and `masked`. In one boot
both processors took an interrupt. The other shows no interrupted
registers. Both show where each processor paused. Expand the event
lists and compare the CPU column. In `stack` the failed instruction
and the paused CPU have different PCs. In `timer` two IRQs left only
one snapshot because the last one replaced the first.

Under `leak` and `tidy` there are two sets of 100 cells. Cell 41 has an
outline in the first set. In the recorded run its address is `0x40033000`.
Every cell in the second set has been returned.

## What you need to know

[Main lab 9](../09-watch-in-the-browser.md) asks a live monitor to freeze
a kernel and serve a page. Our page reads a saved run. It works offline
after QEMU exits. There is no server, command button or upload endpoint.
That lets us solve a smaller problem first. How can a browser explain a
difference that the log leaves out?

## Building it

[view.py](../../tools/aarch64/view.py) matches the recorded image hash
to the saved manifest and decodes each binary again. The decoder checks
the sequence numbers, event kinds and CPU. For each memory trial it
adds every taken address to a set, removes each returned address, and
compares the set size with the free count after every operation.

Three records precede the first trial allocation. The 100 takes follow.
The leaking run gives back 99 frames and writes an end record. That
makes `3 + 100 + 99 + 1 = 203`. The tidy run has 204 records. Expand the
event table. Index 41 in the allocation list is event number 45 because
event numbers begin at one.

## Try it yourself

```sh
python3 -B tools/aarch64/view.py out/session >out/frames.html
python3 - <<'PY'
import json
for run in ("leak", "tidy"):
    events = json.load(open("out/session/" + run + "/events.json"))
    p = events[44]["a"]
    returns = [e["number"] for e in events
               if e["kind"] == "give" and e["a"] == p]
    print(run, hex(p), returns)
PY
```

Look up that address in the page. Then search the source of
[the two trials](../../nucleus/trials.c) for `KEPT`. Your
calculation should have reached the same conclusion independently.

## Questions

1. Why do both counts now match the main system's memory balance trials?
2. When would subtracting all the returned addresses from all the taken
   addresses give a wrong answer?

## How we know

[The recorded comparison](../../ttmp/2026/12/28/GLIM-TWO-ARCHES--one-nucleus-on-x86-64-and-aarch64/sources/arm-labs.txt)
shows the free counts and the recovered address. Neither balance trial
wraps its ring. The page uses all sixteen stopped boots of the same
nucleus. The four paired runs also use the second image. In
`watch-memory` only the most recent 4,096 records survive. The
reader checks that suffix against the total event count.
It verifies the binary trap records and QEMU register output each time
it renders. Changing the JSON display files cannot change the page.

## Answers

1. The same nucleus dispatches each trial. Double-return and breakpoint
   tests now get their own boots. The tidy return of allocation 41 is
   event 145. The leak trial never records that return.
2. If a frame is returned and then allocated again, two unordered sets
   lose that history. Replay the events in order. Gaps or overwritten
   entries can leave the result unknown. A live reader also needs a
   run identity and the symbols for the build it is looking at.

Continue with the [porting guide](porting.md) to replace the host's
shortcuts one at a time.
