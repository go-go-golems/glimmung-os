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

## Step 5: The reader in the local network, and comments from every device

Steps 5 to 9 were written afterwards, on 29 December 2026 at about 12:55, from the commits and from the session. The times are those of the commits.

The reader only answered this computer. Now it also answers in the network at home, and everybody there can comment without a password.

### Prompt Context
**User prompts (verbatim):** "start the diary server, but so i can reach it on the local network (f.local)", "\"Comments can only be written on the computer itself.\" what does that mean?", "ok i want to comment from other devices too. no need for password."
**Assistant interpretation:** Open port 8767 to the network under named hosts only, then allow writing as well.
**Inferred user intent:** Read and comment from a tablet or another computer.
**Commit (code):** 4525c5a (11:41), 1d482e7 (11:48)

### What I did
- `reader/server.py --network NAME ...`: listens on all addresses, and answers only requests for these names.
- The service `glimmung-reader` runs with `--network f.local 192.168.0.39`.
- First, only this computer could write. After the second and third prompt, everybody in the network can.

### Why
- A name in the `Host` line is checked because a foreign web page could otherwise reach the reader through a name that resolves to this computer.
- Files of the earlier project stay on this computer: that repository is private.

### What worked
- Requests from another address, with right and wrong names, behaved as described.

### What didn't work
- The first version refused comments from other devices with a sentence that did not say why. The question about it was the bug report.

### What I learned
- A comment may now come from anybody in the network. So Claude answers it and repairs texts, but asks in the session before it deletes or publishes something.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The rule for `Host` and `Origin` in `asks_as()`.

### What should be done in the future
- Notes to oneself are visible to everybody since then. Found on the same day, see GLIM-READER-PEOPLE.

### Code review instructions
- `welcome()` and `local()` in `reader/server.py`.

### Technical details
- `systemctl --user cat glimmung-reader` shows the service.

## Step 6: One text for two processors

The labs described x86-64, and separate chapters described Arm. Now one lab contains both, and a switch at the top shows x86, Arm or both.

I built the switch after a tentative sentence, and the user asked whether they had approved it. I stopped, explained, and went on after a clear yes.

### Prompt Context
**User prompts (verbatim):** "maybe we can have a tab on top or so, to select x86 / arm / both and then we hide the corresponding sections?", "did i approve?", "ok continue on the arm / x86 / both tab", "can we have a different \"accent colors\" for x86 and arm? like orange and that greyish teal? that way it's eaiser to see which section is for what", "and comments maybe red-ish>?"
**Assistant interpretation:** Marks in the Markdown, a switch in the page, lab 1 as the first example; a colour for each processor and red for comments.
**Inferred user intent:** Read one lab for the processor at hand, without jumping between two texts.
**Commit (code):** b9a3af8 (12:05), 71515fa, 59fcc87, c9bddd4 (12:20), 3fd3b05

### What I did
- `<!-- x86 -->`, `<!-- arm -->` and `<!-- both -->` in a text. `blocks()` in `text.js` gives each paragraph its processor.
- The switch sets one attribute at the top of the page, and CSS hides the rest.
- x86 is orange, Arm teal, comments red. A part for one processor is one piece with a line at its side, and can be folded.
- Lab 1 has its Arm parts, with numbers from a run on a Cortex-X925.

### Why
- Comments of Markdown are invisible on GitHub, so the text still reads well there.
- The page does not ask the server when the switch is used, so the place on the screen stays.

### What worked
- The switch works for texts that have no marks: they are shown always.

### What didn't work
- Built before it was approved. "maybe we can" is a question.

### What I learned
- A tentative sentence gets a proposal as its answer, and no code.

### What was tricky to build
- Consecutive paragraphs of one processor have to become one element, or each has its own line and its own fold button.

### What warrants a second pair of eyes
- N/A

### What should be done in the future
- Labs 2 to 9 have no Arm parts yet.

### Code review instructions
- `callout()` and `paragraphs()` in `reader/views.js`.

### Technical details
- `reader/test_text.mjs`, "text for one processor".

## Step 7: Plain names, and what one learns

The files and sections of the labs had names that made sense only after reading them. They now say what is in them, and each lab begins with a list of what one learns.

### Prompt Context
**User prompts (verbatim):** "launch a subagent to rename the other labs to have this pragmatic + boring titles", and comments in the reader, among them "Perfect do it" for the headings that all labs share, and for lab 2 "rewrite this into a bullet list of objectives / things we are going to learn in this chapter."
**Assistant interpretation:** Rename files, titles and headings in all nine labs, add the rule to AGENTS.md, and write the lists.
**Inferred user intent:** Find a subject by its name, and know before reading what a lab is about.
**Commit (code):** 50b29bf (12:07), 42e8abd (12:11, by a subagent), 77bcb29 (12:22), b8f3abc, ecb1504 (12:26), f0e6f65 (12:40), 5893323

### What I did
- Files such as `01-initial-boot.md`, 93 headings, and 46 headings that all labs share: Expected output, Prerequisites, Background, Implementation, Experiments, Sources.
- Lists "In this lab, you will learn" in all nine labs. Each list was compared with the headings and the text of its lab.
- Lab 1: the prerequisites for both processors come first, the packages for each after them.

### Why
- Old names in tickets and reports stay: they are history.

### What worked
- `reader/test_text.mjs` and the check of all links found no broken one afterwards.

