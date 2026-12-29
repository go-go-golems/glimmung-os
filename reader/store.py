"""store.py — comments, and the reader's notes to themself, in an SQLite file;
and the rule that finds a comment's lines again after the code has changed.
server.py (the browser's side) and comments.py (the LLM's side) both use it, so
either works without the other running."""

import contextlib, hashlib, json, os, re, secrets, sqlite3, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
# not in git: the notes are private. There is no copy but the ones you make
FOLDER = os.environ.get("READER_PRIVATE") or os.path.join(
    ROOT, "reader", "private"
)
FILE = os.path.join(FOLDER, "comments.db")
BEAT = os.path.join(FOLDER, "watching")  # touched while the LLM waits
DOING = os.path.join(FOLDER, "doing.json")  # what the LLM works on


def doing(tasks=None):
    """The tasks that the LLM works on, the present one first. A list that nobody has
    changed for an hour counts for nothing: its writer may be gone."""
    if tasks is not None:
        os.makedirs(FOLDER, exist_ok=True)
        with open(DOING + ".new", "w") as f:
            json.dump(tasks, f)
        os.replace(DOING + ".new", DOING)
    try:
        if time.time() - os.path.getmtime(DOING) > 3600:
            return []
        with open(DOING) as f:
            return json.load(f)
    except (OSError, ValueError):
        return []
CONTEXT = 3  # lines kept before and after the commented ones
NEED = 2  # of those, how many must still be there to trust a common line
RARE = 12  # characters that make a text its own evidence, if it occurs once


SCHEMA = """
CREATE TABLE threads (
  id TEXT PRIMARY KEY, kind TEXT NOT NULL,  -- 'comment', or 'note' to oneself
  path TEXT, line INTEGER, end INTEGER,     -- a file and its lines
  url TEXT, title TEXT,                     -- another page of the reader
  sel TEXT,                                 -- the words that were selected
  quote TEXT, before TEXT, after TEXT,      -- the lines as they were, in JSON
  "commit" TEXT, resolved INTEGER NOT NULL DEFAULT 0, ts REAL NOT NULL);
CREATE TABLE messages (
  id INTEGER PRIMARY KEY, thread TEXT NOT NULL REFERENCES threads(id),
  author TEXT NOT NULL,                     -- 'reader', or 'claude': the LLM
  text TEXT NOT NULL, ts REAL NOT NULL,
  withdrawn INTEGER NOT NULL DEFAULT 0,     -- taken back before an answer
  person TEXT,                              -- NULL: the LLM, or from before
  ask INTEGER NOT NULL DEFAULT 1);          -- 0: for the other people only
CREATE INDEX by_thread ON messages(thread);
"""
PEOPLE = """
CREATE TABLE people (
  id TEXT PRIMARY KEY, name TEXT NOT NULL, colour INTEGER NOT NULL,
  ts REAL NOT NULL);
PRAGMA user_version = 3;
"""
COLOURS = 8
LISTS = ("quote", "before", "after")


@contextlib.contextmanager
def db():
    """A connection for one piece of work, saved at the end or not at all. The
    journal is SQLite's default, so that every change alters the file itself:
    the page notices news by its time and size."""
    os.makedirs(FOLDER, exist_ok=True)
    c = sqlite3.connect(FILE, timeout=10)
    c.row_factory = sqlite3.Row
    try:
        if not c.execute("PRAGMA user_version").fetchone()[0]:
            change(c, SCHEMA + PEOPLE)
        if c.execute("PRAGMA user_version").fetchone()[0] < 3:
            renew(c)
        with c:
            yield c
    finally:
        c.close()


def change(c, script):
    try:
        c.executescript("BEGIN IMMEDIATE;" + script + "COMMIT;")
    except sqlite3.OperationalError:
        c.rollback()  # the other program has done it just now


