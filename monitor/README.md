# The monitor

A second, small kernel for development. It runs beside the nucleus, on a
processor of its own, in memory of its own, with a network adapter of its own. So
it still answers when the nucleus hangs or has crashed: it says where the nucleus
stands, shows its memory, and puts a new one into its place without a restart of
the machine. The finished system leaves it out.

![Its page in the browser, while it holds a nucleus that hangs.](../handbook/pictures/09-held.png)

```sh
tools/build.sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on trial=hang &
tools/glim open                 # the page
tools/glim freeze               # the same in the terminal
```

## On AArch64

```sh
python3 tools/aarch64/build.py
UEFI=1 KEEP=1 WAIT=600 PROCESSORS=3 RUN=arm tools/aarch64/qemu.sh monitor=on trial=hang &
export NUCLEUS=out/arm64/card/nucleus.elf CARD=out/arm64/card
RUN=arm tools/glim freeze
```

It is the same monitor. One thing is different, and it matters. On x86-64 a message (INIT)
stops another processor, whatever it does. AArch64 has no such message: a processor can only
switch itself off. So the monitor asks for it, with a signal that arrives even if the nucleus
has switched its interrupts off, and the firmware says whether the processor is off. If it
hears nothing at all, the monitor says "does not let go", and only `tools/glim reset` helps.

`observer/` is another, small monitor, from [Arm lab 5](../handbook/aarch64/05-two-kernels.md).
It only reads, and answers over the serial port.

## How it works

With `monitor=on` in the settings, the loader starts the monitor instead of the
nucleus. The monitor takes the first processor and 256 MiB, writes a boot record
for the nucleus in which both are missing, and starts it on the second processor.
The nucleus cannot tell the difference.

After that there is one loop, at the end of [`main.c`](main.c). It has no threads
and uses no interrupts:

```c
for (;;) {
    routes_watch_nucleus(); /* pass on its log, notice a crash */
    history_look();         /* copy its new events into the database */
    save_look(usb_starts);  /* once a second, save them on the card */
    keep_network();         /* start the adapter, again if it was lost */
    if (usb) usb_look();    /* what has the USB controller done? */
    net_look();             /* which frames have arrived? */
    tcp_look();             /* what has to be sent, or sent again? */
    routes_look();          /* restart the machine, if somebody asked */
    relax();
}
```

| File | What it does |
|---|---|
| `main.c` | the start, and the loop |
| `nucleus.c` | start, replace, hold and continue the nucleus |
| `others.h` | what the monitor does to other processors, in `x86_64/others.c` and `aarch64/others.c` |
| `look.c` | read the nucleus's memory by following its page tables |
| `routes.c` | what can be asked, and the answers |
| `pci.c` | find the USB controller |
| `usb/xhci.c`, `device.c`, `ethernet.c` | the controller, the devices at it, the network adapter |
| `net/net.c`, `tcp.c`, `http.c` | from an Ethernet frame to a request |
| `usb/storage.c` | the card reader |
| `history/` | what every run did, in SQLite. See below |
| `page/` | the page for the browser. It lies inside of `monitor.elf` |

## What can be asked

[`tools/glim`](../tools/glim) and the page use these. Every request needs the
header `Glimmung-Key` with the key from `out/key`, except for the page itself.

| Request | Answer |
|---|---|
| `GET /` | the page. Also `/page.css`, `/page.js`, `/colors.css` |
| `GET /state` | what runs, and where each processor stands |
| `GET /log?from=N` | the log of both kernels from byte N on. The header `Glimmung-Next` has the next N |
| `GET /memory?at=ADDRESS&n=BYTES` | the nucleus's memory |
| `GET /symbols?at=ADDRESS` or `?name=NAME` | the name of an address, or the address of a name |
| `POST /freeze`, `POST /continue` | hold the nucleus, let it go on |
| `GET /nucleus` | the file of the nucleus that runs |
| `POST /nucleus?set=LINES` | start the nucleus in the body, or the same one again if there is none |
| `POST /reset` | restart the machine |
| `POST /sql` | the rows for the question in the body. Only questions, and for two seconds at most |
| `GET /history.db` | the database as a file |

