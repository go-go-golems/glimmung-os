---
Title: Names, pointers and selections
Ticket: GLIM-READER-PEOPLE
Status: active
Topics:
    - reader
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: Several people read and comment on one document at the same time, and see each other's pointer and selection.
LastUpdated: 2026-12-29T12:48:03.770612101-05:00
WhatFor: Know what is built, in which steps, and why.
WhenToUse: Before and while changing how the reader tells people apart.
---

# Names, pointers and selections

## What will work at the end

Two people open lab 1, one on this computer and one on a tablet in the same network.

- Each has a name and a colour. Both stand at the top of the page, with the document that the
  other one is reading. A click leads to the place where that person is.
- When one moves the pointer over a word, a small flag with their name moves to that word on the
  other screen. When one selects a sentence, it is coloured there, too.
- A comment shows who wrote it. It appears on the other screen within a second, which already
  works today. Only its author can change it or take it back.

Try it with two browsers, or with one normal and one private window.

## What the reader does today

The reader is a small server in Python (`reader/server.py`) and a page in JavaScript. Comments are
in an SQLite file. Each page keeps one connection open, `GET /api/events`. The server looks every
0.4 seconds whether a file or a comment has changed, and if so sends one line. The page then asks
what is new.

The server cannot tell people apart. A message has an author, which is either `reader` or
`claude`. Everybody who is not Claude is the same reader. Three things follow:

1. Every comment says "You", on every screen.
2. Everybody can change everybody's unanswered comment.
3. **Notes to oneself are visible to everybody in the network.** They were made for one person on
   one computer. Since the reader is open to the network, that is no longer true.

## How a person is known

When a browser asks for a page and has no cookie of ours, the server makes one: 32 random hex
digits, `HttpOnly`, `SameSite=Lax`, `Path=/`, for a year. The browser sends it with every request, also
with the one for events, where JavaScript could not add a header.

The cookie is a secret. Whoever knows it is that person. So the others never see it. The server
computes the **public id** from it, the first 12 digits of its SHA-256, and only this one is stored
in messages and shown to other pages.

A new table has the name and the colour:

```sql
CREATE TABLE people (
  id TEXT PRIMARY KEY,      -- the public id
  name TEXT NOT NULL,       -- what the person has typed, at most 40 characters
  colour INTEGER NOT NULL,  -- 0 to 7
  ts REAL NOT NULL);
ALTER TABLE messages ADD COLUMN person TEXT;   -- NULL: from before, or from Claude
```

Somebody who has not chosen a name is "Guest". The circle at the top right opens a field for the
name. The box for a comment also has this field, as long as there is no name.

**This is not a protection against liars.** There is no password, because Manuel decided so for the
network at home. Anybody can call themselves Manuel. The cookie only prevents that one browser
changes what another one has written. The reader uses HTTP without encryption, so somebody who can
listen to the network can also read the cookie.

One person with two addresses is two people: a browser keeps separate cookies for `127.0.0.1` and
for `f.local`. They can have the same name.

### What changes for comments and notes

| | Rule |
|---|---|
| Change or take back | the person whose id is in the message. A message without one: as today, anybody |
| Reply, resolve, reopen | everybody |
| A note to oneself | only its author gets it from the server. A note without a person is from before, and only this computer itself gets it |
| Waiting for Claude | as today: every comment of a person waits for an answer |

The file with the comments is changed in place, from version 1 to 2. It has no copy anywhere, so
the server first makes one beside it: `comments-1.db`.

## Where somebody is

Pixels cannot be shared. The tablet is narrow, its lines break elsewhere, and a part may be folded.
What both pages have in common is the text. So a place is a **line of the file and a number of
characters**:

```json
{"path": "handbook/01-initial-boot.md", "at": "",
 "point": [219, 14],
 "from": [219, 0], "to": [221, 37]}
```

A paragraph of a document knows the line on which it begins (`data-a`), and a line of source knows
its number (`data-n`). `point` is the pointer: in the paragraph from line 219, after 14 characters
of its visible text. `from` and `to` are the selection, or are missing. Characters are counted
without the buttons that the page adds, such as "+".

`document.caretPositionFromPoint(x, y)` turns a pointer into a text node and an offset. Older
versions of Safari only have `caretRangeFromPoint`, with the same meaning.

On the other screen, a range from this character gives a rectangle, and the flag moves there. It
stands at a character and not at the exact point of the mouse, and that is what we want: it shows
which word is meant, with every width of the window.