def renew(c):
    """A file of an older version. There is no other copy of the comments, so it
    makes one first. Nobody can write between the copy and the change."""
    c.execute("BEGIN IMMEDIATE")
    old = c.execute("PRAGMA user_version").fetchone()[0]
    if old < 3:
        with contextlib.closing(sqlite3.connect(FILE)) as now, \
             contextlib.closing(sqlite3.connect(
                 os.path.join(FOLDER, f"comments-{old}.db"))) as copy:
            now.backup(copy)
        if old == 1:
            c.execute("ALTER TABLE messages ADD COLUMN person TEXT")
            for s in PEOPLE.split(";"):
                c.execute(s)
        c.execute("ALTER TABLE messages ADD COLUMN"
                  " ask INTEGER NOT NULL DEFAULT 1")
        c.execute("PRAGMA user_version = 3")
    c.commit()


def public(secret):
    """What others may know about the cookie of a browser."""
    return hashlib.sha256(secret.encode()).hexdigest()[:12]


def person(i):
    """Name and colour. Who has not chosen a name has an empty one."""
    with db() as c:
        p = c.execute("SELECT id, name, colour FROM people WHERE id = ?",
                      (i,)).fetchone()
    return dict(p) if p else {
        "id": i, "name": "", "colour": int(i, 16) % COLOURS}


def name_person(i, name, colour):
    with db() as c:
        c.execute("INSERT OR REPLACE INTO people VALUES (?, ?, ?, ?)",
                  (i, name, colour, time.time()))


def threads(kind=None):
    """Every thread, oldest first, with its messages; kind: only comments, or
    only notes. A note without text is a bookmark, and never waits. A comment
    waits if somebody has asked the LLM since the LLM's last answer."""
    with db() as c:
        c.execute("BEGIN")
        rows = c.execute(
            "SELECT * FROM threads WHERE ?1 IS NULL OR kind = ?1 ORDER BY ts",
            (kind,),
        ).fetchall()
        said = {}
        for m in c.execute(
            "SELECT m.id, thread, author, text, m.ts, person, ask, name, colour"
            " FROM messages m LEFT JOIN people p ON p.id = m.person"
            " WHERE NOT withdrawn ORDER BY m.id"
        ):
            m = dict(m)
            said.setdefault(m.pop("thread"), []).append(m)
    out = []
    for r in rows:
        if r["id"] not in said:
            continue  # everything in it has been taken back
        t = dict(r)
        for k in LISTS:
            t[k] = json.loads(t[k]) if t[k] else None
        t["resolved"], t["messages"] = bool(t["resolved"]), said[t["id"]]
        t["waiting"] = (
            t["kind"] == "comment"
            and not t["resolved"]
            and any(m["ask"] for m in since(t["messages"]))
        )
        out.append(t)
    return out


def since(messages):
    """What people have written after the LLM's last answer."""
    last = max((i for i, m in enumerate(messages) if m["author"] == "claude"),
               default=-1)
    return messages[last + 1:]


def asks(text, ask):
    """Whether a message is for the LLM: by the checkbox, or by @llm in it."""
    return bool(ask) or bool(re.search(r"(?<!\w)@llm\b", text, re.I))


def new_thread(
    text,
    author="reader",
    path=None,
    line=None,
    end=None,
    lines=None,
    commit=None,
    sel=None,
    kind="comment",
    url=None,
    title=None,
    person=None,
    ask=True,
):
    now = time.time()
    t = {
        "id": secrets.token_hex(3),
        "kind": kind,
        "path": path,
        "commit": commit,
        "sel": sel,
        "url": url,
        "title": title,
        "ts": now,
    }
    if line and lines is not None:
        t.update(
            line=line,
            end=end,
            quote=lines[line - 1 : end],
            before=lines[max(0, line - 1 - CONTEXT) : line - 1],
            after=lines[end : end + CONTEXT],
        )
    for k in LISTS:
        if k in t:
            t[k] = json.dumps(t[k], ensure_ascii=False)
    with db() as c:
        c.execute(
            "INSERT INTO threads ({}) VALUES ({})".format(
                ", ".join(f'"{k}"' for k in t), ", ".join("?" * len(t))
            ),
            list(t.values()),
        )
        say(c, t["id"], author, text, now, person, ask)
    return t["id"]


def say(c, thread, author, text, ts=None, person=None, ask=True):
    c.execute(
        "INSERT INTO messages (thread, author, text, ts, person, ask)"
        " VALUES (?, ?, ?, ?, ?, ?)",
        (thread, author, text, ts or time.time(), person, asks(text, ask)),
    )


