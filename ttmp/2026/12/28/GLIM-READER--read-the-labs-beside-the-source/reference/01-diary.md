---
Title: Diary
Ticket: GLIM-READER
Status: active
Topics:
    - reader
DocType: reference
Intent: long-term
Owners: []
RelatedFiles: []
ExternalSources: []
Summary: How the reading site was made from the F12 reader, what clang tells about names, and which faults the tests and pictures showed.
LastUpdated: 2026-12-28T11:16:05.435982921-05:00
WhatFor: Reconstruct why the reader is as it is.
WhenToUse: Before changing how names, labs or source are found and shown.
---

# Diary

## Goal

Open a lab and see the source it talks about beside it. Each name in either text leads to its definition, its callers and the
documents that explain it. Tickets, diaries, commits, comments and notes are on the same site.

## Step 1: From the F12 reader to labs, source and names on one page

The F12 project already has a reader, but a good part of it serves a textbook, imported books and laptop runs that we do not
have. I kept what a lab needs, replaced its search for names by the compiler's own answer, and wrote the pages for the labs anew.
The site was running and committed before it was tested in depth.

The compiler's answer was the best decision of this step. `map` is a function in `boot/image.c`, a member in `boot->map`, a
variable in `tests/memory.c` and a word in many comments. Clang keeps the four apart without a rule of ours.

### Prompt Context
**User prompt (verbatim):** "also make a web UI / the webUI running locally that allows me to browse the source code of the driver, I think I'm not sure if in the f12-os repo we even have static analysis and all kinds of features for browsing the textbooks and diaries and sourcecode and links? we could start from there to build up the lab part of this as we go."

**Assistant interpretation:** Port the F12 reader into `reader/`, without the textbook, make the labs its centre, and find names with clang. Devloop with its drivers stays readable as a second source. The kernel's author works in the same tree meanwhile.

**Inferred user intent:** Understand the system by reading explanation and program together, in the browser, without searching by hand.

**Commit (code):** 83a2fb5 — "Read the labs beside the source on a local page"

### What I did
- Read all of `/home/manuel/code/wesen/2026-12-24--f12-os/reader` at `b8823af` (8,963 lines) and decided file by file.
- `reader/tree.py`: the files now, at a tag (`git archive` into `out/reader/`), and devloop's.
- `reader/names.py`: `clang -w -fsyntax-only -Xclang -ast-dump=json` for each C file in `out/compile_commands.json`; patterns for the rest.
- `reader/project.py`: labs, tickets, diary steps, and which document mentions a name or a file.
- `reader/store.py`, `comments.py` and `dock.js`: ported with few changes. `server.py`, `app.js`, `views.js`, `pages.js`, `threads.js`, `text.js`: mostly rewritten.
- Started it with `python3 reader/server.py` in the tmux session `glimmung-reader`.

### Why
- **Clang's tree, and not libclang.** `python3 -c "import clang.cindex"` fails here: no such module. The JSON needs nothing but the compiler that builds the kernel, and one file takes about 20 ms.
- **A tag for each lab.** Line 90 of `boot/image.c` moves with every lab. Links of a lab lead to the source at the lab's tag, so they stay right without anybody maintaining them.
- **The changes shown at a tag are those since the tag before.** They are what the lab added.
- **A search in the text stays as a second way,** and the card says so. Assembly labels, symbols of the linker script, scripts and devloop's 1,993 files have no other.

### What worked
- The names of the whole tree take 0.2 s, and 0.0 s if nothing changed. `struct boot_info`, `build_id_note` from `kernel.ld` and the label `start` in `entry.S` are found.
- An idle server with one open page uses 0.7 % of one processor (10 ticks in 15 s) and 56 MB.

### What didn't work
- `tmux new-session -d -s glimmung-reader 'python3 reader/server.py; exec zsh'`, then Ctrl-C: `can't find pane: glimmung-reader`. Ctrl-C ended the shell around the server as well, and with it the session. Later a script sent Ctrl-C to a shell that was still starting, with the same result. Now the session holds a plain shell and the server is typed into it.
- `git commit -- reader` took `reader/__pycache__/*.pyc` along. Amending with `git commit --amend -- reader` put them back, because a commit with a path takes the files from the folder and not from the index. `git rm --cached`, a line in `.gitignore`, and an amend without a path removed them. The commit had not been pushed.