### What didn't work
- A replacement over all files also changed tickets. I restored them and listed the files first the next time.
- The test of the Arm chapters compared file names and failed silently until I ran it by hand: `tools/aarch64/test.py` now finds a lab by its number.

### What I learned
- A rename needs a search in the tools and tests, too, and not only in the texts.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- Whether each list promises exactly what its lab teaches.

### What should be done in the future
- N/A

### Code review instructions
- `git show --stat 77bcb29`, then the outline of some lab.

### Technical details
- N/A

## Step 8: Virtual memory and the memory map

A reader who is new to page tables had to learn them inside of lab 1. Virtual memory now has a document of its own, and lab 1 keeps what one needs to write the code.

### Prompt Context
**User prompts (verbatim):** comments in the reader: "This is maybe a good point to make a additional document about virtual memory (and potentially move / copy some of the diagrams over, and just have a nice self contained virtual memory writeup.", "move, but leave some concise explanations here so that it can still be read by a newcomer.", "diagram should be shown for both architectures", "A diagram of the memory map would be good here"
**Assistant interpretation:** A document for both processors, three diagrams moved, one drawn for Arm, and one of the memory map for lab 2.
**Inferred user intent:** Read about one subject in one place.
**Commit (code):** 97a0111 (12:30), 81e070b, 12083b6

### What I did
- `handbook/additional-documents/virtual-memory.md`: addresses, page tables, the bits of an entry side by side, TLB, address spaces, changing tables, common mistakes.
- The walk through the tables for Arm, with the numbers of our own run.
- The memory map of lab 2: I built `lab-02` in a worktree, ran it, wrote its memory into a file with `pmemsave`, found the boot record by its first bytes and read the map from it.

### Why
- The old run had only kept sums, and a diagram needs addresses.

### What worked
- The new run gave the same sums as the table in the lab: 110,076 free, 6,540 only for the start, 4,668 of the loader, 512 that stay, 4,922 for tables, 69,798 reserved.

### What didn't work
- `pmemsave 0 0x20000000 /tmp/...` wrote no file and QEMU gave no error that `tools/ask-qemu` shows. With the file name in quotes it works.

### What I learned
- The firmware's map ends at `1ef60000`, and that is exactly the 126,816 frames that the nucleus counts.

### What was tricky to build
- N/A

### What warrants a second pair of eyes
- The table "Entry format": the bits of both processors side by side.

### What should be done in the future
- A list of terms with explanations under the pointer is proposed and not decided.

### Code review instructions
- Open the document in the reader with each position of the switch.

### Technical details
- N/A

## Step 9: Tracker, folding, cards and links to the manuals

Smaller things that were asked for while reading: see what Claude is doing, fold sections, change a waiting comment, and get from a register's name to the manual.

### Prompt Context
**User prompts (verbatim):** "also, add a little widget bottom right when you are working, that shows your current task(s), queued messages (short), concise, just as a little tracker widget", "have it collapse to a little circle icon thingie after a few seconds, icon could maybe show status, to avoid taking too much space. hover unfolds it", "little bit of margin here between + and | on the side (adding comments)", "do the register list as well"; comments: "allow folding entire markdown sections too.", "it would be cool to link register names and in general technical datasheet stuff like that to the actual documentation", "add a date + commit + metadata (which model, which worktree, which session id) for when these reports are written, link to tagged code maybe as well. backfill as much as you can (prob use git)"
**Assistant interpretation:** One small ability after the other, each tested and committed.
**Inferred user intent:** Stay in the text while reading, and see that comments arrive.
**Commit (code):** 5373189, 23f18ec (12:28), 88b1e08, 775843a, 5b4e574 (12:34), 6620958 (12:37), e4ecb75, 4d8abcf

### What I did
- `comments.py doing NOW NEXT ...` writes a small file, and the page shows it with the waiting comments. After 5 seconds it is a circle.
- A heading folds its section. A link into it opens it.
- The card of a name appears in source, too, when the pointer rests on it.
- `reader/manuals.js`: 57 registers and instructions, each with its place in the manual and a sentence. They are found in texts, in assembly and in the strings of `__asm__`.
- Each report begins with time, commit, model, worktree and session.

### Why
- The section's paragraphs are not moved into another element when it is folded, only hidden. So comments, links and the place on the screen do not notice.

### What worked
- Intel's pages were found by searching our copy of the PDF for the headings. For Arm's pages, a right address answers 200 and a wrong one 404. A made-up name served as the control.

### What didn't work
- The first test for the card failed: `locator('#card:visible') ... Timeout 8000ms`. Scrolling closes a card, and the test's own scrolling came after the pointer.
- The menu showed "0" beside labs without comments: `0 && ...` in JavaScript is `0`, and that was printed.
- Two answers for Arm's registers were 404 because a word in the address had a small letter.

### What I learned
- Arm's site is made by JavaScript. A program sees only that a page exists, not what it says.

### What was tricky to build
- Where a word is a register and where it is an ordinary word: short names count only in capital letters, instructions only at the beginning of a piece of code.

### What warrants a second pair of eyes
- The 57 sentences in `manuals.js`. Each was written from knowledge of the subject, and the place in the manual was checked, not every word.

### What should be done in the future
- N/A

### Code review instructions
- `refs()` and `inAsm()` in `text.js`, `sections()` in `views.js`.

### Technical details
- `SHORT=1 tools/careful.sh reader/check.sh`: 190 checks in the browser.
