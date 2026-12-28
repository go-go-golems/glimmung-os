"""Read a devloop out directory, or replay its recorded symbol edges."""
import sys
from pathlib import Path
from subprocess import check_output


def symbols(path):
    for line in check_output(["nm", "-g", "-P", path], text=True).splitlines():
        key, kind, *_ = line.split()
        yield key, kind


def extract(out):
    linked = dict(symbols(out / "kernel-symbols.elf"))
    owners, refs = {}, {}
    for obj in sorted((out / "k").glob("*.o")):
        table = dict(symbols(obj))
        defined = {s for s, k in table.items() if k not in ("U", "W")}
        if not defined.intersection(linked):
            print("excluded", obj.name)
            continue
        assert defined <= linked.keys(), obj
        for symbol in defined:
            assert symbol not in owners, symbol
            owners[symbol] = obj.stem
        refs[obj.stem] = sorted(set(table) - defined)
    # kernel.ld defines section boundaries. proc.o calls two weak
    # hooks whose strong definitions are in ucall.o.
    special = linked.keys() - owners.keys()
    assert all(s.startswith("__") for s in special), special
    for obj, imports in refs.items():
        for symbol in imports:
            if symbol not in special:
                yield obj, owners[symbol], symbol


def reach(graph, start):
    seen, todo = {start}, [start]
    for obj in todo:
        for dep in sorted(graph[obj] - seen):
            seen.add(dep)
            todo.append(dep)
    return seen


def report(edges, omit):
    nodes = {v for a, b, _ in edges for v in (a, b)}
    graph = {n: set() for n in nodes}
    rev = {n: set() for n in nodes}
    for a, b, symbol in edges:
        if a == "message" and symbol in omit:
            continue
        graph[a].add(b)
        rev[b].add(a)
    deps = reach(graph, "message")
    print("omit", sorted(omit), "objects in edges", len(nodes))
    print("message imports from", *sorted(graph["message"]))
    print("reachable including message", len(deps),
          "mutually reachable", len(deps & reach(rev, "message")))
    print("includes", *sorted(deps & {"graphics", "xhci18", "surface",
                                     "guest", "service", "net18", "names"}))


path = Path(sys.argv[1])
if path.is_dir():
    lines = [" ".join(e) for e in extract(path)]
    Path(sys.argv[2]).write_text("\n".join(lines) + "\n")
else:
    lines = path.read_text().splitlines()
edges = [line.split() for line in lines]
report(edges, set())
report(edges, {"service_name"})