### What I learned
- Clang leaves out `file` and `line` in a place that has the same ones as the place printed before. So every place must be read, in order, also the uninteresting ones.
- Clang counts columns in bytes. The page counts characters, so a line with `—` in it needs a conversion.
- Types and macros have no place of their own in the tree. They come from the words of the text, without comments and strings.

### What was tricky to build
- The same file is compiled twice, for the loader and for the kernel. A name is therefore identified by the place of its declaration and not by clang's number, which differs between runs.
- A word in a document has no compiler. `at`, `use` and `run` are names in our source. A word becomes a link only with `()` behind it, after `struct`, or alone between backquotes.

### What warrants a second pair of eyes
- `text.js`: everything from a file or a comment is escaped there. `test_text.mjs` tries scripts and strange addresses.
- `server.py`: it answers only `127.0.0.1` and `localhost`, and refuses another site's origin.

### What should be done in the future
- N/A

### Code review instructions
- Start at `Unit.visit` in `reader/names.py`, then `refs` in `reader/text.js`.
- Open `/src/boot/image.c`, press `map`, and compare the callers with `grep -n 'map(' boot/*.c boot/uefi/*.c`.

### Technical details
- Addresses: `/lab/01-the-first-line`, `/src/boot/image.c?at=lab-01#L90-95`, `/name/boot/image.c/map`, `/ticket/GLIM-BOOT`, `/doc/PATH`.
- Comments are in `reader/private/comments.db`, which git ignores.

## Step 2: What tests and pictures showed

I wrote four tests and looked at pictures of each page, light and dark, wide and narrow. Both found faults that reading the code
had not shown me.

Then I went through the code once more, because the HTML stood in strings of up to 440 characters. One helper that builds an
element and escapes its attributes replaced them, and the list of files became a module of its own.

### Prompt Context
**User prompt (verbatim):** See Step 1.
**Assistant interpretation:** Finish the site: test it, look at it, and leave code that a newcomer can read.
**Inferred user intent:** As in Step 1.
**Commit (code):** bc1b34e — "Test the reader and repair what the tests and pictures showed"; the clean-up is in the commit that contains this entry.

### What I did
- `reader/test_store.py`, `test_names.py`, `test_text.mjs`, `test_browser.mjs`, and `check.sh`, which runs them side by side.
- Pictures with Playwright's headless browser, never on Manuel's screen.
- `tag()` in `text.js`; `files.js` taken out of `app.js`; everything formatted at 80 columns.

### Why
- `test_names.py` checks the source as of `lab-01`. It does not change any more, so exact callers can be expected.
- `test_browser.mjs` starts a server of its own with an empty database, because it writes comments.

### What worked
- `SHORT=1 tools/careful.sh reader/check.sh`: 72 checks in the browser and the three other tests pass, in about 20 s with the shared limit.

### What didn't work
Each of these was visible in a picture or stopped a test:

- `tests/memory.c` is not in `compile_commands.json`, so it was read with patterns, and its variable `map` counted as six uses of the function. Such files are now compiled with plain `clang -std=gnu11`.
- A line in lab 2 begins with "571. The numbers fit." It became item 571 of a list. In Markdown, only "1." may begin a list inside a paragraph.
- Below each block of code in a lab was nearly half a screen of empty space. The block's class was `code`, and so was the class of the source listing, which ends with such a space.
- `/src/AGENTS.md` stayed empty: the page said `Cannot read properties of undefined`. The server sends no outline for Markdown.
- Under load, a lab opened without source beside it. The page had waited two seconds for the lab's text; now it waits for the text itself.
- `ask` in the kernel's guide led to a function of the reader's own `dom.js`. The reader's names now count only in texts about the reader.
- `prettier $O --write` with the options in a variable: `Ignored unknown option --single-quote --arrow-parens avoid --print-width 80`. zsh does not split a variable into words.
- My own first expectation in `test_names.py` was wrong: `map()` has two callers as of lab 1, `map_image` and `build_tables`.

### What I learned
- A picture of the whole way, from the first page to a lab with its source, is worth more than one of a single page. The empty space and the missing source appeared only there.

### What was tricky to build
- 80 columns of source beside a lab on a screen of 1,440 pixels. The source gets 55 % of the width and 12-pixel type below 690 pixels; the lab keeps about 60 characters in a line.

### What warrants a second pair of eyes
- `sync` and `steady` in `threads.js` and `app.js`: they bring a view up to date while somebody writes in it.

### What should be done in the future
- N/A

### Code review instructions
- `SHORT=1 tools/careful.sh reader/check.sh /tmp/pictures`, then look at the pictures.

