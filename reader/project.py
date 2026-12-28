"""project.py — the work itself, read from the files of the repository: the
labs, the reports, the tickets with their diaries, and which text mentions
which name."""

import os, re
import names, tree

LAB = re.compile(r"handbook/((\d\d)-[\w-]+)\.md")
# what a lab changes besides the system that it teaches
BESIDE = ("handbook/", "reports/", "ttmp/", "reader/", "AGENTS.md", "CLAUDE.md")


def front(text):
    """The block between two --- lines at the top of a document: "Key: value",
    lists, and lists of small records, which is all that docmgr writes."""
    lines, out, key = text.split("\n"), {}, None
    if lines[0] != "---" or "---" not in lines[1:]:
        return {}
    value = lambda x: x.strip().strip("'\"")
    for s in lines[1 : lines.index("---", 1)]:
        if m := re.match(r"(\w+):\s*(.*)$", s):
            key = m[1]
            out[key] = [] if m[2] in ("", "[]") else value(m[2])
        elif key and isinstance(out[key], list):
            m = re.match(r"\s+(-\s+)?(?:(\w+):\s+)?(.*)$", s)
            if m and m[2] and not m[3].startswith("//"):
                if m[1] or not out[key]:
                    out[key].append({})
                if isinstance(out[key][-1], dict):
                    out[key][-1][m[2]] = value(m[3])
            elif m and m[1]:
                out[key].append(value(m[3]))
    return out


def heading(text):
    m = re.search(r"^# (.+)$", text, re.M)
    return m[1] if m else ""


def body(text):
    """A document without the block at its top."""
    return text.split("\n---", 1)[-1] if text.startswith("---\n") else text


def first_paragraph(text):
    for x in re.split(r"\n\s*\n", body(text)):
        if re.match(r"\s*[A-Za-z*`]", x):
            return " ".join(x.split())
    return ""


# ---- labs
def labs():
    out, tags = [], tree.tags()
    for p in tree.files():
        if not (m := LAB.fullmatch(p)):
            continue
        text, tag = tree.read(p), f"lab-{m[2]}"
        title = re.sub(r"^Lab \d+: *", "", heading(text)) or m[1]
        out.append({
            "slug": m[1],
            "n": int(m[2]),
            "path": p,
            "title": title,
            "about": first_paragraph(text),
            "tag": tag if tag in tags else "",
            "words": len(text.split()),
        })
    return out


def lab_files(tag):
    """[[path, added, removed]] of the system's files that a lab changed, and
    the same for everything else."""
    if tag not in tree.tags():
        return [], []
    rows = [[p, *n] for p, n in tree.numstat(tree.before(tag), tag).items()]
    here = set(tree.files(tag))
    rows = sorted(r for r in rows if r[0] in here)
    other = [r for r in rows if r[0].startswith(BESIDE) or r[0][0] == "."]
    return [r for r in rows if r not in other], other


# ---- reports: copies from the Obsidian vault, numbered in reading order
def reports():
    out = []
    for p in tree.files():
        if re.fullmatch(r"reports/\d\d-[\w-]+\.md", p):
            text = tree.read(p)
            out.append({
                "path": p,
                "title": heading(text) or p,
                "about": first_paragraph(text),
                "date": front(text).get("created", ""),
                "words": len(text.split()),
            })
    return out


# ---- tickets, as docmgr keeps them
def script_about(path):
    """The first sentence of a script: name.py — what it does."""
    top = tree.read(path).split("\n")[1:8]
    top = " ".join(x.lstrip("# ").strip() for x in top)
    m = re.search(r"[\w.-]+ — (.+?[.?:])(?:\s|$)", top)
    return m[1].rstrip(":") if m else ""


def tasks(path):
    try:
        rows = tree.read(path).split("\n")
    except OSError:
        return []
    out = []
    for i, s in enumerate(rows, 1):
        if m := re.match(r"\s*- \[([ xX])\] (.*?)\s*(?:<!--.*)?$", s):
            out.append({"done": m[1] != " ", "text": m[2], "line": i})
    return out


