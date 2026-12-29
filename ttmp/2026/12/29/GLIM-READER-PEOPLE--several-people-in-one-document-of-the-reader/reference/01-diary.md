---
Title: Diary
Ticket: GLIM-READER-PEOPLE
Status: active
Topics:
    - reader
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: ""
LastUpdated: 2026-12-29T12:48:03.896293033-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Goal

How the reader learned to tell people apart and to show where they are: what was tried, what failed,
and what the review changed.

## Step 1: Design

The reader had one kind of visitor. Everybody could write, everybody could change everybody's
unanswered comment, and the private notes went to each device. So the first part of the work is not
the pointer but the question who somebody is.

### Prompt Context

**User prompt (verbatim):** "also allow multiple users to collaborate on a document (leaving the comments, seeing another persons cursor and highlights)."

**User prompt (verbatim):** "Create a new ticket, + design doc (and a deepseek review), then implement, commit + diary (see skill), then vault report + deepseek review"

**Assistant interpretation:** Names at comments, pointers and selections of others in the text, without passwords.
**Inferred user intent:** Read the labs together with somebody on another device.
**Commit (code):** 28d8aae — the design

### What I did
- Wrote the design document, with three steps that can each be tried.
- Started DeepSeek's review with `scripts/01-design-review.sh`.

### Why
- A place is a line of the file and a number of characters. Pixels mean nothing to a window of another width.
- A cookie and no password: the reader runs in a home network, and a name is not proof.

### What worked
- The review found a mistake in the cookie that I would not have tested (step 4).

### What didn't work
- The review took about ten minutes, so steps 1 to 3 were written before it could be read.

### What I learned
- N/A

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The rules for old messages without a person: anybody can still change those.

### What should be done in the future
- N/A

### Code review instructions
- Read the design document's table of rules.

### Technical details
- The id that others see is the first 12 digits of the SHA-256 of the cookie.

## Step 2: Names, colours, and whose comment it is

A cookie names the browser, a table keeps name and colour, and each message knows its person. Only
the author can change a message, and a note goes only to its author.

### Prompt Context
**User prompt (verbatim):** (see Step 1), and while it was being tested: "disallowed mimetype for people.js: application/json"
**Assistant interpretation:** Step "People" of the design; and the running reader is broken.
**Inferred user intent:** The reader stays usable while it is being changed.
**Commit (code):** 90c02c7 — "Tell the people in the reader apart: names, colours, own comments and notes"

### What I did
- `reader/store.py`: version 2 of the file, a copy before the change, the rule `OWN`.
- `reader/server.py`: the cookie, `/api/me`, `visible()`. `reader/people.js`: the circle and its window.

### Why
- The comments' file is the only copy. So the change of format first writes `comments-1.db`.

### What worked
- After the restart: 23 threads and 67 messages in both files.

### What didn't work
- The page of the running reader broke: "disallowed mimetype for people.js: application/json". The
  server reads JavaScript from the disk at each request, but its list of allowed files is Python and is
  read at the start. The new `app.js` asked for a file that the old server did not know, and it
  answered with an error in JSON. A restart repaired it.

### What I learned
- A new file of the page needs the restart in the same moment as the change of `app.js`.

### What was tricky to build
- Two programs can open an old file at once. The copy and the change are therefore under one
  `BEGIN IMMEDIATE`, and the version is read again behind it. The test opens an old file from six threads.

### What warrants a second pair of eyes
- `renew()` in `store.py`.

### What should be done in the future
- N/A

### Code review instructions
- `python3 reader/test_store.py`

### Technical details
- Messages without a person are from before. Notes without one go only to 127.0.0.1.

## Step 3: Who is here, pointers and selections

Each window reports its place at most every 80 ms. The server keeps the places in memory and sends
them with the events that the page already listens to. The other page turns line and characters back
into a place on its own screen.

### Prompt Context
**User prompt (verbatim):** (see Step 1), and: "I can't seem to type my name in the dropdown." / "nor see the color square except the one selected"
**Assistant interpretation:** Steps 2 and 3 of the design, and two mistakes from step 1.
**Inferred user intent:** It has to work with a real keyboard.
**Commit (code):** 59e82e6 — "Show where the others are: circles, pointers and selections"

### What I did
- `reader/here.py`: the places, a condition that wakes the event streams.
- `reader/people.js`: `spot()` from a node to line and characters, `find()` back, flags, highlights.

### Why
- The browser's CSS Custom Highlight API paints a selection without changing the text's elements, so
  folding, links and my own selection are not disturbed.

### What worked
- Test with a window of 1300 and one of 700 pixels: the flag stands at the same word, and the
  selected words are the same.

### What didn't work
- **No key reached the name field.** The handler was `m.onkeydown = e => e.key === 'Escape' && off()`.
  For every other key it gives back `false`, and a handler set in this way that gives back `false`
  forbids the key. My test had used `fill()`, which sets the value without any key, so it passed.
- **Seven of eight colours were invisible.** `.menu button` sets `border: 0; background: none`, and it
  is more specific than `.face`. The screenshot of my test did not show the open window.

