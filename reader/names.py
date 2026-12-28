"""names.py — what the names in the source mean: where each one is defined,
which comment explains it, who calls it and where it is used.

For C, clang tells it: with -ast-dump=json it prints the tree that it builds
from a file, and each use of a name in it has a line, a column and the number
of its declaration. The options come from out/compile_commands.json, which
tools/build.sh writes. Names of types and macros have no place of their own
in that tree. They come from the words of the text, without its comments.

Other languages, C files that do not compile, and devloop's files are read
with patterns. A name found like that says so: its "how" is "text"."""

import bisect, json, os, re, shlex, subprocess, sys, threading
from concurrent.futures import ThreadPoolExecutor
import tree

COMMANDS = os.path.join(tree.ROOT, "out", "compile_commands.json")
# for a C file without a command there, such as a test for the workstation
PLAIN = ["clang", "-std=gnu11"]
LARGEST = 250_000  # bytes of a C file: the tree of a larger one is too big
C, ASM = (".c", ".h"), (".S", ".ld")
sys.setrecursionlimit(20_000)  # the tree of a long expression is deep

# ---- one C file and what it includes, as clang sees them ----
KINDS = {
    "FunctionDecl": "function",
    "VarDecl": "variable",
    "ParmVarDecl": "parameter",
    "FieldDecl": "member",
    "EnumConstantDecl": "constant",
    "TypedefDecl": "type",
    "RecordDecl": "type",
    "EnumDecl": "type",
}
THROUGH = ("ImplicitCastExpr", "ParenExpr", "UnaryOperator")


class Unit:
    """decls: {key: [declaration]}, uses: {(path, line, column): (key, how)}.
    The key is the same for the same name in every file that is compiled."""

    def __init__(self, root, out):
        self.root, self.file, self.line = root, "", 0
        self.keys, self.decls, self.uses, self.files = {}, {}, {}, set()
        self.paths = {}
        for n in out.get("inner", ()):
            self.visit(n, None, False, "")

    def spot(self, d):
        """Clang leaves out a file or line that is the same as in the place it
        printed before, so every place has to be read, and in order."""
        if not d:
            return None
        if "spellingLoc" in d:  # inside a macro
            written = self.spot(d["spellingLoc"])
            self.spot(d["expansionLoc"])
            return written
        if "offset" not in d:
            return None
        self.file, self.line = (
            d.get("file", self.file),
            d.get("line", self.line),
        )
        if self.file not in self.paths:
            p = os.path.normpath(os.path.join(self.root, self.file))
            inside = p.startswith(self.root + os.sep)
            self.paths[self.file] = p[len(self.root) + 1 :] if inside else None
        p = self.paths[self.file]
        return (p, self.line, d["col"]) if p else None

    def visit(self, n, inside, called, of):
        kind, where = n.get("kind"), self.spot(n.get("loc"))
        range_ = n.get("range") or {}
        first, last = (self.spot(range_.get(x)) for x in ("begin", "end"))
        inner = n.get("inner", ())
        if where:
            self.files.add(where[0])
        if kind in KINDS and where and n.get("name"):
            name, store = n["name"], n.get("storageClass")
            whole = {
                "FunctionDecl": any(
                    x.get("kind") == "CompoundStmt" for x in inner
                ),
                "VarDecl": store != "extern" or "init" in n,
                "RecordDecl": n.get("completeDefinition"),
            }.get(kind, True)
            local = kind == "ParmVarDecl" or (
                kind == "VarDecl" and inside and store != "extern"
            )
            if kind in ("FunctionDecl", "VarDecl") and not local:
                key = (name, where[0] if store == "static" else "")
            else:
                key = where
            self.keys[n["id"]] = key
            if whole or kind in ("FunctionDecl", "VarDecl"):
                self.decls.setdefault(key, []).append({
                    "name": name,
                    "kind": "local" if local and kind == "VarDecl"
                    else KINDS[kind],
                    "path": where[0],
                    "line": where[1],
                    "col": where[2],
                    "first": first[1] if first else where[1],
                    "last": last[1] if last else where[1],
                    "whole": bool(whole),
                    "of": of,
                })
        if kind == "FunctionDecl":
            inside = True
        if kind == "RecordDecl":
            of = n.get("name") or of
        target = None
        if kind == "DeclRefExpr" and first:
            target = (first, (n.get("referencedDecl") or {}).get("id"))
        elif kind == "MemberExpr" and last:
            target = (last, n.get("referencedMemberDecl"))
        if target and target[1] in self.keys:
            how = "call" if called else "use"
            self.uses[target[0]] = (self.keys[target[1]], how)
        for i, x in enumerate(inner):
            on = (kind == "CallExpr" and i == 0) or (called and kind in THROUGH)
            self.visit(x, inside, on, of)


