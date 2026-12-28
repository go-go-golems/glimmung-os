---
Title: Labs, source and diaries on one local page
Ticket: GLIM-READER
Status: active
Topics:
    - reader
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: What the local reading site shows, how it finds the meaning of a name, and what was taken from the F12 reader.
LastUpdated: 2026-12-28T11:20:00-05:00
WhatFor: Understand or change the program in reader/.
WhenToUse: Read before changing how labs, source or names are shown.
---

# Labs, source and diaries on one local page

## What works at the end?

`python3 reader/server.py` starts a site at `http://127.0.0.1:8767/`. Its
first page lists the labs in order. Open lab 1, and the source it talks about
stands beside it. In the lab, `boot/image.c:90`, `map()` and
`struct boot_info` are links. In the source, each name can be pressed: a card
shows the comment above its definition, who calls it, what it calls, where it
is used, and which labs and documents mention it.

Tickets, design documents, diaries, commits, comments and private notes are
on the same site.

## Which question does it answer?

Someone who reads the labs has two texts in front of them: the explanation
and the program. An editor shows the program well but knows nothing of the
labs. A rendered Markdown page shows the lab but turns `map()` into two dead
words. The reader joins them in both directions: from the explanation to the
exact line, and from a function back to each explanation of it.

There is a second difficulty. A lab is about the program as it was at that
point. By lab 7, line 90 of `boot/image.c` is another line. So each finished
lab has a git tag, `lab-01` and so on, and the links of a lab lead to the
source as it was at that tag. The page says so and leads to the newest
version with one press.

## The parts

```text
 the browser                            reader/server.py, 127.0.0.1:8767
   app.html, style.css, colors.css
   app.js      what is open, and where    tree.py     files now, at a lab's
   dock.js     tiles and tabs                         tag, and of devloop
   files.js    the list at the left       names.py    what a name in the
   views.js    a file, a document                     source means
   pages.js    labs, tickets, commits,    project.py  labs, tickets, diaries,
               a name                                 and who mentions a name
   threads.js  comments and notes         store.py    comments and notes
   text.js     text to HTML               comments.py answering them
   dom.js      small helpers
```

The server sends JSON and the page makes HTML of it. Python's standard
library and the browser's own modules are enough, and nothing is built.
`reader/check.sh` runs the four tests.

## What does a name mean?

Take `map` in `boot/uefi/main.c`. A search for the three letters also finds
`boot->map`, which is a member of a structure, and the word in comments.
Only the compiler knows which is which. Clang can print the tree it builds
from a file:

```sh
clang ... -fsyntax-only -Xclang -ast-dump=json boot/uefi/main.c
```

Each use of a name in that tree has its line and column and the number of the
declaration it refers to. `names.py` runs this for each file in
`out/compile_commands.json`, which `tools/build.sh` writes, with the options
that the real build used. One file takes about 20 ms. The result is kept
until a source file changes.

Three things are not in the tree with a place of their own, and come from
the text between comments and strings instead: the names of types, macros,
and the member names in `{ .magic = ... }`. Labels in assembly files and
symbols of the linker script come from patterns.

A C file that has no command there, such as `tests/memory.c`, is compiled with
plain `clang -std=gnu11`. The first version read it with patterns instead, and
then its variable `map` counted as six uses of the function `map()`.

A file that does not compile at the moment is read with patterns alone. So are devloop's files. Then a card says that its
answers come from a text search.

| Kept from two compilations | How |
|---|---|
| `boot/image.c` is compiled for the loader and for the kernel | the same place in the same file is the same name |
| two kernels each have a `kernel_main` | a use belongs to the definition in the nearest folder |

## How should a lab be written so that its links work?

A lab is ordinary Markdown in `handbook/NN-name.md`. Its first heading is
`# Lab N: Title`, and its first paragraph appears on the first page.

| In the text | Leads to |
|---|---|
| `` `boot/image.c` ``, `` `boot/image.c:90` ``, `:90-95` | the file, the line, the lines |
| `` `image.c` `` | the file, if only one has that name |
| `` `map()` `` or `` `map` ``, `struct boot_info` | the definition; a card appears if the pointer rests on it |
| ` ```c boot/image.c:90 ` | the block of code gets a line above it that says where it is from |
| devloop's `` `loader.c:329` `` | devloop, if the same paragraph says "devloop" |
| `[text](02-other-lab.md#a-heading)` | another lab and its heading |

A plain word is never a link, because `use` and `at` are also names in our
source. Line numbers are those of the lab's own tag, so they stay right. The
list of changed files at the end of a lab and the way to the next lab come
from the tags; the lab does not have to contain them.

## What was taken from the F12 reader?

The F12 project has a reader of 8,963 lines, 899 of them tests, for a book of 23 chapters, for
imported books and for runs on the laptop
(`/home/manuel/code/wesen/2026-12-24--f12-os/reader`, revision `b8823af`).

- **Ported:** tiles and tabs, highlighting, Markdown, changes since a commit,
  tickets, commits, comments and notes with the rule that finds their lines
  again, and the checks that refuse other hosts and other sites.
- **Replaced:** patterns by clang, sections of the book by labs, one diary
  folder by the diaries of the tickets.
- **Left out:** the textbook, imported books, runs on the laptop, copies of
  Linux files, and the list of updates.

What remains has about 6,600 lines without the tests, against 8,064. The HTML
is written with one helper, `tag()`, that escapes every attribute.

## Devloop as a second source

Our documents refer to devloop in many places. Its folder, with its drivers,
appears as `devloop/` beside our own files, for reading only. "Devloop's
`loader.c:329–433`" is a link into it, because the paragraph names devloop.
Without the folder, the section is missing and nothing else changes.

## Colours and type

The developer page that the monitor will serve should look like it belongs
to this site. All colours are in `reader/colors.css`, so the monitor can
serve the same short file.

| Variable | For |
|---|---|
| `--paper`, `--panel`, `--line` | the page, a quiet surface, a thin rule |
| `--ink`, `--quiet` | text, and text of less weight |
| `--link` | everything that can be followed, and the current item |
| `--wait` | what needs a person: a waiting comment, a warning |
| `--good`, `--gone` | added and removed lines |
| `--word`, `--string`, `--number`, `--note` | in source: keywords, text, numbers, comments |

Comments in our source explain why, so `--note` is as easy to read as the
code beside it.

## Steps

1. The port: labs, source, documents, diaries, tickets, commits, comments.
2. The names from clang, the card, and the page of a name.
3. The source at a lab's tag, the files of a lab, devloop.
4. Look at it in light and dark, and test it in a browser.

## What it cannot see

A call through a pointer leads to the pointer's member, not to the function
that it holds. Code that the current options switch off with `#if` is not in
the tree. Uses in assembly are found by their text. The source at a lab's tag
is compiled with the options of today's build, because the build's own list is
not kept in git; a file that needs an option of its time falls back to
patterns.
