#!/usr/bin/env python3
"""server.py — the reader: labs, source, documents and diaries on one local
page. It needs Python 3, git and clang.
  python3 reader/server.py [--port 8767] [--network NAME ...]
It listens on 127.0.0.1 only and refuses requests that name another host or
come from another site: what is written here is read by a program that can act
on this machine.
With --network f.local, other computers can use it under that name, without a
password: whoever is in this network can read and write comments. They do not
see the source of devloop, which is private."""

import argparse, json, os, re, secrets, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, unquote, urlsplit
import here, names, project, store, tree

HERE = os.path.dirname(os.path.abspath(__file__))
PARTS = (
    "app.html",
    "colors.css",
    "style.css",
    "manuals.js",
    "text.js",
    "diagrams.js",
    "vendor/mermaid.min.js",
    "dom.js",
    "dock.js",
    "pages.js",
    "files.js",
    "threads.js",
    "people.js",
    "views.js",
    "app.js",
)


def part(name):
    """Where it is. The colours are those of the monitor's page."""
    return ("monitor/page/" if name == "colors.css" else "reader/") + name

TYPES = {
    ".html": "text/html",
    ".js": "text/javascript",
    ".css": "text/css",
    ".png": "image/png",
    ".jpg": "image/jpeg",
    ".jpeg": "image/jpeg",
    ".gif": "image/gif",
    ".webp": "image/webp",
    ".svg": "image/svg+xml",
}
PICTURE = re.compile(r"\.(png|jpe?g|gif|webp|svg)$")
PAGES = re.compile(
    r"/|/(?:home|reports|tickets|diary|commits|comments|notes)"
    r"|/(?:lab|src|doc|name|ticket|commit)/.+"
)


class Wrong(Exception):
    """A request that cannot be answered: its code and why."""


# ---- what the page asks for
def meant(ts):
    """Threads with the meaning of the names that their messages mention."""
    now = names.of()
    return [{**t, "meaning": now.meaning(
        "\n".join(m["text"] for m in t["messages"]))} for t in ts]


def located(path, lines, ts):
    """The threads about a file, with the place of their lines now."""
    out = []
    for t in ts:
        if t["path"] == path:
            a, z, exact = store.locate(t, lines)
            out.append({**t, "at": a, "to": z, "exact": exact})
    return out


def file(path, at, base, who, local):
    if not tree.known(path, at):
        raise Wrong(404, "There is no such file.")
    old = path.startswith(tree.OLD)
    lines = tree.lines(path, at)
    text = "\n".join(lines)
    ts = meant(located(path, lines, visible(store.threads(), who, local)))
    out = {
        "path": path,
        "at": at or "",
        "stamp": tree.stamp(path, at),
        "text": text,
        "threads": ts,
        "hunks": tree.hunks(path, tree.before(at) if at else base, at),
        "mentions": [] if old else project.of_file(path),
    }
    if path.endswith(".md"):
        # a lab talks about the source as it was when the lab was finished
        lab = project.LAB.fullmatch(path)
        tag = f"lab-{lab[2]}" if lab else ""
        out["tag"] = tag if tag in tree.tags() else ""
        out["meaning"] = names.of(out["tag"] or None).meaning(text)
        out["old"] = old_meaning(text, out["meaning"])
        if lab:
            out["files"], out["beside"] = project.lab_files(out["tag"])
        return out
    return {**out, **(names.old_file(path) if old else
                      names.of(at).file(path))}


def old_meaning(text, ours):
    """Words that only devloop's own kernel defines, and only once."""
    out = {}
    for w in set(re.findall(r"[A-Za-z_]\w{2,}", text)) - set(ours):
        ds = [d for d in names.old_names().get(w, ())
              if d[0].endswith((".c", ".h", ".S"))]
        if len(ds) == 1 and ("_" in w or f"{w}(" in text):
            p, line, kind = ds[0]
            out[w] = {"id": f"{p}/{w}", "name": w, "kind": kind, "path": p,
                      "line": line}
    return out


def name(i, at):
    d = names.old_detail(i) if i.startswith(tree.OLD) else (
        names.of(at).detail(i))
    if not d:
        raise Wrong(404, "There is no such name.")
    d["at"] = at or ""
    outside = d["kind"] in names.GLOBAL and not i.startswith(tree.OLD)
    d["mentions"] = project.of_name(d["name"]) if outside else []
    return d


def watching():
    try:
        return time.time() - os.path.getmtime(store.BEAT) < 6
    except OSError:
        return False


def app_stamp():
    return "|".join(tree.stamp(part(n)) for n in PARTS)


