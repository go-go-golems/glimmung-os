"""test_names.py — checks what names.py finds: python3 reader/test_names.py.
The source as of lab 1 does not change any more, so it can be counted on."""

import os, tempfile
import names, project, tree

# ---- one small program: a name can mean several things
SOURCE = """\
#define TWICE(x) ((x) * 2)
struct box { int size; };
/* Adds one. */
static int add(int size) { return size + 1; }
int main(void) {
    struct box b = {.size = add(3)};
    int add = b.size; /* "add" is a variable here */
    return TWICE(add);
}
"""
folder = os.path.realpath(tempfile.mkdtemp())
with open(os.path.join(folder, "a.c"), "w") as f:
    f.write(SOURCE)
u = names.compile_(folder, ["clang", "-std=c11", "a.c"])
of = {
    place[1:]: (u.decls[key][0]["kind"], u.decls[key][0]["line"], how)
    for place, (key, how) in u.uses.items()
}
assert of[6, 29] == ("function", 4, "call"), of
assert of[7, 17] == ("member", 2, "use"), of
assert of[8, 18] == ("local", 7, "use"), of
assert of[4, 35] == ("parameter", 4, "use"), of

# ---- the comment that explains a definition
ls = SOURCE.split("\n")
assert names.comment(ls, 4, 4) == "Adds one."
assert names.comment(ls, 5, 5) == ""
assert names.comment(["int a; /* one", "        * two */"], 1, 1) == "one\ntwo"
assert names.comment(["int a; /* a's */", "int b;"], 2, 2) == ""

# ---- patterns, for what clang does not read
found = names.by_pattern("x.c", ls)
assert ("add", 4, "function") in found and ("box", 2, "type") in found
assert ("TWICE", 1, "macro") in found
assert names.by_pattern("x.S", ["start:", "    jmp start"]) == [
    ("start", 1, "label")
]
w = [x[2] for x in names.words("x.c", 'a("b"); /* c */ d')]
assert w == ["a", "d"], w

# ---- the source as of lab 1
if "lab-01" in tree.tags() and names.units("lab-01"):
    n = names.of("lab-01")
    d = n.detail("boot/image.c/map")
    assert d["how"] == "clang" and d["of"] == "", d
    assert "physical address" in " ".join(d["comments"][0][0].split()), d
    callers = {c["name"]: len(ls) for c, ls in d["callers"]}
    assert callers == {"map_image": 1, "build_tables": 4}, callers
    assert {c["name"] for c in d["calls"]} == {"at", "take_pages"}
    assert all(p != "tests/memory.c" for p, *_ in d["uses"])
    # the loader and the kernel both compile base.c: it is one name
    assert sum(i.endswith("/memcpy") for i in n.names) == 1
    # a symbol of the linker script, and a label that only C uses
    m = n.meaning("build_id_note and struct boot_info, with nonsense")
    assert m["build_id_note"]["path"] == "arch/x86_64/kernel.ld"
    assert m["boot_info"]["kind"] == "type" and "nonsense" not in m
    files, beside = project.lab_files("lab-01")
    assert any(f[0] == "boot/image.c" for f in files), files
    assert any(f[0].startswith("ttmp/") for f in beside)

# ---- every place that is a link has the name in it
n = names.of()
for path, rows in n.links.items():
    for line, row in rows.items():
        for col, i, how in row:
            name = n.names[i]["name"]
            text = n.lines[path][line - 1]
            assert text[col - 1 :].startswith(name), (path, line, col, i)
places = sum(len(r) for rows in n.links.values() for r in rows.values())
print(f"names ok: {len(n.names)} names, {places} places")
