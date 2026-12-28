"""tree.py — the files that the reader shows: ours as they are now, ours as
they were at a lab's tag, and devloop's; and what has changed between commits.

A path is relative to the top of the repository. One that begins with
"devloop/" is a file of the earlier project. "at" is a lab's tag, such as
lab-01, or nothing for the files as they are now."""

import functools, hashlib, os, re, subprocess, threading, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DEVLOOP = os.environ.get("READER_DEVLOOP") or os.path.expanduser(
    "~/code/wesen/2026-12-24--f12-os/book/kern/devloop"
)
OLD = "devloop/"
LIMIT = 600_000  # bytes: a larger file is not shown
EMPTY = "4b825dc642cb6eb9a060e54bf8d69288fbee4904"  # git's empty tree
BINARY = re.compile(r"\.(png|jpe?g|gif|webp|pdf|fd|img|elf|wasm|woff2|zip)$")


def git(*words, root=ROOT):
    r = subprocess.run(
        ["git", "-C", root, *words],
        capture_output=True,
        text=True,
        errors="replace",
    )
    return r.stdout if r.returncode == 0 else ""


def cached(seconds):
    """Keep a function's results for so long."""

    def wrap(f):
        memo, lock = {}, threading.Lock()

        @functools.wraps(f)
        def g(*a):
            with lock:
                if a not in memo or time.time() - memo[a][0] > seconds:
                    memo[a] = (time.time(), f(*a))
                return memo[a][1]

        return g

    return wrap


def on_change(f):
    """Keep a function's results until one of our files changes."""
    memo, lock = {}, threading.Lock()

    @functools.wraps(f)
    def g(*a):
        with lock:
            now = stamp_all()
            if a not in memo or memo[a][0] != now:
                memo[a] = (now, f(*a))
            return memo[a][1]

    return g


# ---- where a file is
def full(path, at=None):
    """The file's place on the disk."""
    if path.startswith(OLD):
        return os.path.join(DEVLOOP, path[len(OLD) :])
    return os.path.join(snapshot(at) if at else ROOT, path)


def read(path, at=None):
    with open(full(path, at), encoding="utf-8", errors="replace") as f:
        return f.read()


def lines(path, at=None):
    out = read(path, at).split("\n")
    if out and out[-1] == "":
        out.pop()
    return out


def stamp(path, at=None):
    """Changes with the file."""
    try:
        s = os.stat(full(path, at))
        return f"{s.st_mtime_ns}-{s.st_size}"
    except OSError:
        return "gone"


def shown(root, names):
    out = []
    for p in sorted(set(filter(None, names))):
        f = os.path.join(root, p)
        if (
            not os.path.islink(f)
            and os.path.isfile(f)
            and (BINARY.search(p) or os.path.getsize(f) <= LIMIT)
        ):
            out.append(p)
    return out


@cached(1)
def files(at=None):
    if at:
        names = git("ls-tree", "-r", "-z", "--name-only", at).split("\0")
        return shown(snapshot(at), names)
    more = ("--cached", "--others", "--exclude-standard")
    return shown(ROOT, git("ls-files", "-z", *more).split("\0"))


@cached(20)
def old_files():
    """Devloop's files, or none if the folder is missing."""
    if not os.path.isdir(DEVLOOP):
        return []
    names = git("ls-files", "-z", root=DEVLOOP).split("\0")
    return [OLD + p for p in shown(DEVLOOP, names) if not BINARY.search(p)]


def known(path, at=None):
    return path in (old_files() if path.startswith(OLD) else files(at))


@cached(0.4)
def stamp_all():
    """Changes whenever one of our files, the index or the commit does."""
    all_ = "".join(p + stamp(p) for p in files()) + head() + ",".join(tags())
    return hashlib.sha1(all_.encode()).hexdigest()[:16]


# ---- commits, and the labs' tags
@cached(1)
def head():
    return git("rev-parse", "--short", "HEAD").strip()


