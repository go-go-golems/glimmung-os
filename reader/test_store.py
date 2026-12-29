"""test_store.py — checks store.py and comments.py with a new, empty database:
python3 reader/test_store.py."""

import os, re, subprocess, sys, tempfile, threading

os.environ["READER_PRIVATE"] = tempfile.mkdtemp()
import store

HERE = os.path.dirname(os.path.abspath(__file__))


def write(i):
    for k in range(20):
        store.new_thread(
            f"{i}.{k}",
            kind="note" if k % 2 else "comment",
            path="a",
            line=2,
            end=3,
            lines=list("abcdef"),
        )


# threads that are written at the same time, from the first moment on
ts = [threading.Thread(target=write, args=[i]) for i in range(8)]
[t.start() for t in ts]
[t.join() for t in ts]
a = store.threads()
assert len(a) == 160 and len(store.threads("note")) == 80
assert a[0]["quote"] == ["b", "c"] and a[0]["before"] == ["a"]


def g(i):
    return next((t for t in store.threads() if t["id"] == i), None)


# waiting, answered, resolved; only a note can be changed or deleted
c = store.threads("comment")[0]["id"]
n = store.threads("note")[0]["id"]
assert g(c)["waiting"] and not g(n)["waiting"]
store.message(c, "answer", "claude")
store.resolve(c)
assert g(c)["resolved"] and not g(c)["waiting"]
store.message(c, "again", "reader")
assert g(c)["waiting"]
store.edit_note(n, "new")
store.edit_note(c, "no")
store.delete_note(c)
assert g(n)["messages"][0]["text"] == "new"
assert len(g(c)["messages"]) == 3 and g(c)["messages"][0]["text"] != "no"
store.delete_note(n)
assert g(n) is None

# a question can be taken back until it is answered, and brought back
i = store.new_thread("one", path=None)
store.message(i, "answer", "claude")
store.message(i, "a mistake", "reader")
first, answer, wrong = (m["id"] for m in g(i)["messages"])
assert store.withdraw(i, wrong) and not g(i)["waiting"]
assert [m["text"] for m in g(i)["messages"]] == ["one", "answer"]
assert store.withdraw(i, wrong, False) and g(i)["waiting"]
assert store.edit(i, wrong, "better") and "better" in [
    m["text"] for m in g(i)["messages"]]
for m in (first, answer):  # answered already, and not the reader's
    assert not store.withdraw(i, m) and not store.edit(i, m, "x")
j = store.new_thread("alone")
only = g(j)["messages"][0]["id"]
assert not store.withdraw(i, only)  # of another thread
assert store.withdraw(j, only) and g(j) is None
assert store.withdraw(j, only, False) and g(j)["waiting"]

# people: only the author changes a message; without a person, anybody does
ann, bob = store.public("a" * 32), store.public("b" * 32)
k = store.new_thread("mine", person=ann)
m = g(k)["messages"][0]
assert m["person"] == ann and m["name"] is None
assert store.person(ann)["name"] == ""
store.name_person(ann, "Ann", 3)
assert g(k)["messages"][0]["name"] == "Ann"
assert not store.edit(k, m["id"], "x", bob)
assert not store.edit(k, m["id"], "x")
assert not store.withdraw(k, m["id"], True, bob)
assert store.edit(k, m["id"], "changed", ann)
assert store.withdraw(k, m["id"], True, ann)
assert store.edit(j, only, "y", bob)

# a file from before keeps everything, and there is a copy of it
import sqlite3
old = os.path.join(os.environ["READER_PRIVATE"], "old")
os.makedirs(old)
one = sqlite3.connect(os.path.join(old, "comments.db"))
one.executescript(re.sub(r"DEFAULT 0,( +-- taken back).*?DEFAULT 1\);[^\n]*",
                         r"DEFAULT 0);\1", store.SCHEMA, flags=re.S)
                  + "PRAGMA user_version = 1;")
assert "person" not in str(one.execute(
    "SELECT sql FROM sqlite_master WHERE name = 'messages'").fetchone())
one.execute("INSERT INTO threads (id, kind, ts) VALUES ('t1', 'comment', 1)")
one.execute("INSERT INTO messages (thread, author, text, ts)"
            " VALUES ('t1', 'reader', 'kept', 1)")
one.commit()
one.close()
new, store.FOLDER = store.FOLDER, old
was, store.FILE = store.FILE, os.path.join(old, "comments.db")
ts = [threading.Thread(target=store.threads) for _ in range(6)]
[t.start() for t in ts]
[t.join() for t in ts]
assert store.threads()[0]["messages"][0]["text"] == "kept"
store.message("t1", "again", "reader", ann)
assert store.threads()[0]["messages"][1]["person"] == ann
copy = sqlite3.connect(os.path.join(old, "comments-1.db"))
assert copy.execute("SELECT text FROM messages").fetchall() == [("kept",)]
assert copy.execute("PRAGMA user_version").fetchone()[0] == 1
assert [m["ask"] for m in store.threads()[0]["messages"]] == [1, 1]
# and from version 2, which had people and no checkbox
two = sqlite3.connect(store.FILE)
two.executescript("ALTER TABLE messages DROP COLUMN ask;"
                  "PRAGMA user_version = 2;")
two.close()
assert [m["ask"] for m in store.threads()[0]["messages"]] == [1, 1]
assert store.person(ann)["name"] == ""
assert os.path.exists(os.path.join(old, "comments-2.db"))
store.FOLDER, store.FILE = new, was

# a message among people does not wait, until somebody asks Claude
k = store.new_thread("what do you think?", person=ann, ask=False)
assert not g(k)["waiting"]
store.message(k, "me@claude.example is no question", "reader", bob, False)
assert not g(k)["waiting"]
store.message(k, "and you, @Claude?", "reader", bob, False)
assert g(k)["waiting"]
store.message(k, "among ourselves again", "reader", ann, False)
assert g(k)["waiting"]  # the question before it has no answer yet
store.message(k, "I think so.", "claude")
assert not g(k)["waiting"]
store.message(k, "thanks", "reader", ann, False)
assert not g(k)["waiting"]
m = g(k)["messages"][-1]
assert store.edit(k, m["id"], "thanks. Why?", ann, True) and g(k)["waiting"]

# a comment follows its lines when others are added above them, and says so
# when they are gone
was = ["int a;", "int start(void) {", "    return 7;", "}", "int b;"]
t = g(store.new_thread("?", path="x.c", line=2, end=3, lines=was))
assert store.locate(t, was) == (2, 3, True)
assert store.locate(t, ["/* new */", "", *was]) == (4, 5, True)
gone = [*was[:2], "    return 8;", *was[3:]]
assert store.locate(t, gone)[2] is False


# the side that answers: it sees comments, and never a note
def run(*a, **k):
    return subprocess.run(
        [sys.executable, os.path.join(HERE, "comments.py"), *a],
        capture_output=True,
        text=True,
        **k,
    )


assert "waiting" in run("pending").stdout
assert run("show", store.threads("note")[0]["id"]).returncode == 1
i = run("ask", "reader/store.py", "1", input="Do you know this?").stdout.strip()
assert g(i)["path"] == "reader/store.py" and not g(i)["waiting"]
print("store ok")