## The history

The nucleus writes what it does into a ring of 4096 events
([`lib/kernel/events.h`](../lib/kernel/events.h)). The monitor copies them into an
SQLite database in its own memory. There they stay when the nucleus hangs,
crashes or is replaced.

```sh
tools/glim differences          # what did this run do otherwise than the last?
tools/glim sql "select run, why, settings, lost from runs"
tools/glim sql "select use, count(*) from frames group by use"
tools/glim history all.db       # and then: sqlite3 all.db
```

| Table | A row is |
|---|---|
| `runs` | a run of the nucleus: build, settings, begin and end, why it ended, the report of its crash, and how many events were lost |
| `events` | an event: `run`, `seq`, `ns` since the machine's start, `cpu`, `event`, `a`, `b` |
| `places` | where a processor stood when the nucleus was held or crashed. `depth` 0 is the place, 1 its caller |
| `processors`, `frames` | the processors and the pages of memory at this moment. They are not stored, but read from the nucleus while you ask |
| `differences` | the events in which the last two runs differ |

`symbol(a)` gives the name for an address in the nucleus that runs now.

With a card from `tools/make-card` in the reader, new rows are saved about once a
second, and at once when the nucleus is held, crashes or is replaced. After a
restart, the same tables show the runs on the card as well.
`tools/read-card` takes the database from the card on another computer.

| File | What it does |
|---|---|
| `history/ring.c` | take events out of the ring while somebody writes into it |
| `history/history.c` | the tables, and how rows get into them |
| `history/sql.c` | questions from outside, and what they may do |
| `history/live.c` | `processors`, `frames`, `symbol()` |
| `history/guard.c`, and `guard.S` for each processor | come back if SQLite fails |
| `history/save.c` | copy new rows to the card, and find those from before |
| `history/card.c` | our part of the card |
| `history/system.c` | what SQLite wants from an operating system |

The files of SQLite and the checks of a card are in `lib/store/` and `lib/usb/`,
because the program `store` uses them as well.

- **If SQLite fails**, the history begins again and the monitor goes on. Try it
  with `select fail()`.
- **The oldest events go first** when there is little room. Rows in `runs` stay.
- **The nucleus never waits.** It can write faster than the monitor reads. What
  was overwritten is counted in `runs.lost`.

## Rules

- **Nothing depends on it.** The nucleus does not know that it exists.
- **It believes nothing.** The nucleus may be broken, and its page tables too.
  The monitor reads them as data and never loads them.
- **It only answers.** So it needs no router, no name service and no table of
  neighbours.
- **It has one answer to everything that goes wrong at the USB**: from the
  beginning.

## What is missing, and what it cannot do

- It has run in the simulator only, not on the laptop.
- While a question runs or the card is busy, the monitor does nothing else. A
  question ends after two seconds.
- The key is not encrypted. Use it on a cable between two computers, and on no
  other network.
- Before `freeze` it looks whether the nucleus's tables for traps are whole, and
  refuses if they are not: the interrupt would restart the machine. It cannot see
  whether the processor still uses these tables. `tools/glim start` works in
  every case.
- It finds the nucleus's log, events, crash record and stop word by their names,
  such as `the_log` and `the_events`, and takes their layout from
  [`lib/kernel/`](../lib/README.md). Both kernels carry a number that was computed
  from these headers, and a nucleus with another number is refused. After a
  change there, restart the machine.

## Read on

- Labs [5](../handbook/05-two-kernels.md) to
  [9](../handbook/09-watch-in-the-browser.md) build it.
- [A second kernel that answers over the network](../reports/03-a-second-kernel-that-answers-over-the-network.md)
  and [Holding, reading and replacing a running kernel](../reports/04-holding-reading-and-replacing-a-running-kernel.md)
  tell how it came about.