### Technical details
- Playwright comes from npm's cache; `PLAYWRIGHT` can name another folder.

## Step 3: Diagrams, folded threads and exact links

The labs can draw now: sequences with mermaid, pictures as SVG, in light and dark. Threads of comments fold. Where a topic first
comes up, the labs link the section of the manual, and each link was compared with the heading on its page.

### Prompt Context
**User prompts (verbatim):** "btw are you polling comments in the frontend app? i just left one, not sure if you saw it", "can you add mermaid + svg support to the labs, that way we can for example add a sequence diagram for the loading and memory setup part.", "also TLB diagrams and stuff like that", "make comment threads collapsable", "are you adding diagrams to the other labs too?", "what happens when I "Resolve" a thread, does it still stay in the page collapsed?"
**Assistant interpretation:** Make the labs explain with pictures, and make comments work as a conversation.
**Inferred user intent:** Understand order and structure at a glance, and get an answer where the question came up.
**Commit (code):** 499b840 — "Draw diagrams in the labs, fold comment threads, link the exact manual pages"

### What I did
- `reader/diagrams.js`, mermaid 13.0.0 unchanged in `reader/vendor/`, fetched with the first diagram.
- `reader/comments.py wait` runs beside my work and ends when a comment arrives.
- Pictures and diagrams in the labs. `colors.css` moved to `monitor/page/`, because the monitor's page uses it as well.

### Why
- **An svg block becomes an image.** Images run no programs, so a text cannot bring one into the page.
- **SVG for structure, mermaid for order.** mermaid places boxes by itself, and for page tables the place has a meaning.

### What worked
- A comment about `serial_write` showed that lab 1 used the serial port without saying who connects it. The answer went into the lab, too.

### What didn't work
- The sequence of `launch.S` had two steps in the wrong order. I found it by going through the code line by line.

### What I learned
- A diagram states more than a sentence does, for example an order that the text leaves open. So it needs its own comparison with the code.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- Links to `cdrdv2-public.intel.com` name a page of one edition. A new edition moves the pages.

### What should be done in the future
- N/A

### Code review instructions
- `reader/diagrams.js`, then lab 1 in light and dark.

### Technical details
- `SHORT=1 tools/careful.sh reader/check.sh`: 83 checks in the browser.

## Step 4: Reports and READMEs

The reports from the vault are in the repository now, and the reader shows them. The repository has a page that greets a visitor, and the five folders that people ask about first have one each.

### Prompt Context
**User prompts (verbatim):** "add the reports into the repo and the lab web as well. (including the previous ones)", "Add a ncie README landing page", "add READMEs in nucleus and monitor", "and tools/", "and reader/", "and lib/"
**Assistant interpretation:** Everything that explains the system should be reachable from the repository, and each folder should say what it is.
**Inferred user intent:** Somebody who finds the repository can start without a guide.
**Commit (code):** b10f3fa — "Show the reports in the reader, and greet a visitor with a README", and the one after it

### What I did
- `reports/NN-title.md` are unchanged copies, numbered in reading order. The vault keeps the originals.
- `reader/text.js` follows Obsidian's `[[note]]` to our copy, or shows the words if there is none.
- READMEs at the top and in `nucleus/`, `monitor/`, `lib/`, `tools/` and `reader/`.

### Why
- **A folder's README has what no single file can say**: the order of a start, the list of requests, which names are read from outside. What a file does stands at its own top.

### What worked
- Writing the README of `lib/` made a dependency visible that no document had: the monitor finds `the_log`, `the_crash` and `the_stop` by their names, so these names belong to the agreement.

### What didn't work
- I committed `b10f3fa` with the words "Tested: reader/check.sh" although 2 of the browser's checks had failed in that run: `reading: locator.waitFor: Timeout 8000ms exceeded`. The commit stood in the same command as the test and did not depend on its result.
- The failure was the test's own. A new server reads all names first. Beside other work the first answers took 3 s, and in two runs more than the 8 s that the test allows. The test now asks for these files once before it begins.

### What I learned
- A test and the commit that relies on it do not belong into one command, unless `&&` stands between them.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The table of requests in `monitor/README.md` repeats `routes.c`. Nothing compares them.

### What should be done in the future
- `boot/`, `arch/` and `tests/` have no README.

### Code review instructions
- Open the README in the reader and follow its links.

### Technical details
- `SHORT=1 tools/careful.sh reader/check.sh`: 95 checks in the browser.