def compile_(root, args):
    r = subprocess.run(
        [*args, "-w", "-fsyntax-only", "-Xclang", "-ast-dump=json"],
        cwd=root,
        capture_output=True,
    )
    return Unit(root, json.loads(r.stdout)) if r.returncode == 0 else None


_units, _pool = {}, ThreadPoolExecutor(3)


def units(at):
    """The compiled files of a tree. Each result is kept until its file, a
    header or its command changes."""
    try:
        with open(COMMANDS) as f:
            commands = json.load(f)
    except (OSError, ValueError):
        return []
    here = tree.files(at)
    heads = "".join(tree.stamp(p, at) for p in here if p.endswith(".h"))
    root, jobs, seen = os.path.realpath(tree.full("", at)), {}, set()
    work = [
        (
            os.path.relpath(os.path.join(c["directory"], c["file"]), tree.ROOT),
            c.get("arguments") or shlex.split(c["command"]),
        )
        for c in commands
    ]
    named = {path for path, _ in work}
    work += [(p, [*PLAIN, p]) for p in here if p not in named]
    for path, args in work:
        if path not in here or not path.endswith(".c"):
            continue
        if os.path.getsize(tree.full(path, at)) > LARGEST:
            continue
        slot = (at, path, "loader" if "-windows-" in str(args) else "kernel")
        if slot in seen:
            continue
        seen.add(slot)
        key = (str(args), tree.stamp(path, at), heads)
        if _units.get(slot, (None,))[0] != key:
            jobs[slot] = (key, _pool.submit(compile_, root, args))
    for slot, (key, job) in jobs.items():
        _units[slot] = (key, job.result())
    return [u for s, (_, u) in _units.items() if s in seen and u]


# ---- patterns, for everything that clang does not read ----
FUNC = re.compile(
    r"^(?!return\b|else\b|typedef\b|#)(?:[A-Za-z_][\w"
    r" ]*?(?:__attribute__\(\([^)]*\)+ ?)?[ *]+)(\w+)\s*\([^;{]*\)\s*(?:\{|$)"
)
LONG = re.compile(
    r"^(?!return\b|else\b|typedef\b)[A-Za-z_][\w ]*[ *]+(\w+)\([^;{)]*,$"
)
ENUM = re.compile(r"\benum\s*\w*\s*\{([^}]*)\}")
MACRO = re.compile(r"^\s*#\s*define\s+(\w+)")
FORMS = {
    (".c", ".h", ".S"): [("macro", MACRO)],
    C: [("type", re.compile(r"^(?:typedef )?(?:struct|union|enum)\s+(\w+)\s*\{"))],
    (".S",): [("label", re.compile(r"^([A-Za-z_]\w*):"))],
    (".ld",): [("label", re.compile(r"^\s*(\w+) = "))],
    (".py",): [("function", re.compile(r"^\s*def (\w+)\(")),
               ("type", re.compile(r"^class (\w+)"))],
    (".sh",): [("function", re.compile(r"^(\w+)\(\)\s*\{"))],
    (".js", ".mjs"): [
        ("function", re.compile(r"^\s*(?:export )?(?:async )?function (\w+)")),
        ("variable", re.compile(r"^(?:export )?(?:const|let|class) (\w+)")),
    ],
}


def ends(path, some):
    return os.path.splitext(path)[1] in some


def by_pattern(path, lines):
    """[(name, line, kind)]"""
    out = []
    forms = [f for some, fs in FORMS.items() if ends(path, some) for f in fs]
    for i, s in enumerate(lines, 1):
        if ends(path, C):
            if m := FUNC.match(s):
                out.append((m[1], i, "function"))
            elif m := LONG.match(s):
                # its body follows, unless this only declares it
                end = next((x for x in lines[i : i + 8] if ")" in x), "")
                if end and not end.rstrip().endswith(";"):
                    out.append((m[1], i, "function"))
            for m in ENUM.finditer(s):
                for w in re.findall(r"(?:^|,)\s*(\w+)", m[1]):
                    out.append((w, i, "constant"))
        for kind, form in forms:
            if m := form.match(s):
                out.append((m[1], i, kind))
    return out


