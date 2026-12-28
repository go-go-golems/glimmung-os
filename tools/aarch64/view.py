#!/usr/bin/env python3
"""Make a local HTML page from the files of a completed four-boot run."""
import argparse
from html import escape
import json
from pathlib import Path

from run import check, check_stopped, decode, outstanding


def show(folder, symbols, mode):
    """Reconstruct the events rather than trusting the saved JSON display."""
    root = folder / mode
    rows = decode((root / "events.bin").read_bytes(), symbols, mode)
    stop = check_stopped((root / "regs.txt").read_text(), symbols)
    print("<section><h2>", mode, "</h2>")
    print("<p><code>", escape(stop), "</code></p>")
    if mode != "hang":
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
    print("<details><summary>", len(rows), "verified events</summary>")
    print("<table><tr><th>#<th>Kind<th>Counter<th>A<th>B")
    for r in rows:
        print("<tr><td>{number}<td>{kind}<td>{ticks}<td>{a:#x}"
              "<td>{b:#x}".format(**r))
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
details {overflow:auto} summary {cursor:pointer;text-decoration:underline}
table {text-align:left;width:100%} td,th {padding:3px 9px}
tr:nth-child(even) {background:#e3ebe7}
</style><h1>Where did the frame go?</h1>""")
    print("<p>Glimmung · AArch64 ·", escape(info["accel"]),
          "· saved run</p><code>", escape(info["image"]), "</code>")
    for mode in ("leak", "tidy", "hang"):
        show(folder, meta["symbols"], mode)
    print("</html>")


if __name__ == "__main__":
    main()