def ticket(index, files):
    f, base = front(tree.read(index)), index[: -len("index.md")]
    if not isinstance(f.get("Ticket"), str):
        return None
    t = {
        "id": f["Ticket"],
        "title": f.get("Title") or f["Ticket"],
        "status": f.get("Status") or "",
        "about": f.get("Summary") or "",
        "base": base,
        "index": index,
        "docs": [],
        "scripts": [],
        "sources": [],
        "related": {},
        "steps": [],
        "tasks": tasks(base + "tasks.md"),
    }
    for q in files:
        if not q.startswith(base) or q == index:
            continue
        part, name = q[len(base) :].split("/")[0], os.path.basename(q)
        if part == "scripts":
            t["scripts"].append({"path": q, "about": script_about(q)})
            continue
        doc = {"path": q, "title": name, "kind": "", "about": "", "words": 0}
        if q.endswith(".md"):
            text = tree.read(q)
            g = front(text)
            doc["title"] = g.get("Title") or heading(text) or name
            doc["kind"] = g.get("DocType") or ""
            doc["about"] = g.get("Summary") or ""
            doc["words"] = len(text.split())
            for r in g.get("RelatedFiles") or []:
                if isinstance(r, dict) and "Path" in r:
                    p = r["Path"].replace("repo://", "")
                    t["related"].setdefault(p, r.get("Note", ""))
            if doc["title"] == "Diary" or "diary" in name:
                t["steps"] = steps(q, text)
        if name not in ("tasks.md", "changelog.md", "README.md"):
            t["sources" if part == "sources" else "docs"].append(doc)
    order = {"design-doc": 0, "reference": 1}
    t["docs"].sort(key=lambda d: (order.get(d["kind"], 2), d["path"]))
    return t


def steps(path, text):
    """The entries of a diary: "## Step 3: What was done"."""
    out = []
    for i, s in enumerate(text.split("\n"), 1):
        if m := re.match(r"## Step (\d+)[:.] *(.*)", s):
            about = first_paragraph("\n".join(text.split("\n")[i:]))
            out.append({"n": int(m[1]), "title": m[2], "path": path,
                        "line": i, "about": about})
    return out


def tickets():
    files = tree.files()
    index = [p for p in files if re.fullmatch(r"ttmp/\d.*/index\.md", p)]
    out = [t for p in index if (t := ticket(p, files))]
    return sorted(out, key=lambda t: t["base"], reverse=True)


@tree.on_change
def project():
    return {"labs": labs(), "reports": reports(), "tickets": tickets()}


# ---- which text mentions a name or a file
FILE = re.compile(r"(?:[\w.-]+/)*[\w-]+\.(?:c|h|S|ld|sh|py|mjs|js)\b")
MEANT = re.compile(
    r"`([^`\n]+)`|\b([A-Za-z_]\w+)\(\)|\b(?:struct|union|enum) (\w+)"
)


@tree.on_change
def mentions():
    """({word: [[document, line]]}, {file: [[document, line]]}): labs first,
    then the documents of tickets, newest first."""
    by_name, by_file = {}, {}
    docs = [p for p in tree.files() if p.endswith(".md")]
    docs.sort(reverse=True)
    docs.sort(key=lambda p: not LAB.fullmatch(p))
    labs_ = sorted(p for p in docs if LAB.fullmatch(p))
    ours = tree.files()
    ends = {}
    for p in ours:
        ends.setdefault(os.path.basename(p), []).append(p)
    for p in labs_ + [p for p in docs if p not in labs_]:
        fence, skip = None, len(tree.read(p)) - len(body(tree.read(p)))
        for i, s in enumerate(tree.lines(p), 1):
            skip -= len(s) + 1
            if skip > 0:
                continue
            if s.startswith("```"):
                fence = None if fence is not None else s[3:].strip()
            found = set()
            if fence is not None:
                if fence.startswith(("c", "asm")) and fence[:3] != "css":
                    found |= set(re.findall(r"\b([A-Za-z_]\w+)\(", s))
            else:
                for m in MEANT.finditer(s):
                    if m[1]:
                        found |= set(re.findall(r"[A-Za-z_]\w+", m[1]))
                    found |= {m[2], m[3]} - {None}
            for w in found:
                by_name.setdefault(w, []).append([p, i])
            for f in set(FILE.findall(s)):
                hits = [q for q in ends.get(os.path.basename(f), ())
                        if q == f or q.endswith("/" + f)]
                if len(hits) == 1:
                    by_file.setdefault(hits[0], []).append([p, i])
    return by_name, by_file


@tree.on_change
def titles():
    out = {}
    for p in tree.files():
        if p.endswith(".md"):
            text = tree.read(p)
            g = front(text)
            t = g.get("Title") or heading(text) or os.path.basename(p)
            if m := re.match(r"ttmp/[\d/]+/([^/]+?)--", p):
                t = f"{m[1]}: {t}"
            out[p] = t
    return out


def mentioned(places):
    """[[document, title, [line, ...]]]"""
    out = {}
    for p, line in places:
        out.setdefault(p, []).append(line)
    return [[p, titles().get(p, p), ls] for p, ls in out.items()]


def of_name(word):
    return mentioned(mentions()[0].get(word, ()))


def of_file(path):
    return mentioned(mentions()[1].get(path, ()))