Selections are painted with the **CSS Custom Highlight API**
([`CSS.highlights`](https://www.w3.org/TR/css-highlight-api-1/)). It colours ranges of text without
changing the elements of the page. The usual way, wrapping the words into `<span>`, would disturb
links, comments and the update of the page. There are eight colours, so eight fixed rules are
enough: `::highlight(person-0)` and so on. A browser without this interface shows only the flag.

## How it travels

```text
page A   pointer moves     --> POST /api/here   at most every 80 ms, only if it changed
server   remembers it in memory, wakes the pages
page B   GET /api/events   <-- event: people    all others, with name, colour and place
```

- **In memory only.** Where somebody is pointing is worth nothing after a restart, and it is
  nobody's business later.
- **The key is a window**, not a person: `person + window`, because one person can have two windows
  open. The window's number is made when the page is loaded.
- **Waking**: the connections for events sleep on one `threading.Condition` instead of
  `time.sleep(0.4)`. A new place wakes them. The search for changed files stays at every 0.4
  seconds, because it reads the disk.
- **Leaving**: a page that is hidden or closed says so (`navigator.sendBeacon`). A page that says
  nothing for 15 seconds is forgotten. A visible page repeats its place every 5 seconds.
- **Limits**: 64 windows, 2 KB for each message. What is longer is refused.
- Documents of the earlier project are shown only on this computer. A person who reads one of them
  is shown to others without a place.

The other ways: *WebSockets* need a protocol that Python's library does not have, and one direction
is enough here. A *shared text* in which several people type at once (CRDT) is another task: in the
reader, nobody types into the document. Only comments are written, and each has one author.

## What a person sees

- At the top right, one circle for every other person, also if they have several windows, with the first letter of the name and their
  colour. Resting the pointer on it shows the name and the document. A click opens that document at
  the paragraph where the person is. My own circle is the last one, and opens the field for my name.
- In the text, a thin line at the character and a flag with the name. After 5 seconds without a
  movement the flag becomes pale, so that it does not cover the text.
- If the place is in a folded section, or in a part for the other processor, there is no flag. The
  circle at the top stays.

## Steps

Each is one commit, and can be tried.

1. **People.** Cookie, table, name and colour; messages with a person; the rules for changing and
   for notes. *Try:* two browsers, a comment from each. The other one's has a name and no "Edit".
2. **Who is here.** `/api/here`, the event `people`, circles at the top, click to go there.
   *Try:* open another lab in one browser, and watch the circle of the other.
3. **Pointer and selection.** *Try:* select a sentence in a wide window, and look at a narrow one.

## Tests

- `test_store.py`: a file of version 1 is changed and keeps everything, with a copy beside it; the
  rules of the table above; a wrong person changes nothing.
- `test_browser.mjs`: two separate browser contexts with different widths. A name appears on the
  other page. The flag stands at the same word. The selection has the same text. A note of one is
  not in what the other gets. A closed page disappears.
- By hand: a tablet or telephone in the network. A finger has no pointer, but it can select.

## What the review changed

[DeepSeek's review](../sources/design-review.txt) came when steps 1 to 3 had been written. It was
right in these points, and they are changed:

- `SameSite=Strict` lost the person when they came by a link from another site: the request had no
  cookie, and the server replaced the old one. It is `Lax` now, and a test follows such a link.
- Nobody can be called "Claude" or "You".
- One circle for each person and not for each window.
- The flag measures a whole character. An empty range has no size in some browsers.
- Notes cannot be taken back through the request for comments.

These it asked for, and the code already had them: the server sends my own id and `mine` for each
message; a page without a moving pointer also says where it is; selections are sent when they
change; the disk is read every 0.4 seconds, however much the others move; the new connection begins
with a full list; people with one colour share one highlight.

These I left: a change of the file with the comments wakes every page, also if it was a note of
somebody else, so one can see *that* something was written. And each page gets the full list at each
movement. For the handful of people in a home that is little; for 64 it would not be.

## Comments among people

Manuel asked for this in a comment while step 3 was being tested. The design above said that every
comment waits for Claude. With two people that is wrong: they also talk to each other.

Each message now has a column `ask`, 1 by default, and the file has version 3. A thread waits for
Claude if a message with `ask` came after Claude's last answer. The page has a checkbox "Ask Claude",
ticked at first. A reply begins with the choice of the message before it. `@claude` in the text asks
in any case; the server decides that, in `asks()` of `store.py`, and the page only shows it.

The other way was a second kind of comment beside "comment" and "note". Then a conversation could
not change from one to the other, and that is what a mention does.

## Open questions

- Every comment still waits for Claude, also when two people talk with each other. A way to say
  "this is for Anna, not for Claude" may be needed later.
- Should a person be able to read without being seen? Not in these steps.