# ---- the words of a text, without comments and strings ----
WORDS = {
    "c": re.compile(
        r"""(/\*.*?(?:\*/|\Z)|//[^\n]*|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*')"""
        r"|([A-Za-z_]\w*)|(\n)|[^\w\s]|\d\w*",
        re.S,
    ),
    "script": re.compile(
        r"""((?<![\w$"'{\\])\#[^\n]*|"(?:\\.|[^"\\])*"|'(?:\\.|[^'\\])*')"""
        r"|([A-Za-z_]\w*)|(\n)|[^\w\s]|\d\w*",
        re.S,
    ),
}


def words(path, text):
    """[(line, column, word, the token before it, the token after it)]"""
    script = ends(path, (".py", ".sh"))
    out, line, start, before = [], 1, 0, ("", "")
    for m in WORDS["script" if script else "c"].finditer(text):
        if m[1] or m[3]:
            if n := m[0].count("\n"):
                line, start = line + n, m.start() + m[0].rfind("\n") + 1
            continue
        if out and out[-1][4] is None:
            out[-1][4] = m[0]
        if m[2]:
            out.append([line, m.start() - start + 1, m[2], before, None])
        before = (before[1], m[0])
    return out


# ---- the comment that explains a definition ----
def tidy(s):
    s = re.sub(r"^\s*(?:/\*+|//+|\*(?!/)|#+)? ?", "", s)
    s = re.sub(r"\s*\*+/\s*$", "", s)
    return re.sub(r"^-{3,}\s*|\s*-{3,}$", "", s)


def comment(lines, first, last):
    """The comment above line "first", or else the one behind line "last"."""
    i, out = first - 2, []
    if i >= 0 and lines[i].rstrip().endswith("*/"):
        while i >= 0:
            out.insert(0, lines[i])
            if "/*" in lines[i]:
                break
            i -= 1
        # code with a comment behind it explains that code, not what follows
        if not lines[max(i, 0)].lstrip().startswith("/*"):
            out = []
    else:
        while i >= 0 and re.match(r"\s*(//|#(?!!|\s*(include|define|if|end)))",
                                  lines[i]):
            out.insert(0, lines[i])
            i -= 1
    if not out and last <= len(lines):
        m = re.search(r"/\*.*|//.*", lines[last - 1])
        if m and lines[last - 1][: m.start()].strip():
            out, i = [m[0]], last
            while m[0][:2] == "/*" and "*/" not in out[-1] and i < len(lines):
                out.append(lines[i])
                i += 1
    return "\n".join(tidy(s) for s in out).strip()


# ---- all names of one tree ----
GLOBAL = ("function", "type", "macro", "constant", "variable", "label")


