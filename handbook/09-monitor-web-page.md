# Lab 9: Monitor web page

Since lab 8 you can ask the monitor everything, one question at a time. Now it
gets a page that asks by itself and shows the answers together: what the nucleus
does, its log, where each processor stands.

In this lab, you will learn:

- how to build files into a kernel and serve them, without another server
- how the page gets the access key, and how it does not become visible to others
- how to show a log safely that may contain anything
- how to show the names of functions and variables for addresses
- how to stop, start and configure the nucleus from the page

## Expected output

```text
$ KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on trial=hang &
$ tools/glim open
```

Your browser opens. Press "Freeze", write `the_log` into the field under
"Memory" and press "Show":

![The nucleus hangs. The page says in which function, and shows the memory of its log.](pictures/09-held.png)

Then write `trial=null` under "Settings for the next start", and press "Start
again". The machine does not restart, and at once the page says "The nucleus
crashed in `trial_null`".

## Background

### Files served by the monitor

The first answer is `page.html`. The browser reads it, finds three more names in
it, and asks for these:

```text
GET /
GET /colors.css
GET /page.css
GET /page.js
GET /state
GET /log?from=0
```

The first four are files that are the same for everybody. The last two come from
the program in `page.js`, which now runs in the browser. From then on it repeats
them. The monitor never sends anything on its own: lab 8 has decided that it
only answers.

Is it wasteful to ask again and again? The page waits 400 ms after each round,
and a round is two requests. That is 4.8 requests per second, and each takes
about 4 milliseconds in the simulator. `from=N` keeps the answers small: the
header `Glimmung-Next` says how far the log goes, and the next question begins
there.

### Passing the access key

All requests but the first four need the key. A person should not have to copy
32 digits, so `tools/glim open` puts them into the address:

```text
http://127.0.0.1:46371/#key=…
```

