# QuickJS 2026-06-04

A JavaScript engine by Fabrice Bellard and Charlie Gordon, under the MIT licence
(`LICENSE`), unchanged. The program `js` contains it (`runtimes/quickjs/`). The
nucleus and the monitor do not.

It comes from <https://github.com/bellard/quickjs>, commit
`6daaa0f12ac4614ffe81376f6f86cc962d4693e7`, by way of the earlier project.

| File | What it is |
|---|---|
| `quickjs.c` | the language: the parser, the compiler to its bytecode, the interpreter, and all objects |
| `libregexp.c`, `libunicode.c` | regular expressions, and what a letter is |
| `dtoa.c` | numbers with fractions as text, and back |
| `cutils.c` | buffers that grow |
| `VERSION` | becomes a part of the engine |
| `SHA256SUMS` | `build.sh` checks the files with it |

Left out: its library for files and processes, its command line program, and its
tests.

What it wants from a C library is in `runtimes/quickjs/`: the headers in
`include/`, with only what it uses, and the functions in `library.c` and
`memory.c`. The mathematics is in `vendor/musl/`.

Compiling both takes about 40 seconds. `tools/build.sh` does it again only when
one of these files, a header or an option has changed.

## What to know about it

- It asks our program after 10,000 jumps and calls whether it should stop. A
  function in C that is a long loop itself, such as `indexOf` in a long text, does
  not ask.
- Objects that hold each other are found by a collection. It runs when memory has
  grown by half. `main.c` starts one when there was too little memory.
