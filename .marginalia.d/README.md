# The reading site, in small scripts

These files say how [Marginalia](https://github.com/go-go-golems/marginalia) shows
this repository. The first line of each says what it is for.

| File | What to change there |
|---|---|
| `10-site.js` | the title, and which folders are source |
| `20-texts.js` | the lists of texts, and their names at the left |
| `30-tickets.js` | tickets and diaries. The rules come with Marginalia |
| `40-links.js` | words that become links: "lab 5", "report 05", "M2" |
| `50-labs.js` | what is closed in a lab |
| `60-processors.js` | the page "Processors", and the line on cards about the other processor |
| `70-search.js`, `lib/commands.js` | what Ctrl-K finds, and the commands that it copies |

`marginalia help javascript` explains all words. After a change:

```sh
marginalia config                           # does it load, and what does it find?
marginalia run .marginalia.d/test/site.js   # does every link have its place?
```

A rule counts as soon as its file is saved. After another title, list or folder of
the source, start the page again ([AGENTS.md](../AGENTS.md)).

- **x86-64 leads.** If a name exists for both processors, a text means the one for
  x86-64, unless its beginning says that it is about AArch64. `marginalia config` says at
  `choose` how many words this changes. Ask it here and not in a fresh clone: there
  clang may not run, and Marginalia finds other names first.
- **"M2" is a link only in texts after 28 December 2026.** On that day M2 and M3
  changed places, and older texts mean something else.