The part behind `#` is called the *fragment*. A browser uses it itself and does
not send it ([RFC 9110, section
7.1](https://www.rfc-editor.org/rfc/rfc9110.html#section-7.1)). You can see this
in the list above: the first request says only `/`. The program in the page
reads the key, stores it in the browser, and removes it from the address. So it
is in no log of a server, and not in the address that you may copy for somebody.

### Untrusted log text

The log comes from a kernel that we are changing all the time. Suppose it prints
this line, by mistake or because it has read it from a card:

```text
nucleus: <img src=nothing onerror="…a program…">
```

A page that puts this text into itself as HTML makes an image out of it. The
image cannot be loaded, and the browser runs the program. This program could now
do everything that the page can do, also `POST /reset`.

There are two barriers:

1. `page.js` never makes HTML from what the machine says. It creates elements
   and gives them *text*
   ([`textContent`](https://dom.spec.whatwg.org/#dom-node-textcontent)). Text
   with a `<` in it stays text.
2. The answer has a header that tells the browser what this page may do at all,
   a *Content-Security-Policy*:

```text
default-src 'none'; script-src 'self'; style-src 'self'; connect-src 'self'; …
```

`'none'` forbids everything, and each following part allows something again.
[`script-src 'self'`](https://www.w3.org/TR/CSP3/#directive-script-src) allows
programs that come as a file from the monitor, and no program that is written
into the page.
[`connect-src 'self'`](https://www.w3.org/TR/CSP3/#directive-connect-src) allows
questions to the monitor only, so the key cannot be sent to another computer.

The first barrier is enough. The second one is there for the day when somebody
changes `page.js` and forgets the first.

### Addresses and build IDs

The log can contain lines of several nuclei, one after the other. The address
`ffffffff800032c6` in an old line may be in another function today. So a line
`build e959cb110d9bc5e6` begins a new part of the log, and the page remembers
for each address in which part it was. If you click on one from another build,
it says so, instead of giving you a wrong name.

## Implementation

`page.html` and the two files with the looks are given. You write
`monitor/page/page.S` and `page.js`, four routes in `monitor/routes.c`, and a
correction in `boot/symbols.c`. `tests/run.sh page` goes through the finished
page in a browser without a window. It finds the parts of the page by the `id`s
in `page.html`, and it compares the sentences that are quoted here.

### Step 1: Embed files in the kernel

A kernel has no files that it could open. The assembler can put the bytes of a
file between two labels, in the section for constant data:

```asm
	.section .rodata
	.globl	page_html, page_html_end
page_html:      .incbin "monitor/page/page.html"
page_html_end:
```

For C, these are two arrays of unknown length:

```c
extern const u8 page_html[], page_html_end[];
```

Their addresses say where the file begins and where it ends. A route sets `body`
to the first and `bytes` to the difference. Nothing is copied, because lab 8
lets an answer point to something that exists already. `kind` says what the
browser should take the file for: `text/html`, `text/css` or `text/javascript`,
each with `; charset=utf-8`. The policy from above goes into `more`. All four
routes are open without the key: `/`, `/page.css`, `/page.js` and `/colors.css`.

Try it: `curl -i http://…/` shows the head and the file.

### Step 2: Status line

What does somebody want to know who opens the page? Not fifteen numbers in a
table, but whether the nucleus runs, and if not, where it stands. Everything is
in the answer to `GET /state`. This one is from a nucleus that is held, with
some line breaks added:

```text
{"monitor": {"build": "3b434a033bca382b", "processor": 0},
 "boot": 1, "milliseconds": 1269,
 "nucleus": {"build": "e959cb110d9bc5e6", "start": 1, "state": "held",
   "processors": [
     {"number": 1, "state": "held",
      "at": {"address": "ffffffff80003410", "name": "trial_hang + 16"},
      "called_from": [{"address": "ffffffff800031d4", "name": …}, …]},
     {"number": 2, "state": "not started"}],
   "crash": null}}
```

After a crash `state` is `crashed`. Then `crash` has a `report`, the text from
lab 3, and `at` and `called_from` for the place. `nucleus` is `null` if none has
been started.

Write the loop first: read the key from `location.hash`, ask with the header
`Glimmung-Key`, wait 400 ms, ask again. Then make one of these sentences out of
the answer and put it into the heading `now`:

- The nucleus is running
- The nucleus is held in `trial_hang`
- The nucleus crashed in `trial_null`
- The monitor does not answer

The last one is easily forgotten. Without it the page shows "is running" forever
while the machine is switched off. One lost answer is nothing unusual, so say it
only after 1.5 seconds, and go on asking. If the answer is 403, the key is
wrong: throw it away and show the form `unlock`.

### Step 3: Log

Ask for `/log?from=N`, begin with 0, and take the next N from the header
`Glimmung-Next`. Cut the text into lines and append them. Three things need
care:

- An answer can end in the middle of a line. Keep that piece and put it in front
  of the next answer.
- If somebody has scrolled up to read something, a new line must not take it
  away from them. Scroll only if they were at the end.
- After a restart of the machine the log begins again, and so must you. `boot`
  in the state tells you.

### Step 4: Symbols and memory

For the field under "Memory" the page asks three times:
`/symbols?name=the_log` for the address, `/symbols?at=…` for the name, and
`/memory?at=…&n=256` for the bytes. The first two answer with an address and a
name as in the state. If there is no such name, the address is `0`. In our first
version the second answer was this:

```text
ffffffff80010790  build_id_note + 48308
```

The address is the right one, the name is wrong. `symbol_at()` from lab 6 looks
for the last symbol that begins before the address. It only looked at functions,
and at labels from assembly code, because `start` is such a label. A function
knows its size, so an address behind its end is not taken for a part of it. A
label has no size. `build_id_note` is a label at the beginning of the data, and
everything behind it got its name.

Change `symbol_at()` so that variables count, too. They have a size as well. A
label may give its name only to addresses in its own section, and only if this
section contains code. `struct section` in `boot/elf.h` has what you need for
this. Nobody had noticed the mistake, because until now we had asked only for
the names of functions.

### Step 5: Commands

A button sends the same request as `tools/glim`:

| Button | Request |
|---|---|
| Freeze, Continue | `POST /freeze`, `POST /continue` |
| Start again | `POST /nucleus?set=trial%3Dnull`, with no body |
| Send a nucleus | the same, and the file is the body |
| Restart machine | `POST /reset` |

What is under "Settings for the next start" goes into `set`, encoded with
`encodeURIComponent`. The answer is the new state, or 409 and a reason that the
page shows. While an answer is on its way, the buttons do nothing. "Restart
machine" ends everything that you are looking at, so it asks once more, in the
same place, and forgets it after 4 seconds.

## Experiments

**1. Watch memory change.** Start with `trial=hang`, look at `the_log`, and
switch on "Keep looking". Press "Start again". What gets marked, and why so
much?

**2. Try to break in.** Open the browser's console on the monitor's page and
enter:

```js
const s = document.createElement('script');
s.textContent = 'window.broken = 1';
document.body.append(s);
window.broken;
```

Then try `fetch('http://127.0.0.1:8767/')`. Which part of the header is
responsible for each answer?

**3. Pull the plug.** Stop the simulator while the page is open, wait, and start
it again with the same `PORT`. What does the page say, and does it find the new
machine?

**4. Something of your own.** Let the page show how many frames of memory are
free. Where does the number come from, and which file do you have to change?

## Questions

1. Why is `GET /page.js` allowed without the key?
2. `glim open` first sends `GET /` itself and only then starts the browser. What
   would happen without that?
3. The page stops asking when its tab is in the background. Which line does
   this, and why is it useful?
4. Two people open the page at the same time, and one of them freezes the
   nucleus. What does the other one see?

## Sources

- `tests/run.sh page` starts a machine and goes through the page in a browser
  without a window: 23 checks, among them a wrong key, an unknown name, a crash
  and a file that is no nucleus. `PICTURES=FOLDER` keeps pictures.
- The list of requests, 4.8 requests per second and the answers of experiment 2
  are from a run in Chromium on 28 December 2026.
- **Not found by any check:** the first version repeated the crash report in a
  box of its own, and changed its colours so slowly that a dark page had a light
  head for a moment. We saw both only in the pictures.
- **Not yet known:** how the page behaves with the laptop, over a real cable.

## Answers

**Experiment 1.** In our run these: the first byte, because the log begins with
its length, and this one is 2 longer. The number behind "start". And everything
from the time on: "43 ms" had become "2251 ms", so all text behind it moved by
two places. The page compares bytes, not words.

**Experiment 2.** `undefined`. The console says that the policy `script-src
'self'` does not allow the program. The `fetch` fails because of `connect-src
'self'`.

**Experiment 3.** After about 1.5 seconds: "The monitor does not answer". One
lost answer is not reported, because that is nothing unusual. When the machine
is back, the page goes on by itself, throws the old log away and begins again at
0. It knows the new machine by its boot number. Our first version looked at how
long the machine had been on, and expected less than before. In this experiment
the old machine had been on for 3.6 seconds, and the new one for 3.7 when the
page reached it. The new log was put below the old one.

**Experiment 4.** The number is in a line of the log, and in the nucleus's
memory. The page could ask for the variable with `/memory`. Then it has to know
how the nucleus stores it. Or `/state` gets a new field, and the monitor has to
know it. The first way changes only `page.js`.

1. The browser asks for it because `page.html` names it, and it does not add our
   header there. The file says nothing about the machine, and everybody can read
   it in the source.
2. The browser could ask before the network is there. Its first message gets
   lost, and the simulator repeats it only after 6 seconds (lab 8). Until then
   you look at an empty window.
3. `if (key && !document.hidden)` at the end of `page.js`. Nobody sees the
   answers, and the monitor has other things to do.
4. About half a second later the same sentence, "is held in", because their page
   asks for the state as well. Only the message "Frozen." is missing.