@cached(1)
def tags():
    """The tags of finished labs in order: {"lab-01": commit}."""
    out = {}
    for row in git("tag", "-l", "lab-*", "--sort=refname").split():
        if re.fullmatch(r"lab-\d+", row):
            out[row] = git("rev-parse", row + "^{commit}").strip()
    return out


def before(tag):
    """The tag before this one, or the empty tree before the first."""
    all_ = list(tags())
    i = all_.index(tag) if tag in all_ else len(all_)
    return all_[i - 1] if i else EMPTY


_unpacking = threading.Lock()


def snapshot(tag):
    """A folder with all files as they were at a tag. It stays in out/, under
    the commit's name, so it can never be out of date."""
    commit = tags().get(tag)
    if not commit:
        raise KeyError(tag)
    folder = os.path.join(ROOT, "out", "reader", commit[:12])
    with _unpacking:
        if not os.path.isdir(folder):
            part = folder + ".part"
            subprocess.run(["rm", "-rf", part], check=True)
            os.makedirs(part)
            pack = subprocess.Popen(
                ["git", "-C", ROOT, "archive", commit], stdout=subprocess.PIPE
            )
            subprocess.run(["tar", "-x", "-C", part], stdin=pack.stdout)
            if pack.wait():
                raise KeyError(tag)
            os.rename(part, folder)
    return folder


def commit_ok(name):
    """A name that may be handed to git, or HEAD."""
    ok = name in tags() or re.fullmatch(r"[0-9a-f]{7,40}", name or "")
    return name if ok else "HEAD"


def numstat(*words):
    """{path: [added, removed]} from git diff."""
    out = {}
    more = ("--numstat", "--no-renames", "-z")
    for row in git("diff", *more, *words).split("\0"):
        if row:
            a, r, p = row.split("\t", 2)
            out[p] = [int(a) if a != "-" else 0, int(r) if r != "-" else 0]
    return out


@on_change
def changed(base):
    """The files that differ from a commit now, new ones included."""
    out = numstat(base)
    new = git("ls-files", "-z", "--others", "--exclude-standard").split("\0")
    for p in filter(None, new):
        try:
            with open(full(p), "rb") as f:
                out[p] = [f.read().count(b"\n"), 0]
        except OSError:
            pass
    keep = set(files())
    return {p: v for p, v in out.items() if p in keep}


def hunks(path, base, at=None):
    """[{at, n, old}]: n lines from line "at" on are new or changed; old is
    what stood there before."""
    if path.startswith(OLD) or (at and base == EMPTY):
        return []
    if not at and path not in changed(base):
        return []
    if not git("ls-tree", "--name-only", base, "--", path):
        return [{"at": 1, "n": 10**9, "old": []}]
    out, two = [], (base, at) if at else (base,)
    for row in git("diff", "-U0", "--no-renames", *two, "--", path).split("\n"):
        m = re.match(r"@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", row)
        if m:
            first, n = int(m[1]), int(m[2] if m[2] is not None else 1)
            out.append({"at": first if n else first + 1, "n": n, "old": []})
        elif out and row.startswith("-"):
            out[-1]["old"].append(row[1:])
    return out


def log(n=40):
    keys = ("id", "when", "subject", "ts")
    rows = git("log", f"-{n}", "--format=%h%x1f%ar%x1f%s%x1f%ct").split("\n")
    return [dict(zip(keys, r.split("\x1f"))) for r in rows if r]


def commit(name):
    """One commit: its message, the files it touched, and the changes."""
    if commit_ok(name) != name:
        return None
    top = git("show", "-s", "--format=%h%x1f%ai%x1f%s%x1f%b", name)
    if not top:
        return None
    keys = ("id", "when", "subject", "body")
    out = dict(zip(keys, top.strip().split("\x1f")))
    here, out["files"] = set(files()), []
    stat = git("show", "--format=", "--numstat", "--no-renames", name)
    for row in stat.split("\n"):
        if row.count("\t") == 2:
            a, r, p = row.split("\t")
            out["files"].append([p, a, r, p in here])
    d = git("show", "--format=", "--no-renames", name)
    return {**out, "cut": len(d) > LIMIT // 2, "diff": d[: LIMIT // 2]}