class Names:
    """names: {id: what is known about it}
    links: {path: {line: [[column, id, how]]}}, every place of a name
    by: {word: [id]}, for names that a document can mean"""

    def __init__(self, at, paths, compiled):
        self.at, self.names, self.links, self.by = at, {}, {}, {}
        self.uses, self.bodies, self.text = {}, {}, {}
        self.lines = {p: tree.lines(p, at) for p in paths}
        clang = set()
        for u in compiled:
            clang |= u.files
        self.clang = clang & set(paths)
        ids = self.from_clang(compiled)
        for p in paths:
            self.from_patterns(p)
        for u in compiled:
            for (p, line, col), (key, how) in u.uses.items():
                if key in ids and p in self.lines:
                    self.link(p, line, self.column(p, line, col),
                              self.near(ids[key], p), how)
        for p in paths:
            self.from_words(p)
        for p, rows in self.links.items():
            for line, row in rows.items():
                row.sort()
                for col, i, how in row:
                    if how != "here":
                        self.uses.setdefault(i, []).append((p, line, how))
        for p in self.bodies.values():
            p.sort()

    def column(self, path, line, col):
        """Clang counts bytes, the page counts characters."""
        s = self.lines[path][line - 1] if line <= len(self.lines[path]) else ""
        return col if s.isascii() else len(
            s.encode()[: col - 1].decode(errors="ignore")) + 1

    def add(self, d, how):
        simple = d["kind"] in GLOBAL
        i = f"{d['path']}/{d['name']}" + ("" if simple else f":{d['line']}")
        while i in self.names:
            old = self.names[i]
            if (old["line"], old["kind"]) == (d["line"], d["kind"]):
                return i
            i += f":{d['line']}"
        self.names[i] = {**d, "id": i, "how": how, "also": []}
        if simple:
            self.by.setdefault(d["name"], []).append(i)
        if d["kind"] == "function" and d["last"] > d["first"]:
            self.bodies.setdefault(d["path"], []).append(
                (d["first"], d["last"], i))
        return i

    def link(self, path, line, col, i, how):
        row = self.links.setdefault(path, {}).setdefault(line, [])
        if all(x[0] != col for x in row):
            row.append([col, i, how])

    def from_clang(self, compiled):
        """{key: [id]}: more than one id if two kernels have the same name."""
        all_, ids = {}, {}
        for u in compiled:
            for key, ds in u.decls.items():
                for d in ds:
                    if d["path"] in self.lines:
                        spot = (d["path"], d["line"], d["col"])
                        all_.setdefault(key, {})[spot] = d
        for key, spots in all_.items():
            ds = list(spots.values())
            main = [d for d in ds if d["whole"]] or ds[:1]
            ids[key] = [self.add(d, "clang") for d in main]
            for d in ds:
                i = self.near(ids[key], d["path"])
                self.link(d["path"], d["line"],
                          self.column(d["path"], d["line"], d["col"]), i,
                          "here")
                n = self.names[i]
                if (n["path"], n["line"]) != (d["path"], d["line"]):
                    n["also"].append([d["path"], d["line"], d["first"],
                                      d["last"]])
        return ids

    def from_patterns(self, path):
        found = by_pattern(path, self.lines[path])
        for k, (name, line, kind) in enumerate(found):
            if path in self.clang and kind != "macro":
                continue
            last = line
            if kind == "function":  # up to the line before the next one
                after = [x[1] for x in found[k + 1 :] if x[2] == "function"]
                last = after[0] - 1 if after else len(self.lines[path])
            if kind == "label" and name in self.by:
                # C declares it, and here it is
                for i in self.by[name]:
                    n = self.names[i]
                    if not n["whole"]:
                        n["also"].append([n["path"], n["line"], n["first"],
                                          n["last"]])
                        n.update(path=path, line=line, first=line, last=line)
                continue
            self.add({"name": name, "kind": kind, "path": path, "line": line,
                      "col": 0, "first": line, "last": last, "whole": True,
                      "of": ""}, "clang" if path in self.clang else "text")

    def near(self, ids, path):
        """Of several names, the one whose file is nearest to this one."""
        if len(ids) == 1:
            return ids[0]
        def far(i):
            p = self.names[i]["path"]
            return (p != path, -len(os.path.commonpath([p, path])), i)
        return min(ids, key=far)

    def from_words(self, path):
        """The places that clang does not tell."""
        c, rows = ends(path, C + ASM), self.links.setdefault(path, {})
        members = {}
        for n in self.names.values():
            if n["kind"] == "member":
                members.setdefault(n["name"], []).append(n["id"])
        script = path in self.clang
        for line, col, w, (b2, b1), after in words(
            path, "\n".join(self.lines[path])
        ):
            if any(x[0] == col for x in rows.get(line, ())):
                continue
            ids = [i for i in self.by.get(w, ())
                   if ends(self.names[i]["path"], C + ASM) == c]
            if not c:  # a script's names are its own, or its neighbour's
                ids = [i for i in ids if os.path.dirname(
                    self.names[i]["path"]) == os.path.dirname(path)]
            kinds = lambda *k: [i for i in ids if self.names[i]["kind"] in k]
            if b1 in ("struct", "union", "enum") and c:
                ids = kinds("type")
            elif b1 == "." and c:
                ids = members.get(w, []) if b2 in "{,(" else []
                ids = ids if len(ids) == 1 else []
            elif script:  # clang has told the rest
                s = self.lines[path][line - 1].lstrip()
                ids = ids if s.startswith("#") else kinds("macro", "type")
            if b1 == "." and not c or not ids:
                continue
            i = self.near(ids, path)
            n = self.names[i]
            here = (n["path"], n["line"]) == (path, line) and n["name"] == w
            call = after == "(" or b1 in ("call", "jmp")
            how = "here" if here else "call" if call else "use"
            self.link(path, line, col, i, how)

    # ---- what the page asks for
    def around(self, path, line):
        """The function whose body holds this line."""
        b = self.bodies.get(path, [])
        k = bisect.bisect(b, (line, 10**9, "")) - 1
        return b[k][2] if k >= 0 and b[k][1] >= line else None

    def brief(self, i):
        n = self.names[i]
        return {k: n[k] for k in ("id", "name", "kind", "path", "line")}

    def file(self, path):
        """The links of one file, and its own definitions in order."""
        rows, table, at = self.links.get(path, {}), {}, []
        for line, row in rows.items():
            for col, i, how in row:
                k = table.setdefault(i, len(table))
                at.append([line, col, k, how == "here"])
        own = [n for n in self.names.values() if n["path"] == path and
               n["kind"] in ("function", "type", "label")]
        return {
            "links": at,
            "names": [self.brief(i) for i in table],
            "outline": [self.brief(n["id"])
                        for n in sorted(own, key=lambda n: n["line"])],
        }

    def meaning(self, text):
        """The names that a document can mean by its words: {word: name}.
        The reader's own names count only in a text about the reader."""
        about = "reader/" in text
        order = {k: i for i, k in enumerate(GLOBAL)}
        out = {}
        for w in set(re.findall(r"[A-Za-z_]\w+", text)):
            ids = [i for i in self.by.get(w, ())
                   if about or not i.startswith("reader/")]
            if ids:
                i = min(ids, key=lambda i: order[self.names[i]["kind"]])
                out[w] = self.brief(i)
        return out

    def code(self, n):
        """The lines of a definition; of a function only those before it."""
        s = self.lines[n["path"]][n["first"] - 1 : n["last"]]
        if n["kind"] in ("function", "label"):
            stop = next((k for k, x in enumerate(s) if re.search(r"[{:]\s*$", x)
                         ), 0)
            s = s[: min(stop, 12) + 1]
            s[-1] = re.sub(r"\s*\{\s*$", ";", s[-1])
        return "\n".join(s[:40]) + ("\n…" if len(s) > 40 else "")

    def detail(self, i):
        n = self.names.get(i)
        if not n:
            return None
        texts, seen = [], set()
        for p, line, first, last in [
            *[a for a in n["also"] if a[0].endswith(".h")],
            [n["path"], n["line"], n["first"], n["last"]],
            *n["also"],
        ]:
            t = comment(self.lines[p], first, last)
            if n["kind"] in ("local", "parameter") and first == n["first"]:
                t = t if "/*" in self.lines[p][line - 1] else ""
            if t and t not in seen:
                seen.add(t)
                texts.append([t, p, line])
        uses, callers = [], {}
        for p, line, how in sorted(set(self.uses.get(i, ()))):
            by = self.around(p, line)
            uses.append([p, line, self.lines[p][line - 1].strip()[:160], how,
                         self.names[by]["name"] if by else ""])
            if how == "call" and by and by != i:
                callers.setdefault(by, []).append(line)
        calls = {}
        if n["kind"] == "function":
            rows = self.links.get(n["path"], {})
            for line in range(n["first"], n["last"] + 1):
                for _, j, how in rows.get(line, ()):
                    if how == "call" and j != i:
                        calls.setdefault(j, line)
        return {
            **self.brief(i),
            "how": n["how"],
            "of": n["of"],
            "code": self.code(n),
            "comments": texts,
            "also": [[p, line] for p, line, *_ in n["also"]],
            "callers": [[self.brief(j), ls] for j, ls in callers.items()],
            "calls": [self.brief(j) for j in calls],
            "uses": uses[:400],
        }


