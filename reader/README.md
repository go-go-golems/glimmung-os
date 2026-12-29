# The reader

A local web page that shows the labs beside the source they talk about. Every
name in the source and in the texts is a link: to its definition, the comment
that explains it, its callers, and the lab in which it was written.

```sh
tools/build.sh                  # once, so that the names are known
python3 reader/server.py        # then open http://127.0.0.1:8767/
```

It needs Python 3, git and clang, and no packages. `--port` chooses another port.

`--network f.local` lets other computers use it, under that name of this one, and
without a password: whoever is in the network can read everything here, also notes,
and write comments. Only the source of devloop is not shown to them.

## The list at the left

Its sections can be folded, and the browser remembers which are open. Which files
belong to a section, the folder decides:

| Section | Folder |
|---|---|
| Labs | `handbook/*.md` |
| Additional documents | `handbook/additional-documents/` |
| Labs on Arm | `handbook/aarch64/` |
| Reports | `reports/` |
| Tickets | `ttmp/` |

So a new document only has to be put into its folder. Its name in the list comes from
the name of the file. For another section, add a line to `TEXTS` in `files.js`.

## What you find there

- **Labs, reports, tickets, diaries and commits**, from the files of this
  repository. A page that is open follows when its file changes.
- **The source**, as it is now or as it was at the end of each lab.
- **A switch: x86, Arm or both.** Parts of a text can be for one processor. In the
  Markdown file they begin with a line `<!-- x86 -->` or `<!-- arm -->` and end with
  `<!-- both -->`. Elsewhere, such as on GitHub, everything is shown.
- **The card of a name**: where it is defined, its comment, who calls it. It appears
  when the pointer rests on the name, in a text and in source.
- **Registers and instructions** lead to the manuals, and their card says what they are
  for. The list is `manuals.js`.
- **Folding.** A click on a heading folds its section, up to the next heading of the same
  level. A link into a folded section opens it.
- **Comments.** Click on the number of a line, or on the `+` beside a paragraph.
  Drag over several numbers for several lines.
- **Ask Claude**, a checkbox at each comment. Without it, the comment is for the other
  people: it does not wait, and Claude is not woken. A reply begins with the choice of the
  message before it, and `@claude` in the text always asks.
- **Several people.** Each browser is a person with a name and a colour; the circle at
  the top right changes them. One sees who else is here, and their pointer and selection in
  the text (`people.js`, `here.py`). A click on a circle goes to where that person is. There
  is no password: names are not proof. Only the author changes a comment, and a note is
  shown to nobody else.
- **A tracker** at the bottom right: what Claude works on (●), what comes next (○) and
  which comments wait (✎). After 5 seconds it is only a circle: green if there is work,
  with the number of comments. The pointer opens it. `comments.py doing` fills it.
- **Notes** to yourself. They are private and nobody answers them.
- **Tiles.** Drag a tab to the edge of a view to see two things side by side.
- `/` finds a file or a name.

Comments and notes are in `reader/private/comments.db`, which is not in git.
There is no other copy.

## Answering comments

The other side is a program for the terminal. Claude uses it, and so can you:

```sh
python3 reader/comments.py wait                 # until there is a new comment
python3 reader/comments.py reply ID <<'END'
`map()` in boot/image.c:90 does this.
END
```

## Files

| File | What it does |
|---|---|
| `server.py` | answers the browser's requests |
| `tree.py` | the files: now, at a lab's tag, and what has changed |
| `names.py` | what each name means. For C, clang tells it |
| `project.py` | labs, reports, tickets and diaries |
| `store.py`, `comments.py` | comments and notes, and the program that answers them |
| `app.html`, `app.js` | the page: what is open, and where |
| `dock.js` | the tiles |
| `files.js` | the list at the left, and the search |
| `pages.js`, `views.js`, `threads.js` | the overviews, a file or a text, the comments |
| `text.js` | text into HTML: Markdown, colours in the source, links |
| `diagrams.js`, `vendor/` | draws Mermaid diagrams with the library of that name |
| `dom.js`, `style.css` | small helpers, and how it looks. The colours are in `monitor/page/colors.css` |

Two rules for changes: `text.js` turns every text from a file or a comment into
harmless HTML before the page shows it. And the server listens on `127.0.0.1`
only and refuses requests from other sites, because a program that can act on
this computer reads what is written here. `--network` opens it to one network, and
pages of other sites are still refused.

## Tests

```sh
reader/check.sh
```

This needs Node.js and the package `playwright`. The browser's part uses a
database of its own.

[The ticket](../ttmp/2026/12/28/GLIM-READER--read-the-labs-beside-the-source/index.md)
has the design and the diary.
