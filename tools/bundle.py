#!/usr/bin/env python3
"""bundle.py TO FILE ... — put programs and texts into one file, which the
loader brings along (lib/program/bundle.h). The first one is started by the nucleus. A
program NAME.elf gets the name NAME, services/NAME/service.js becomes
service:NAME, and every other file keeps its own."""
import os, struct, sys

to, files = sys.argv[1], sys.argv[2:]
at = 16 + 40 * len(files)
head, body = b"GLIMPROG" + struct.pack("<Q", len(files)), b""
for path in files:
    with open(path, "rb") as f:
        data = f.read()
    name = os.path.basename(path).removesuffix(".elf").encode()
    if name == b"service.js":  # init installs these
        name = b"service:" + os.path.basename(os.path.dirname(path)).encode()
    assert len(name) < 24, f"the name {name} is too long"
    head += struct.pack("<24sQQ", name, at + len(body), len(data))
    body += data + bytes(-len(data) % 8)
with open(to, "wb") as f:
    f.write(head + body)
