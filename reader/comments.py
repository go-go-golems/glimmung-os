#!/usr/bin/env python3
"""comments.py — the answering side of the reader: read the comments left in
the browser and answer them.
  python3 reader/comments.py wait                 until a comment needs an
      answer; then print it with its lines
  python3 reader/comments.py pending              the same, without waiting
  python3 reader/comments.py show ID              one whole thread
  python3 reader/comments.py reply ID <<'END'     answer it, from standard input
  python3 reader/comments.py ask PATH LINE[-END]  begin a thread on some lines
  python3 reader/comments.py resolve ID
  python3 reader/comments.py doing [TASK ...]     show in the reader what is being
      worked on, and what comes next. Without a task: nothing

Notes that the reader wrote to themself are left out: they are private. A comment
among people waits only when one of them asks Claude.
Answers are Markdown, and boot/image.c:90 or map() in them become links."""

import os, sys, time
import store, tree

WHO = {"reader": "READER", "claude": "CLAUDE"}


def show(t, context=6):
    where = t["path"] or "(a general question)"
    if t["line"]:
        try:
            lines = tree.lines(t["path"])
        except OSError:
            lines = []
        a, b, exact = store.locate(t, lines)
        was = f"  (changed since; it was {t['line']}-{t['end']})"
        print(f"=== {t['id']}  {where}:{a}-{b}{'' if exact else was}")
        if not exact:
            print("\n".join("  was | " + s for s in t["quote"]))
        for i in range(max(1, a - context), min(len(lines), b + context) + 1):
            print(f"{'>' if a <= i <= b else ' '}{i:5} | {lines[i - 1]}")
    else:
        print(f"=== {t['id']}  {where}")
    if t["sel"]:
        print("--- on the words: " + t["sel"])
    for m in t["messages"]:
        at = time.strftime("%H:%M", time.localtime(m["ts"]))
        name = f" ({m['name']})" if m["name"] else ""
        only = "" if m["ask"] else ", to the other people and not to you"
        print(f"--- {WHO.get(m['author'], m['author'])}{name}, {at}{only}")
        print(m["text"])
    print()


def beat():
    os.makedirs(store.FOLDER, exist_ok=True)
    open(store.BEAT, "w").close()  # the page shows that somebody is there


def main(a):
    cmd = a[0] if a else ""
    waiting = lambda: [t for t in store.threads("comment") if t["waiting"]]
    if cmd in ("wait", "pending"):
        while cmd == "wait" and not waiting():
            beat()
            time.sleep(1)
        for t in waiting():
            show(t)
        print(f"{len(waiting())} waiting for an answer")
    elif cmd == "doing":
        store.doing(a[1:])
    elif cmd == "ask" and len(a) == 3:
        first, _, last = a[2].partition("-")
        text, lines = sys.stdin.read().strip(), tree.lines(a[1])
        place = (a[1], int(first), int(last or first), lines, tree.head())
        print(store.new_thread(text, "claude", *place))
    elif cmd in ("show", "reply", "resolve") and len(a) == 2:
        t = next((t for t in store.threads("comment") if t["id"] == a[1]), None)
        if not t:
            sys.exit(f"no thread {a[1]}")
        if cmd == "show":
            show(t)
        elif cmd == "resolve":
            store.resolve(a[1])
        else:
            text = sys.stdin.read().strip()
            if not text:
                sys.exit("nothing on standard input")
            store.message(a[1], text, "claude")
    else:
        sys.exit(__doc__)


if __name__ == "__main__":
    main(sys.argv[1:])