_kept, _lock = {}, threading.Lock()


def of(at=None):
    """The names of our files, now or at a lab's tag."""
    with _lock:
        paths = [p for p in tree.files(at) if ends(p, sum(FORMS, ()))]
        key = [(p, tree.stamp(p, at)) for p in paths]
        key.append(os.path.exists(COMMANDS) and os.path.getmtime(COMMANDS))
        if _kept.get(at, (None,))[0] != key:
            _kept[at] = (key, Names(at, paths, units(at)))
        return _kept[at][1]


def find(q):
    """Names that begin with q, then names that contain it; ours first."""
    q, out = q.lower(), []
    if len(q) < 2:
        return out
    ours = of()
    for w, ids in ours.by.items():
        if q in w.lower():
            out += [[0, ours.brief(i)] for i in ids]
    for w, ds in old_names().items():
        if q in w.lower():
            out += [[1, {"id": f"{p}/{w}", "name": w, "kind": kind, "path": p,
                         "line": line}] for p, line, kind in ds[:3]]
    order = lambda x: (x[0], not x[1]["name"].lower().startswith(q),
                       len(x[1]["name"]), x[1]["name"])
    return [n for _, n in sorted(out, key=order)[:40]]


# ---- devloop: 2,000 files, so nothing is read before somebody asks ----
_old = {}


