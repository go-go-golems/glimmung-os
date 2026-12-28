# SQLite 3.55.0

A database in one C file, in the public domain, unchanged. The monitor keeps the
history of all runs in it (`monitor/history/`). The nucleus does not contain it.

| File | What it is |
|---|---|
| `sqlite-amalgamation-3550000.zip` | from <https://sqlite.org/download.html>. `tools/build.sh` unpacks it into `out/sqlite/` |
| `SHA256SUMS` | `build.sh` checks the archive with it |
| `options.txt` | how it is compiled for the monitor, with a reason for each option |
| `include/` | the headers of the C library that it asks for, with only what it uses. `monitor/history/library.c` has the functions |

Compiling it takes about 13 seconds. `build.sh` does it again only when one of
these files has changed.