### What I learned
- A test of a field has to type. `fill()` tests the form behind it, not the field.

### What was tricky to build
- While a report was on its way, the next place was thrown away. When the pointer then stopped, the
  others saw the place before the last until the next sign of life. Now it is sent afterwards.

### What warrants a second pair of eyes
- The loop in `Handler.events()`: it waits for people but reads the disk only every 0.4 seconds.

### What should be done in the future
- For many people: send only what changed, not the full list.

### Code review instructions
- `ONLY=people SHORT=1 tools/careful.sh node reader/test_browser.mjs`

### Technical details
- `{window, path, at, point: [line, characters], from, to}`; forgotten after 15 seconds without a sign.

## Step 4: DeepSeek's review of the design

The review has 32 points. Many ask for what the code already did. Five were right and are changed.

### Prompt Context
**User prompt (verbatim):** (see Step 1)
**Assistant interpretation:** Read the review, check each point against the code, change what is right.
**Inferred user intent:** Mistakes are found by somebody who does not know the author's thoughts.
**Commit (code):** 59e82e6, together with step 3

### What I did
- `SameSite=Lax`, reserved names, one circle for each person, a flag that measures a character, no
  taking back of notes through the request for comments.

### Why
- With `Strict`, a click on a link from another site arrived without the cookie. The server took the
  visitor for a new one and replaced the cookie, and their own comments were no longer theirs.

### What worked
- The test follows such a link from `http://other.example/` and is still the same person.

### What didn't work
- No failures observed.

### What I learned
- The usual advice "Strict is safer" is wrong for a cookie whose absence creates a new person.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- What I left: everybody's page wakes when somebody writes a note, though it is not shown.

### What should be done in the future
- N/A

### Code review instructions
- Compare `sources/design-review.txt` with "What the review changed" in the design.

### Technical details
- The full suite: 208 checks in the browser.

## Step 5: Comments among people

The design let every comment wait for Claude. Manuel saw at once that people also talk to each other.

### Prompt Context
**User prompt (verbatim):** "we should have an option for only human comments, where you don't need to react until mentioned. Maybe we should keep the normal comment, with [x] send to agent checked per default per message or so, you decide what best UX" (comment ffc2dd in the reader)
**Assistant interpretation:** A checkbox for each message, and a mention that always asks.
**Inferred user intent:** Talk about a text without waking an agent each time.
**Commit (code):** d2af1e5 — "Comments among people: a checkbox that asks Claude, ticked at first"

### What I did
- Column `ask`, version 3 of the file, `since()` and `asks()` in `store.py`, the checkbox in `composer()`.

### Why
- See "Comments among people" in the design.

### What worked
- 212 checks in the browser. 25 threads and 70 messages before and after the change of the file.

### What didn't work
- I answered the comment without reading its second message, "where are comments stored anyway?", which
  had arrived in between. My command printed the thread and sent the answer in one go. It got a second
  answer.

### What I learned
- Read the thread in one command and answer it in the next.

### What was tricky to build
- A thread waited if its *last* message was from a person. With the checkbox, a message among people can
  follow a question to Claude, and the question must not get lost. So the rule looks at all messages
  since Claude's last answer.

### What warrants a second pair of eyes
- The rule for `@claude` exists twice, in `store.py` and in `threads.js`.

### What should be done in the future
- N/A

### Code review instructions
- `python3 reader/test_store.py`, the part "a message among people".

### Technical details
- `(?<!\w)@claude\b`, without regard to capitals, so an address like `me@claude.example` does not ask.

## Step 6: LLM instead of a name, the report and its review

The reader said "Claude" in many places. It says "LLM" now, and the mention is `@llm`. Then the report
was written, read by DeepSeek without any other knowledge, and corrected.

### Prompt Context
**User prompt (verbatim):** "replae "Claude" with "LLM" and @llm to make it more generic"
**Assistant interpretation:** Every text that the reader shows, and the mention.
**Inferred user intent:** The reader should not depend on one product.
**Commit (code):** 9855562 — "Reader: say LLM and @llm instead of a product's name"

### What I did
- Changed the texts, comments and tests in `reader/`.
- Measured the time of an event with `scripts/02-time-of-an-event.mjs`.
- `scripts/03-newcomer.sh`; the review is in `sources/report-review.txt`.

### Why
- The author of an answer is still stored as "claude". Changing it would need a new version of the
  comments' file, and nobody sees it.

### What worked
- After 12 seconds: median 2.9 and 2.8 ms, at most 15.9 and 11.6 ms, 40 events each.

### What didn't work
- The first measurement had one event of about 1200 ms in each run, some four seconds after the start.
  The new server was probably still building its index of names. I did not profile it; after waiting,
  it was gone.

### What I learned
- The reviewer could not tell whether "answer" in the rules means one from the LLM or from anybody.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- N/A

### What should be done in the future
- Try it with two people on two devices, on a phone, and in Firefox.

### Code review instructions
- `reader/check.sh`

### Technical details
- 212 checks in the browser.
