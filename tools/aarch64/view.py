#!/usr/bin/env python3
"""Make a local HTML page from a full run saved with run.py."""
import argparse
from html import escape
import json
from pathlib import Path

from frames import FAULTS
from run import TWO_CPUS, check, check_stopped, decode, outstanding
from run import read_traps, verify_serial

STORIES = {
    "smp": "SGI 1 reached CPU 1. After returning, it sent SGI 1 to CPU 0.",
    "masked": "CPU 1 saw SGI 1 pending. Both exception slots stayed empty.",
    "timer": "Two timer interrupts. The second replaced the first snapshot.",
    "null": "Store to address 0x10 with lower translations disabled.",
    "stack": "The interrupted stack pointer is inside the guard page.",
    "constant": "A store to a read-only page.",
    "data": "An instruction fetch from a page marked execute-never.",
    "undefined": "An undefined instruction.",
    "otherbrk": "The right breakpoint number at the wrong instruction.",
    "hang": "Linux paused the guest while interrupts were masked.",
}


def interrupted(root, rows, symbols, mode, serial):
    blob = (root / "trap.bin").read_bytes()
    frames = read_traps(blob, rows, mode, symbols, serial)
    for f in frames:
        print("<p><strong>Interrupted CPU {cpu}</strong><br>"
              "<code>PC {pc:#x} · SP {sp:#x}</code>".format(**f))
        if mode in FAULTS:
            print(f"<br><code>ESR {f['esr']:#x}")
            if mode in ("null", "constant", "data", "stack"):
                print(f"· FAR {f['far']:#x}")
            print("</code>")
        print("</p>")


def show(folder, symbols, mode):
    """Reconstruct the events rather than trusting the saved JSON display."""
    root = folder / mode
    rows = decode((root / "events.bin").read_bytes(), symbols, mode)
    serial = (root / "serial.log").read_bytes()
    verify_serial(serial.decode("ascii"), mode, symbols)
    print(f'<section id="{mode}"><h2>{mode}</h2>')
    if mode in STORIES:
        print("<p>", STORIES[mode], "</p>")
    if mode in FAULTS or mode in TWO_CPUS or mode == "timer":
        interrupted(root, rows, symbols, mode, serial)
    for cpu in range(2 if mode in TWO_CPUS else 1):
        regs = root / ("regs-1.txt" if cpu else "regs.txt")
        stop = check_stopped(regs.read_text(), symbols, cpu, mode in FAULTS)
        print(f"<p>Paused CPU {cpu}<br><code>{escape(stop)}</code></p>")
    if mode in ("leak", "tidy"):
        held = outstanding(rows, symbols, mode)
        print("<p>Each cell represents one of the 100 allocations, in order.")
        print("An outlined cell marks a frame the trial kept.</p>")
        print('<div class="grid">')
        for i, r in enumerate(rows[3:103]):
            state = "kept" if r["a"] in held else "returned"
            label = f'{i} · {r["a"]:#x} · {state}'
            print(f'<span class="{state}" title="{label}">{i}</span>')
        print("</div><p>Outstanding frames →",
              ", ".join(map(hex, held)) or "none", "</p>")
    print("<details><summary>Serial output</summary><pre>",
          escape(serial.decode("ascii").rstrip()), "</pre></details>", sep="")
    print("<details><summary>", len(rows), "verified events</summary>")
    print("<table><tr><th>#<th>CPU<th>Kind<th>Counter<th>A<th>B")
    for r in rows:
        print("<tr><td>{number}<td>{cpu}<td>{kind}<td>{ticks}"
              "<td>{a:#x}<td>{b:#x}".format(**r))
    print("</table></details></section>")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    folder = parser.parse_args().folder
    meta = json.loads((folder / "manifest.json").read_text())
    info = json.loads((folder / "run.json").read_text())
    check(meta["Image"] == info["image"], "wrong manifest")
    print("""<!doctype html><html lang="en"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Glimmung · Arm runs</title>
<style>
body {margin:3em auto;padding:0 1em;max-width:50em;font:16px/1.55 system-ui;
      color:#123236;background:#f8f8f3}
code,table,span {font:14px/1.6 monospace}
code {overflow-wrap:anywhere}
section {border-top:1px solid #99acab;margin-top:2em}
.grid {display:grid;grid-template-columns:repeat(20,1fr);gap:4px}
@media(max-width:650px){.grid {grid-template-columns:repeat(10,1fr)}}
span {text-align:center;background:#cce6dc;padding:4px 0}
.kept {color:white;background:#9c3425;outline:2px solid #60180e}
details {overflow:auto;margin:.5em 0}
summary {cursor:pointer;text-decoration:underline}
table {text-align:left;width:100%} td,th {padding:3px 9px}
tr:nth-child(even) {background:#e3ebe7}
a {color:#175b5b;margin-right:1em;line-height:2}
nav {margin-top:1em} h2 {font:600 22px monospace;margin-bottom:.5em}
</style><h1>Inside a stopped Arm guest</h1>""")
    print("<p>Glimmung · AArch64 ·", escape(info["accel"]),
          "· saved run</p><code>", escape(info["image"]), "</code>")
    modes = ("smp", "masked", "timer", *FAULTS, "hang", "leak", "tidy")
    print('<nav aria-label="Saved trials">')
    for mode in modes:
        print(f'<a href="#{mode}">{mode}</a>')
    print("</nav>")
    for mode in modes:
        show(folder, meta["symbols"], mode)
    print("</html>")


if __name__ == "__main__":
    main()