def old_defs(path):
    s = tree.stamp(path)
    if _old.get(path, (None,))[0] != s:
        _old[path] = (s, by_pattern(path, tree.lines(path)))
    return _old[path][1]


@tree.cached(60)
def old_names():
    """{word: [[path, line, kind]]} for its own files, not for libraries."""
    out = {}
    for p in tree.old_files():
        if p.startswith(tree.OLD + "vendor/") or not ends(p, sum(FORMS, ())):
            continue
        for name, line, kind in old_defs(p):
            out.setdefault(name, []).append([p, line, kind])
    return out


def old_near(word, path):
    """The definition that a file of devloop means by a word."""
    if not path.endswith((*C, *ASM)):
        return next(([path, line, kind] for n, line, kind in old_defs(path)
                     if n == word), None)
    ds = [d for d in old_names().get(word, ()) if ends(d[0], C + ASM)]
    common = lambda d: len(os.path.commonpath([d[0], path]))
    order = lambda d: (d[0] != path, -common(d), d[0].endswith(".h"), d[0])
    return min(ds, key=order, default=None)


def old_file(path):
    at, table, briefs = [], {}, []
    for line, col, w, _, _ in words(path, tree.read(path)):
        if w not in table:
            d = old_near(w, path)
            table[w] = len(briefs) if d else None
            if d:
                briefs.append({"id": f"{d[0]}/{w}", "name": w, "kind": d[2],
                               "path": d[0], "line": d[1]})
        k = table[w]
        if k is not None:
            b = briefs[k]
            at.append([line, col, k, (b["path"], b["line"]) == (path, line)])
    own = [{"id": f"{path}/{n}", "name": n, "kind": k, "path": path, "line": i}
           for n, i, k in old_defs(path) if k in ("function", "type")]
    return {"links": at, "names": briefs, "outline": own}


def old_detail(i):
    path, _, word = i.rpartition("/")
    if not tree.known(path):
        return None
    d = next((d for d in old_defs(path) if d[0] == word), None)
    if not d:
        return None
    lines, line, kind = tree.lines(path), d[1], d[2]
    end = next((k for k in range(line - 1, min(line + 40, len(lines)))
                if re.search(r"[{;]\s*$", lines[k])), line - 1)
    if kind == "type":
        end = next((k for k in range(line - 1, min(line + 60, len(lines)))
                    if lines[k].startswith("}")), end)
    code = "\n".join(lines[line - 1 : end + 1])
    found = tree.git("grep", "-nwIF", "--full-name", word, "--", "*.c", "*.h",
                     "*.S", "*.js", ":!vendor", root=tree.DEVLOOP)
    top = tree.git("rev-parse", "--show-prefix", root=tree.DEVLOOP).strip()
    uses, callers = [], {}
    for row in found.split("\n")[:400]:
        m = re.match(re.escape(top) + r"([^:]+):(\d+):(.*)", row)
        if not m or (tree.OLD + m[1], int(m[2])) == (path, line):
            continue
        p, k = tree.OLD + m[1], int(m[2])
        by = next((x for x in reversed(old_defs(p))
                   if x[2] == "function" and x[1] <= k), None)
        call = re.search(rf"\b{word}\s*\(", m[3])
        uses.append([p, k, m[3].strip()[:160], "call" if call else "use",
                     by[0] if by else ""])
        if call and by and by[1] != k:
            b = {"id": f"{p}/{by[0]}", "name": by[0], "kind": "function",
                 "path": p, "line": by[1]}
            callers.setdefault(b["id"], [b, []])[1].append(k)
    text = comment(lines, line, line)
    return {
        "id": i, "name": word, "kind": kind, "path": path, "line": line,
        "how": "text", "of": "", "also": [], "calls": [],
        "code": re.sub(r"\s*\{\s*$", ";", code) if kind == "function" else code,
        "comments": [[text, path, line]] if text else [],
        "callers": list(callers.values()), "uses": uses,
    }