def pulse():
    """The stamps by which a page notices that something is new."""
    return {
        "tree": tree.stamp_all(),
        "comments": tree.stamp(store.FILE),
        "watching": watching(),
        "doing": store.doing(),
        "app": app_stamp(),
    }


def state(base, paths):
    ts = store.threads("comment")
    count = {}
    for t in ts:
        if t["path"]:
            n = count.setdefault(t["path"], [0, 0])
            n[0] += not t["resolved"]
            n[1] += t["waiting"]
    answers = [
        {"id": f"{t['id']}:{m['id']}", "thread": t["id"], "path": t["path"],
         "line": t["line"], "ts": m["ts"]}
        for t in ts for m in t["messages"] if m["author"] == "claude"
    ]
    return {
        **pulse(),
        "files": tree.files(),
        "old": len(tree.old_files()),
        "tags": list(tree.tags()),
        "head": tree.head(),
        "changed": tree.changed(base),
        "stamps": {p: tree.stamp(p) for p in paths if tree.known(p)},
        "threads": count,
        "answers": answers,
        # what waits for an answer, shortly
        "queue": [
            {"id": t["id"], "path": t["path"], "text": [
                m["text"] for m in t["messages"] if m["author"] == "reader"
            ][-1][:120]}
            for t in ts if t["waiting"]
        ],
        "waiting": sum(t["waiting"] for t in ts),
    }


def work():
    ahead = tree.git("log", "--format=%h", "@{u}..").split()
    dirty = tree.git("status", "--porcelain").splitlines()
    return {**project.project(), "log": tree.log(), "ahead": ahead,
            "dirty": len(dirty)}


def visible(ts, who, local):
    """The threads that this person may see, with "mine" at their own messages.
    A note belongs to its author. One without a person is from before, and stays on
    this computer."""
    return [
        {**t, "messages": [
            {**m, "mine": bool(who) and m["person"] == who}
            for m in t["messages"]]}
        for t in ts
        if t["kind"] == "comment" or (
            local if t["messages"][0]["person"] is None
            else t["messages"][0]["person"] == who)
    ]


def new_name(who, d):
    name = " ".join(str(d.get("name") or "").split())[:40]
    colour = d.get("colour")
    if not who:
        raise Wrong(400, "Load the page again first.")
    if not name:
        raise Wrong(400, "A name needs at least one letter.")
    if name.lower() in ("claude", "you"):
        raise Wrong(400, "This name would be mistaken for somebody else.")
    if not isinstance(colour, int) or not 0 <= colour < store.COLOURS:
        colour = store.person(who)["colour"]
    store.name_person(who, name, colour)
    here.rename(store.person(who))
    return store.person(who)


def new_place(who, d):
    """A window says where its person is, or that it is gone."""
    window, path, at = d.get("window"), d.get("path"), d.get("at") or None
    if not who or not re.fullmatch(r"[0-9a-f]{8}", str(window)):
        raise Wrong(400, "Load the page again first.")
    if d.get("gone"):
        here.drop(who, window)
    else:
        if at and at not in tree.tags():
            raise Wrong(404, "There is no such lab.")
        if path and not tree.known(path, at):
            raise Wrong(404, "There is no such file.")
        if not here.put(store.person(who), window, d):
            raise Wrong(429, "Too many people are here.")
    return {"ok": True}


def new_thread(d, who):
    text, note = str(d.get("text") or "").strip(), d.get("kind") == "note"
    path, line, end = d.get("path") or None, d.get("line"), d.get("end")
    at, lines = d.get("at") or None, None
    if not text and not note:  # a note without text is a bookmark
        raise Wrong(400, "Nothing to save.")
    if at and at not in tree.tags():
        raise Wrong(404, "There is no such lab.")
    if path:
        if not tree.known(path, at):
            raise Wrong(404, "There is no such file.")
        lines = tree.lines(path, at)
        if line is not None:
            whole = isinstance(line, int) and isinstance(end, int)
            if not whole or not 1 <= line <= end <= len(lines):
                raise Wrong(400, "There are no such lines.")
            if lines[line - 1 : end] != d.get("quote"):
                raise Wrong(409, "These lines changed while you were writing."
                            " Select them again; your text is kept.")
    else:
        line = end = None
    url = str(d.get("url") or "")[:500] if note and not path else ""
    if url and not re.match(r"/(?!/)", url):
        raise Wrong(400, "This is not a page of the reader.")
    sel = str(d.get("sel") or "").strip()[:2000] or None
    title = str(d.get("title") or "")[:200] if url else ""
    return {"id": store.new_thread(
        text, "reader", path, line, end, lines, at or tree.head(), sel,
        "note" if note else "comment", url or None, title or None, who,
        d.get("ask") is not False)}


