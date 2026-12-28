# Lab 9 · Watch in the browser

[Arm handbook](README.md) · [Main lab 9](../09-watch-in-the-browser.md) · [Previous](08-ask-from-another-computer.md)

Which frame did the kernel keep? The guest prints a total. In this lab
you identify the address, even though the guest never prints it.

## What you will see

Open `out/frames.html`. There are two sets of 100 cells. Cell 41 has an
outline in the first set. In the recorded run its address is `0x40103000`.
Every cell in the second set has been returned.

## What you need to know

[Main lab 9](../09-watch-in-the-browser.md) asks a live monitor to freeze
a kernel and serve a page. Our page reads a saved run. It works offline
after QEMU exits. There is no server, command button or upload endpoint.
That lets us solve a smaller problem first. How can a browser explain a
difference that the log leaves out?

## Building it

[view.py](../../tools/aarch64/view.py) matches the recorded image hash
to the saved manifest and decodes each binary again. The runner checks
the sequence numbers, event kinds and CPU. For each trial the observer
adds every taken address to a set, removes each returned address, and
compares the set size with the free count after every operation.

Six records precede the first trial allocation. The 100 takes follow.
The leaking run gives back 99 frames and writes an end record. That
makes `6 + 100 + 99 + 1 = 206`. The tidy run has 207 records. Expand the
event table. Index 41 in the allocation list is event number 48 because
event numbers begin at one.

## Try it yourself

```sh
python3 -B tools/aarch64/view.py out/session >out/frames.html
python3 - <<'PY'
import json
for run in ("leak", "tidy"):
    events = json.load(open("out/session/" + run + "/events.json"))
    p = events[47]["a"]
    returns = [e["number"] for e in events
               if e["kind"] == "give" and e["a"] == p]
    print(run, hex(p), returns)
PY
```

Look up that address in the page. Then search the source of
[the two trials](../../nucleus/memory/balance.c) for `KEPT`. Your
calculation should have reached the same conclusion independently.

## Questions

1. Why are the totals three higher than a main-system run that has only
   start, frames, trial and end around the same allocations?
2. When would subtracting all the returned addresses from all the taken
   addresses give a wrong answer?

## How we know

[The recorded comparison](../../ttmp/2026/12/28/GLIM-ARM64--run-glimmung-on-aarch64/sources/qemu-tcg.txt)
shows the free counts and the recovered address. The saved ring has not
wrapped. Everything on this page concerns this one image and four boots.

## Answers

1. The Arm bootstrap adds one take, its return, and a deliberate trap
   before entering the trial.
2. If a frame is returned and then allocated again, two unordered sets
   lose that history. Replay the events in order. Gaps or overwritten
   entries can leave the result unknown. A live reader also needs a
   run identity and the symbols for the build it is looking at.

Continue with the [porting guide](porting.md) to replace the host's
shortcuts one at a time.