def message(thread, text, author, person=None, ask=True):
    with db() as c:
        say(c, thread, author, text, person=person, ask=ask)
        if author == "reader":  # a new question opens the thread again
            c.execute("UPDATE threads SET resolved = 0 WHERE id = ?", (thread,))


# Only its author can change a question. One without a person is from before, when
# there was only one reader.
OWN = " AND (person IS NULL OR person IS ?5)"


def withdraw(thread, message, value=True, person=None):
    """Take back a question that nobody has answered yet, or bring it back. The
    text stays in the file, and nobody is shown it. True if it was done."""
    with db() as c:
        return (
            c.execute(
                "UPDATE messages SET withdrawn = ?1 WHERE id = ?2"
                " AND thread = ?3 AND author = 'reader'"
                " AND id > (SELECT COALESCE(MAX(id), 0) FROM messages"
                "           WHERE thread = ?3 AND author <> 'reader')"
                + OWN,
                (bool(value), message, thread, None, person),
            ).rowcount
            == 1
        )


def edit(thread, message, text, person=None, ask=True):
    """Change a question that nobody has answered yet. True if it was done."""
    with db() as c:
        return (
            c.execute(
                "UPDATE messages SET text = ?1, ts = ?4, ask = ?6 WHERE id = ?2"
                " AND thread = ?3 AND author = 'reader' AND NOT withdrawn"
                " AND id > (SELECT COALESCE(MAX(id), 0) FROM messages"
                "           WHERE thread = ?3 AND author <> 'reader')"
                + OWN,
                (text, message, thread, time.time(), person, asks(text, ask)),
            ).rowcount
            == 1
        )


def resolve(thread, value=True):
    with db() as c:
        c.execute(
            "UPDATE threads SET resolved = ? WHERE id = ?", (value, thread)
        )


def edit_note(thread, text):
    with db() as c:
        c.execute(
            "UPDATE messages SET text = ? WHERE thread ="
            " (SELECT id FROM threads WHERE id = ? AND kind = 'note')",
            (text, thread),
        )


def delete_note(thread):
    with db() as c:
        n = c.execute(
            "SELECT id FROM threads WHERE id = ? AND kind = 'note'", (thread,)
        ).fetchone()
        if n:
            c.execute("DELETE FROM messages WHERE thread = ?", (thread,))
            c.execute("DELETE FROM threads WHERE id = ?", (thread,))


def locate(t, lines):
    """Where the thread's lines are now: (first, last, exact). The same text
    wins; among several copies of it, the one with the most of the old
    surroundings, then the nearest. A common line that has lost its surroundings
    counts as gone. If the text is gone, the lines between what used to surround
    it, or else the old line number, with exact False: the page
    then shows the text as it was."""
    if not t.get("line"):
        return None, None, True
    q, n, was = t["quote"], len(t["quote"]), t["line"]
    before, after = t.get("before") or [], t.get("after") or []

    def around(
        i, m
    ):  # how many surrounding lines still match, for lines i .. i+m-1 (from 0)
        a = sum(
            1
            for k, s in enumerate(reversed(before))
            if s.strip() and i - 1 - k >= 0 and lines[i - 1 - k] == s
        )
        return a + sum(
            1
            for k, s in enumerate(after)
            if s.strip() and i + m + k < len(lines) and lines[i + m + k] == s
        )

    hits = [i for i in range(len(lines) - n + 1) if lines[i : i + n] == q]
    if hits and any(s.strip() for s in q):
        i = max(hits, key=lambda i: (around(i, n), -abs(i + 1 - was)))
        # A copy with none of the old surroundings is probably another line
        # that reads the same, unless the text is long and occurs only once.
        near = [s for s in before + after if s.strip()]
        rare = len(hits) == 1 and len("".join(q).strip()) >= RARE
        if around(i, n) >= min(NEED, len(near)) or rare:
            return i + 1, i + n, True
    best = max(
        range(len(lines)),
        key=lambda i: (around(i, n), -abs(i + 1 - was)),
        default=0,
    )
    if not lines or not around(best, n):
        best = was - 1
    first = max(1, min(best + 1, len(lines) or 1))
    return first, max(first, min(first + n - 1, len(lines) or 1)), False