def on_thread(i, act, d, who, local):
    text, ask = str(d.get("text") or "").strip(), d.get("ask") is not False
    kind = next((t["kind"] for t in visible(store.threads(), who, local)
                 if t["id"] == i), "")
    if kind == "comment" and act == "withdraw" and isinstance(d.get("id"), int):
        if not store.withdraw(i, d["id"], bool(d.get("value", True)),
                              who):
            raise Wrong(409, "It is not yours, or has been answered.")
    elif kind == "comment" and act == "edit" and isinstance(d.get("id"), int):
        if not text:
            raise Wrong(400, "Nothing to save.")
        if not store.edit(i, d["id"], text, who, ask):
            raise Wrong(409, "It is not yours, or has been answered.")
    elif kind == "note" and act == "edit":
        store.edit_note(i, text)
    elif kind == "note" and act == "delete":
        store.delete_note(i)
    elif kind == "comment" and act == "resolve":
        store.resolve(i, bool(d.get("value", True)))
    elif kind == "comment" and act == "message" and text:
        store.message(i, text, "reader", who, ask)
    else:
        raise Wrong(400, "Nothing to save.")
    return {"ok": True}


class Handler(BaseHTTPRequestHandler):
    server_version = "reader"
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def send(self, body, kind="application/json", code=200):
        if not isinstance(body, bytes):
            body = json.dumps(body, ensure_ascii=False).encode()
        if kind.startswith(("text", "application")):
            kind += "; charset=utf-8"
        self.send_response(code)
        self.send_header("Content-Type", kind)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-cache")
        self.send_header("X-Content-Type-Options", "nosniff")
        # Lax: a link from another site must bring the cookie along, or it would
        # be replaced here and the person would be somebody new. The same one is
        # sent again with each page, so its year begins anew
        if kind.startswith("text/html"):
            self.send_header(
                "Set-Cookie",
                f"reader={self.secret() or secrets.token_hex(16)}; Path=/;"
                " HttpOnly; SameSite=Lax; Max-Age=31536000")
        self.send_header("Content-Security-Policy", "default-src 'self';"
                         " img-src 'self' data:; frame-ancestors 'none';"
                         " style-src 'self' 'unsafe-inline'")
        self.end_headers()
        if self.command != "HEAD":
            try:
                self.wfile.write(body)
            except OSError:
                pass  # the page went away before it was answered

    network = ()  # the names under which other computers may ask

    def asks_as(self, hosts):
        """Another site's page, or a name that resolves here, may not ask."""
        host = (self.headers.get("Host") or "").rsplit(":", 1)[0].lower()
        origin = self.headers.get("Origin")
        return host in hosts and (
            not origin or urlsplit(origin).netloc == self.headers.get("Host")
        )

    def local(self):
        """Anybody can write any name into a request, so the address counts."""
        return self.client_address[0] == "127.0.0.1" and self.asks_as(
            ("127.0.0.1", "localhost"))

    def secret(self):
        m = re.search(r"(?:^|; )reader=([0-9a-f]{32})(?:;|$)",
                      self.headers.get("Cookie") or "")
        return m and m[1]

    def who(self):
        """The public id of the person, from the cookie of their browser."""
        s = self.secret()
        return s and store.public(s)

    def welcome(self):
        return self.local() or self.asks_as(self.network)

    def static(self, full):
        with open(full, "rb") as f:
            kind = TYPES.get(os.path.splitext(full)[1], "text/plain")
            self.send(f.read(), kind)

    def events(self):
        """Server-sent events: one now, then one whenever something changes, and
        "people" whenever somebody else moves, until the page goes away."""
        self.close_connection = True
        self.send_response(200)
        self.send_header("Content-Type", "text/event-stream")
        self.send_header("Cache-Control", "no-cache")
        self.send_header("Connection", "close")
        self.end_headers()
        was, spoke, look = None, 0, 0
        seen, them, who, local = -1, None, self.who(), self.local()
        try:
            while self.command != "HEAD":
                people = [
                    p if local or not p["path"].startswith(tree.OLD)
                    else {**p, "path": ""} for p in here.others(who)]
                if people != them:
                    self.wfile.write(b"event: people\ndata: "
                                     + json.dumps(people).encode() + b"\n\n")
                    them, spoke = people, time.time()
                if time.time() < look:
                    seen = here.wait(seen, look - time.time())
                    continue
                now, look = pulse(), time.time() + 0.4  # this reads the disk
                if now != was:
                    self.wfile.write(f"data: {json.dumps(now)}\n\n".encode())
                    was, spoke = now, time.time()
                elif time.time() - spoke > 10:
                    self.wfile.write(b": still here\n\n")  # fails if not
                    spoke = time.time()
        except OSError:
            pass

    def answer(self, p, q):
        one = {k: v[0] for k, v in q.items()}
        base, at = tree.commit_ok(one.get("base")), one.get("at") or None
        if at and at not in tree.tags():
            raise Wrong(404, "There is no such lab.")
        if not self.local():
            if p == "/api/old":
                return []
            if any(v.startswith(tree.OLD) for vs in q.values() for v in vs):
                raise Wrong(403, "This is only shown on the computer itself.")
        if p == "/api/state":
            who = self.who()
            return {**state(base, q.get("path", [])),
                    "me": store.person(who) if who else None}
        if p == "/api/file":
            return file(one.get("path", ""), at, base, self.who(),
                        self.local())
        if p == "/api/name":
            return name(one.get("id", ""), at)
        if p == "/api/find":
            return names.find(one.get("q", ""))
        if p == "/api/work":
            return work()
        if p == "/api/old":
            return tree.old_files()
        if p == "/api/files":
            return tree.files(at)
        if p == "/api/threads":
            return meant(visible(store.threads(), self.who(),
                                 self.local())[::-1])
        if p == "/api/commit" and (c := tree.commit(one.get("id", ""))):
            return c
        raise Wrong(404, "There is no such thing.")

    def do_GET(self):
        if not self.welcome():
            return self.send({"error": "Only for this machine."}, code=403)
        u = urlsplit(self.path)
        p = unquote(u.path)
        try:
            if p == "/api/events":
                return self.events()
            if p.startswith("/api/"):
                return self.send(self.answer(p, parse_qs(u.query)))
            if p.startswith("/reader/") and p[8:] in PARTS:
                return self.static(tree.full(part(p[8:])))
            if p.startswith("/picture/") and PICTURE.search(p):
                if tree.known(p[9:]) and (
                        self.local() or not p[9:].startswith(tree.OLD)):
                    return self.static(tree.full(p[9:]))
            elif PAGES.fullmatch(p):
                return self.static(os.path.join(HERE, "app.html"))
            raise Wrong(404, "There is no such page.")
        except Wrong as x:
            self.send({"error": x.args[1]}, code=x.args[0])

    do_HEAD = do_GET

    def do_POST(self):
        kind = self.headers.get("Content-Type") or ""
        if not self.welcome() or not kind.startswith("application/json"):
            self.close_connection = True  # its body is not read
            return self.send({"error": "Refused."}, code=403)
        n = int(self.headers.get("Content-Length") or 0)
        try:
            if n > 200_000:
                self.close_connection = True
                raise Wrong(413, "This is too long.")
            try:
                d = json.loads(self.rfile.read(n))
            except ValueError:
                d = None
            if not isinstance(d, dict):
                raise Wrong(400, "This is not JSON.")
            if not self.local() and str(d.get("path")).startswith(tree.OLD):
                raise Wrong(403, "This is only shown on the computer itself.")
            p = urlsplit(self.path).path
            if p == "/api/threads":
                return self.send(new_thread(d, self.who()))
            if p == "/api/here":
                return self.send(new_place(self.who(), d))
            if p == "/api/me":
                return self.send(new_name(self.who(), d))
            m = re.fullmatch(r"/api/threads/([0-9a-f]+)/(\w+)", p)
            if not m:
                raise Wrong(404, "There is no such thing.")
            self.send(on_thread(m[1], m[2], d, self.who(), self.local()))
        except Wrong as x:
            self.send({"error": x.args[1]}, code=x.args[0])


def warm():
    """The first question about names needs a second or two: ask it now."""
    for at in [None, *list(tree.tags())[-1:]]:
        names.of(at)
    names.old_names()


if __name__ == "__main__":
    a = argparse.ArgumentParser()
    a.add_argument("--port", type=int, default=8767)
    a.add_argument("--network", nargs="+", default=[], metavar="NAME")
    a = a.parse_args()
    Handler.network = [n.lower() for n in a.network]
    threading.Thread(target=warm, daemon=True).start()
    for n in ["127.0.0.1", *a.network]:
        print(f"reader: http://{n}:{a.port}/", flush=True)
    try:
        ThreadingHTTPServer(("0.0.0.0" if a.network else "127.0.0.1", a.port),
                            Handler).serve_forever()
    except KeyboardInterrupt:
        pass
