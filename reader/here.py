"""here.py — who is reading at this moment, and where. Only in memory: it is worth
nothing after a restart. server.py receives the places and sends them to the pages."""

import threading, time

GONE = 15  # seconds without a message after which a window is forgotten
MOST = 64  # windows
changed = threading.Condition()
windows = {}  # (person, window) -> what others see, and when it came
version = 0


def _spot(x):
    """[line, characters], or None"""
    ok = isinstance(x, list) and len(x) == 2 and all(
        type(n) is int and 0 <= n < 1_000_000 for n in x)
    return x if ok else None


def put(person, window, d):
    """person is from store.person(). Without a path, somebody is on a page that is
    no file. False: there are too many windows."""
    global version
    key = (person["id"], window)
    with changed:
        if key not in windows and len(windows) >= MOST:
            return False
        place = {k: _spot(d.get(k)) for k in ("point", "from", "to")}
        if not place["from"] or not place["to"]:
            place["from"] = place["to"] = None
        windows[key] = {
            **person, "window": window, "path": d.get("path") or "",
            "at": d.get("at") or "", **place}, time.time()
        version += 1
        changed.notify_all()
    return True


def drop(who, window):
    global version
    with changed:
        if windows.pop((who, window), None):
            version += 1
            changed.notify_all()


def rename(person):
    global version
    with changed:
        for k, (d, t) in windows.items():
            if k[0] == person["id"]:
                windows[k] = {**d, **person}, t
        version += 1
        changed.notify_all()


def others(who):
    """What everybody else is doing."""
    now = time.time()
    with changed:
        for k in [k for k, (_, t) in windows.items() if now - t > GONE]:
            del windows[k]
        return [d for k, (d, _) in sorted(windows.items()) if k[0] != who]


def wait(seen, seconds):
    """Until somebody has moved since version "seen", or the time is over."""
    with changed:
        changed.wait_for(lambda: version != seen, seconds)
        return version
