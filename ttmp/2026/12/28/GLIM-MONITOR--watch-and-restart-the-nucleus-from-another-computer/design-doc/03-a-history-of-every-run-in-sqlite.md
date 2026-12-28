---
Title: A history of every run, in SQLite
Ticket: GLIM-MONITOR
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://monitor/main.c
      Note: The loop into which recording and saving go
    - Path: repo://monitor/nucleus.c
      Note: Holding and replacing; the check before the interrupt goes here
    - Path: repo://monitor/look.c
      Note: Every read of the nucleus's memory
    - Path: repo://monitor/routes.c
      Note: The table of requests that gets /sql and /history.db
    - Path: repo://monitor/usb/device.c
      Note: Finding devices; the card reader needs a second kind
    - Path: repo://tools/make-card
      Note: Prepares the partition that the monitor writes to
ExternalSources:
    - https://sqlite.org/c3ref/deserialize.html
    - https://sqlite.org/vtab.html
    - https://sqlite.org/wal.html
Summary: Guide for steps 5 and 6 of the monitor. The nucleus records events in a ring, the monitor copies them into SQLite in its own memory, answers SQL over HTTP, and saves the rows to a partition of the memory card.
LastUpdated: 2026-12-28T15:00:00-05:00
WhatFor: Understand and build the monitor's history, in QEMU, without knowing the project before.
WhenToUse: Read before working in monitor/history/, lib/kernel/events.c or monitor/usb/storage.c.
---

# A history of every run, in SQLite

A guide for steps 5 and 6 of the monitor. It assumes that you know C and have
seen SQL. It explains everything else that you need from this project.

It was written before the code. Everything in it runs in QEMU now. Section 15
says where the code went another way.

## 1. What will work at the end?

You change a line in the kernel, start it again, and it behaves differently.
What exactly did it do differently? Today you have two texts, the logs of both
runs, and compare them with your eyes. At the end of this work you ask:

```text
$ tools/glim sql "select * from differences limit 3"
seq  event  a          b      event_before  a_before  b_before
104  end    0          0      give          14798848  25941
```

Read the row like this. The last two runs did the same things up to event 103.
Then this run came to its end, while the run before it gave back a page of
memory. So this run has kept a page. (The numbers are made up. Section 12 says
how to get real ones.)

There are three more things that work at the end:

- The history survives whatever happens to the kernel under test. It hangs,
  crashes or is replaced, and its events are still there.
- With a memory card, the history also survives a loss of power. The next
  morning you can ask about yesterday's runs.
- You can take the whole database to your computer and open it with any SQLite.

All of it runs in QEMU, a program that simulates a computer. The laptop is busy.
Section 13 lists what only the laptop can show.

## 2. The system, as far as you need it

### Two kernels in one machine

Glimmung OS is an operating system for one laptop. Its kernel is called the
**nucleus**. While we develop it, a second and much smaller kernel runs in the
same machine, the **monitor**. It is a tool for the developer, and the finished
system leaves it out.

The two kernels share the machine by dividing it. Neither runs inside of the
other. A third program, the **loader**, runs once at the start and divides it.

```text
 +----------------------- one computer ------------------------+
 |  processor 0               processors 1, 2, ...             |
 |  +------------------+      +-----------------------------+  |
 |  | monitor          |      | nucleus                     |  |
 |  | 256 MiB          | reads| all other memory            |  |
 |  | the USB          |----->| all other devices           |  |
 |  | controller       | stops|                             |  |
 |  +--------+---------+ and  +-----------------------------+  |
 |           |          replaces                               |
 +-----------|-------------------------------------------------+
             | USB: network adapter, card reader
             v
     the developer's computer: tools/glim, or a browser
```

The monitor can read all memory. The nucleus has no page table entry for the
monitor's memory, so an ordinary wrong pointer in it does no harm there. This is
the reason why the history belongs into the monitor. Whatever breaks the nucleus
leaves the history alone.

### One loop, and nothing beside it

The monitor has no threads and uses no interrupts. It has one loop, at the end of
`monitor/main.c`:

```c
for (;;) {
    watch_nucleus();        /* pass on its log, notice a crash */
    keep_network();         /* start the adapter, again if it was lost */
    if (usb) usb_look();    /* what has the USB controller done? */
    net_look();             /* which frames have arrived? */
    tcp_look();             /* what has to be sent, or sent again? */
    routes_look();          /* restart the machine, if somebody asked */
    relax();
}
```

Each function does a small piece of work and returns. A request from the network
is answered inside of `net_look()`: it finds a frame, gives it to TCP, TCP gives
bytes to HTTP, and when the request is complete, `route()` calls the function
that answers.

This gives us a rule for free: while an answer is being computed, nothing else
happens in the monitor. It also gives us an obligation. A function that takes
three seconds makes the monitor deaf for three seconds.

### Reading memory that belongs to somebody else

A kernel uses *virtual* addresses. The processor translates them with *page
tables*, which are data in memory. The nucleus has its own tables, so its
address `ffffffff80015000` means nothing to the monitor.

`look()` in `monitor/look.c` translates such an address the way the processor
would. It reads the nucleus's page tables as data, step by step, and checks each
step. If a table is damaged, `look()` returns fewer bytes than were wanted. The
monitor never faults because of what it finds there.

```c
/* how many bytes could be read, from the first on */
u64 look(u64 tables, u64 address, void *to, u64 bytes);
```

How does the monitor know at which address to look? The nucleus's file contains
a list of the names of all its functions and variables, the *symbols*.
`symbol_address(&image, "the_log")` in `boot/symbols.c` looks one up.

### What the monitor keeps today

It keeps the text of the log, the newest 64 KiB. After a crash it also keeps the
registers. When a new nucleus takes the place of the old one, the numbers of the
old one exist only as text between other text.

## 3. First a repair: an interrupt that must not be sent

This part has little to do with SQL. It comes first because a history of runs is
of no use if a look at a run restarts the machine.

### The mistake

To hold the nucleus, the monitor sends its processors a *non-maskable interrupt*
(NMI). It arrives even if the processor has switched interrupts off. The
processor then looks into the **interrupt descriptor table** (IDT), a table of
256 entries in the nucleus's memory, and calls the function in entry 2.

Now suppose that the nucleus has overwritten this table with zeros. Entry 2 leads
nowhere. That is a fault, for which there is an entry as well, 13. It is empty,
too. For a fault during a fault there is entry 8, also empty. At this point an
x86 processor gives up and resets the machine. The monitor is lost together with
the nucleus that it should examine. We found this while writing the report
`reports/04-holding-reading-and-replacing-a-running-kernel.md`.

### The repair

The monitor can read the nucleus's memory. So it looks at everything that the
processor will need, before it sends the interrupt.

| The processor reads | The monitor checks |
|---|---|
| entry 2 of the IDT | it is present, and leads to our function `trap_entries + 32` |
| the code segment that the entry names, in the GDT | it is the one that we wrote |
| the stack for NMIs, whose address is in the TSS | it is our stack, and it is mapped |
| the first instruction of the function | it is mapped |

GDT (*global descriptor table*) and TSS (*task state segment*) are two more
tables that the processor reads at an interrupt. `arch/x86_64/traps.c` explains
and fills all three.

```text
 nucleus_freeze:
     for each of these tables
         read it with look(), by its name in the symbols
         if it is not as traps_start() has left it
             return "its table of traps is damaged, ..."     nothing was sent
     the_stop.wanted = 1
     send the NMI to each processor that runs
```

A refusal is an answer: the developer learns that the table is damaged, and can
still replace the nucleus. The replacement uses another message, INIT, for which
the processor needs no table.

**What this cannot see.** The processor has two registers that say where the
tables are. Only the processor itself can read them. If the nucleus loads a wrong
address there, the monitor sees good tables that nobody uses. There is also a
moment between the check and the interrupt. Both cases are rare, and for both the
crash record of milestone 1 does not help either. We accept them and say so here.

`trial=deaf` is a new way for the nucleus to fail on purpose: it erases the IDT
and waits forever.

## 4. Where do events come from?

A database can only answer questions about what somebody wrote down. Today the
nucleus writes lines of text. Text is good for people, and it is slow and hard to
compare. So the nucleus gets a second record, of **events**. An event is a small
structure of fixed size:

```c
/* lib/kernel/events.h */
struct event {
    u64 number; /* 1 for the first event of a run. Written last */
    u64 ticks;  /* the processor's clock */
    u64 a, b;   /* what they mean depends on the kind */
    u16 kind, processor;
    u32 unused;
};

void event(enum event_kind kind, u64 a, u64 b);
```

These kinds exist at first, because these things happen in today's nucleus:

| Kind | When | a | b |
|---|---|---|---|
| `start` | the kernel runs | processors | |
| `frames` | it has counted its memory | free pages | all pages |
| `take`, `give` | a page of memory is taken or given back | its address | pages that are free now |
| `trial` | a trial begins | address of its function | |
| `trap` | an instruction has failed | where it is | the address that it wanted |
| `end` | the kernel has nothing more to do | | |

Milestone 3 adds threads and messages. It also adds columns for them. We do not
prepare such columns now, because nobody could say yet whether they are right.

### A ring

The nucleus may produce events for days, and it has no database. It writes them
into an array of 4096 places. After the last place it goes on with the first
one, and overwrites what was there. This is called a **ring**. The monitor reads
the events out of it, and has to be quick enough.

```text
   the_events.begun = 4099            events that were begun, ever

   place    0      1      2      3      4            4095
          +------+------+------+------+------+ ... +------+
   number | 4097 | 4098 |    3 |    4 |    5 |     | 4096 |
          +------+------+------+------+------+ ... +------+
                           ^      ^
                           |      the oldest that is still there
                           event 4099 is being written here:
                           it still has its old number
```

The writer and the reader are on different processors, and neither waits for the
other. A nucleus that waits for the monitor would break the rule that nothing
depends on it. So how does the reader know that an event is complete, and not
half old and half new?

```text
 writer                                   reader
 n = the_events.begun++   (one step)      copy some events
 e = &ring[n % 4096]                      then read the_events.begun
 write ticks, a, b, kind                  event n is good if
 write number = n + 1     (last)            its number is n + 1, and
                                            begun <= n + 4096
```

*(This was not enough. Section 15 says why, and what the code does instead.)*

The two conditions catch two mistakes. If the number does not fit, the writer has
not finished. If `begun` has gone 4096 beyond, somebody may have started to
overwrite this place while we copied it, and what we copied may be a mixture. It
counts as lost.

Counting up `begun` has to be one step (`__atomic_fetch_add`), because several
processors of the nucleus will write at the same time. It also makes `event()`
usable inside of an interrupt that arrives in the middle of another `event()`.

**Lost events are counted, not hidden.** The numbers have no holes when they are
given out. So a hole in the numbers that we have says how many are missing. The
row of the run shows the sum.

### Which processor, and what time?

The instruction RDTSCP returns the clock and a number that the kernel has stored
in the processor before. We store the processor's own number there. The other way
to find it, the instruction CPUID, takes far longer in a simulator, because the
simulator has to answer it. We want to record each page of memory that is taken,
so the price of one event matters. We will measure it.

### Both kernels have to agree on the structures

The monitor copies `struct event` out of the memory of another program. Both were
compiled from the same header, so the fields are at the same places. But the
whole purpose of the monitor is to receive a *new* nucleus. Suppose that you add
a field to `struct event`, build everything and send only the nucleus. The
monitor in the machine still has the old structure. It would fill the history
with wrong numbers, and nothing would look wrong.

So each kernel carries a number that is computed from these headers:

```text
 tools/build.sh
     text  = all shared headers, after the preprocessor (without comments)
     hash  = the first 16 digits of sha1(text)
     compile lib/kernel/layout.c with -DLAYOUT=0x<hash>

 monitor, before it starts a nucleus
     if the_layout in its file differs from my own
         refuse: "... restart the machine with both"
```

This also protects `the_log`, `the_crash` and `the_stop`, which the monitor has
read in the same way since the beginning.

## 5. SQLite inside of a kernel

SQLite is a database in the form of one C file with 260,000 lines. It has no
server and no process of its own. You call functions, and they run on your stack.
That suits us, because we have nothing else.

### What it needs from us

We compiled version 3.55.0 for our kernels to find out. The result has 718 KB of
code. It wants 15 functions from outside, and among them is not one that asks an
operating system for something:

- 13 small ones of the C library: `memcpy`, `memmove`, `memset`, `memcmp`,
  `memchr`, `strlen`, `strcmp`, `strncmp`, `strchr`, `strrchr`, `strspn`,
  `strcspn`, `fabs`.
- `sqlite3_os_init` and `sqlite3_os_end`, in which we say how files, time and
  random numbers work here.

Compile-time options remove the rest. `vendor/sqlite/options.txt` has them, and
devloop, our earlier system, has used the same ones for months.

| Option | Why |
|---|---|
| `SQLITE_OS_OTHER=1` | there is no Unix and no Windows, we bring our own layer |
| `SQLITE_THREADSAFE=0` | the monitor has one thread, so no locks |
| `SQLITE_ZERO_MALLOC`, `SQLITE_ENABLE_MEMSYS5` | there is no `malloc()`. SQLite divides one block of memory that we give it |
| `SQLITE_TEMP_STORE=3` | temporary tables stay in memory, since there are no files |
| `SQLITE_OMIT_LOAD_EXTENSION`, … | parts that nobody would call |

### Numbers with a decimal point

Our kernels are compiled with `-mno-sse`. SSE is the part of the processor that
calculates with decimal fractions. A kernel that never touches its registers does
not have to save them when it is interrupted. SQLite does not compile like that:
`SSE register return with SSE disabled`.

SQLite could be built without fractions. Then `avg()` would give wrong answers,
which is bad for a tool that explains things. So the monitor switches SSE on for
itself, and only SQLite and the files that hand it fractions use it. The monitor
is never interrupted by something that would destroy the registers. The nucleus
stays as it is.

### Where the live database lies

SQLite normally keeps a database in a file, or with the name `:memory:` in many
small pieces of memory. We want something in between: one contiguous part of
memory that looks exactly like a file. `sqlite3_deserialize()` does that. We
give it a buffer and its size, and SQLite uses the buffer as the file.

```c
sqlite3_deserialize(db, "main", buffer, 0 /* bytes now */, room, 0);
```

This has three advantages. The size has a fixed limit, and beyond it SQLite says
`database or disk is full` instead of taking memory from somebody else. No memory
is wasted between the pages. And the download is a copy of the buffer, because
the buffer *is* the file.

We tried it on the workstation before writing this. 1.7 million events fit into
96 MiB. One took 33 bytes, and about a million could be inserted per second.
(They were invented events with short names. Real ones will differ.)

### How the memory is divided

The same trial found a limit. `select event, count(*) from events group by event`
failed with `out of memory`. To form the groups, SQLite sorted 1.2 million rows
in its own working memory, which had 16 MiB. A deletion of 400,000 rows failed
as well, because SQLite keeps the old pages until the deletion is complete.

So the working memory has to be about as large as the database, and we delete in
small pieces. What the monitor has left after its other needs is divided into
three equal parts:

```text
 monitor, 256 MiB
 +--------+----------------+---------------+---------------+---------------+
 | itself | two uploads,   | working       | the live      | a copy for    |
 |        | network, USB   | memory of     | database      | the download  |
 |        | about 40 MiB   | SQLite        |               |               |
 +--------+----------------+---------------+---------------+---------------+
                            about 70 MiB    about 70 MiB    about 70 MiB
```

### If SQLite itself fails

260,000 lines that we did not write now run in the kernel that must not fail. A
fault in the monitor normally ends in a crash record and a restart of the
machine. For the history this is too much. Losing the history is bad. Losing
the monitor is worse.

So every call into SQLite goes through one function:

```c
/* monitor/history/guard.h. Calls work(). 1 if it returned, 0 if one of its
 * instructions has failed. */
int guarded(void (*work)(void));
```

It remembers the stack pointer, and then calls. If a fault happens meanwhile, the
trap handler does not write a crash record. It changes the saved registers so
that the "interrupted" program goes on at the end of `guarded()`, with the old
stack pointer.

```text
 history.c        guard.S              SQLite              trap()
 guarded(f) ----> save registers
                  and stack pointer
                  call f ------------> ...
                                       writes to address 0
                                       ------------------> somebody guards:
                                                           set rip = "failed"
                                                           set rsp = saved one
                  failed: <------------------------------- return
 returns 0 <----- restore registers
```

After that nothing in SQLite's memory can be trusted. We throw away the live
database, and begin a new one. The events that the nucleus still has in its ring
go into the new one. If that fails as well, the history stays off, and the page
and `glim` say so. Everything else in the monitor goes on.

`select fail()` writes to an address that does not exist. It is there for the
test.

## 6. What is stored

```sql
create table runs(
  run integer primary key,
  boot int, start int,      -- which start of the machine, and of the nucleus in it
  build text, settings text, -- what ran, and with which lines of glimmung.cfg
  began text,               -- date and time, UTC
  started int, ended int,   -- nanoseconds since the machine's start
  why text,                 -- 'replaced' or 'crashed'; null: it runs, or the power went
  report text,              -- of the crash
  lost int);                -- events that were overwritten before we saw them

create table events(
  run int, seq int, ns int, cpu int, event text, a int, b int,
  primary key(run, seq)) without rowid;

create table places(        -- where the processors stood, at each freeze or crash
  run int, ns int, processor int,
  depth int,                -- 0: the place itself, 1: its caller, and so on
  address int, name text,
  primary key(run, ns, processor, depth)) without rowid;
```

Some of these decisions need a reason.

- **`without rowid`** stores the rows in the order of the primary key, inside of
  the index. An ordinary table would store the key twice.
- **`event` is a text.** The file is meant to be opened in five years, and `take`
  says more than 3. It costs a few bytes per row.
- **`places.name` is a text as well**, and it is written at the moment of the
  freeze. An address belongs to one build. After the next change of the source,
  `ffffffff80003410` is in another function. Only now does the monitor have the
  symbols that fit.
- **`settings`** is there because the most frequent difference between two runs
  is that somebody asked for something different.

The question of section 1 is a *view*, a query with a name, in the same file:

```sql
create view differences as ...
-- for the last two runs, each seq where event, a or b differ
```

Time and processor are not compared. They always differ.

### Two tables that do not exist

A question such as "how many pages are free at this moment?" is about the
nucleus, not about the history. SQLite can ask C functions for the rows of a
table. This is called a **virtual table**. No row is stored anywhere.

| Table | A row is | Columns |
|---|---|---|
| `processors` | a processor of the nucleus | `number`, `state`, `address`, `name` |
| `frames` | a page of the machine's memory | `address`, `taken`, `use` |

When SQLite asks for the next row of `frames`, our function reads the next bit of
the nucleus's list with `look()`.

```text
 select use, count(*) from frames group by use

 SQLite                       monitor/history/live.c        nucleus
 xOpen, xFilter     ------>   first frame
 xColumn(taken)     ------>   look(the_frames.taken + n/8)  ---> one bit
 xColumn(use)       ------>   the boot record's list
 xNext              ------>   n = n + 1
 xEof               ------>   n == the_frames.count ?
```

If the nucleus runs meanwhile, the first and the last row come from different
moments. The answer therefore says whether the nucleus was held. Freeze it first
when it matters.

Beside the tables there is a function, `symbol(address)`. It gives the name for an
address in the nucleus that runs now. For older runs use `places.name`.

## 7. Asking

```text
POST /sql           the body is one statement
```

```json
{"columns": ["event", "n"],
 "rows": [["take", 100], ["give", 99]],
 "more": false, "held": true, "milliseconds": 3}
```

- **A number that JavaScript cannot represent is sent as a text.** Its numbers
  have 53 bits, and the nucleus's addresses have 64.
- **`more: true`** means that the answer did not fit into the 64 KiB that a
  request has. Use `limit` and `offset`, or take the whole file.
- **A wrong statement** gives status 400 and SQLite's sentence.

Only questions are allowed. SQLite calls a function of ours, the **authorizer**,
for each thing that a statement would do, while it compiles the statement. We
allow four of them: select, read a column, call a function, and recursion.
Everything else is refused before it runs. There is another function that says
whether a statement only reads, `sqlite3_stmt_readonly()`. It is not enough: it
says yes to `BEGIN`, which would leave a transaction open and stop the recording.

A statement may take two seconds. SQLite calls a function of ours after every few
thousand steps, and when it returns 1, the statement ends with `interrupted`.
During these two seconds the monitor is deaf. Design 01 wanted to let the network
go on from inside of that function. We do not, for one reason. A frame could
contain a second request, whose answer needs SQLite, while the first statement
has not finished. Each such case would need a rule. TCP repeats what was not
confirmed, so a pause of two seconds costs two seconds and nothing else.

```text
GET /history.db     the live database as a file
```

The answer must not change while it is sent, but events go on arriving. So the
monitor copies the database into the third part of its memory and sends the copy.
A second download has to wait until the first one has ended.

The route `/trace?from=N` that the roadmap mentions is not built. A question does
the same, and also works when a new run has begun:

```sql
select * from events where (run, seq) > (12, 4711) order by run, seq limit 500
```

## 8. Recording, step by step

```text
 the loop of the monitor, once around
     watch_nucleus()      log, crash
     history_look()
         begin
         up to 1024 events from the ring -> insert into events
         commit
     ...
     history_save()       once a second, section 10
```

One transaction for many events is what makes this cheap. Without events, one
look at the counter `the_events.begun` is all that happens.

The order matters when the nucleus is replaced:

```text
 POST /nucleus
  1  check the file, and its layout number        wrong: the old one goes on
  2  INIT to all processors of the old nucleus    nobody writes any more
  3  copy the rest of the ring and of the log     its memory is still there
  4  close the run: why = 'replaced'
  5  write the new nucleus into the same memory
  6  begin a new run, start the processor
```

If step 3 came before step 2, the nucleus could write more events after our last
look. If it came after step 5, there would be nothing left to read.

When the database is 90 % full, the oldest runs are cut to their last 10,000
events, a few thousand rows in each round of the loop. The end of a run is the
part about which people ask. If that is not enough, the oldest runs lose all
their events. Their rows in `runs` stay.

## 9. A driver for the card reader

From here on it is step 6. The live database disappears when the machine is
reset, which may be just when it is wanted. The laptop has a card reader, and it
is a USB device at the same controller as the network adapter.

### What the monitor already has for USB

`monitor/usb/xhci.c` talks to the controller, and `device.c` finds devices and
opens *endpoints*. An endpoint is one direction of a connection to a device. We
put an order into a ring in memory, the controller carries it out and writes an
event. `ring_order()` and `ring_wait()` are the functions for that.

Until now `device_find()` stopped at the first device that a driver wanted. Now
two drivers want something. So it goes through all devices once and keeps a list,
and each driver looks through the list.

### The protocol: three transfers for each command

USB storage devices speak a protocol called *Bulk-Only Transport*
(`usbmassbulk_10.pdf`, section 5). Each command consists of three transfers.

```text
 monitor                                             card reader
   31 bytes: "USBC", a tag, how many data bytes,
             direction, and the command itself  ---->
   the data, in one direction or the other      <--->
   13 bytes: "USBS", the same tag,              <----
             how many bytes are missing, 0 = good
```

The command inside is from another standard, SCSI, which is older than USB. We
need seven of its commands:

| Command | Code | For |
|---|---|---|
| TEST UNIT READY | `00` | is there a card? |
| REQUEST SENSE | `03` | why did the last command fail? |
| INQUIRY | `12` | is it a disk at all? |
| READ CAPACITY (10) | `25` | how many sectors, and how large are they? |
| READ (10), WRITE (10) | `28`, `2a` | sectors |
| SYNCHRONIZE CACHE (10) | `35` | return only when everything is on the medium |

Here is the first sector of a card being read. All numbers in the envelope have
their lowest byte first, and those in the command have their highest byte first.

```text
 55 53 42 43  01 00 00 00  00 02 00 00  80 00 0a      "USBC", tag 1, 512 bytes, in
 28 00 00 00 00 00 00 00 01 00                        READ, sector 0, 1 sector
```

One rule of the controller matters for large transfers: the memory for one order
must not cross a border of 64 KiB (xHCI 1.2c, section 6.4.1). Our buffer begins
at such a border, and a transfer of 256 KiB becomes four orders.

```c
/* monitor/usb/storage.h */
const char *storage_start(void);            /* 0, or why there is none */
int storage_read(u64 block, u32 n, void *to);        /* blocks of 4096 bytes */
int storage_write(u64 block, u32 n, const void *from);
int storage_flush(void);
```

## 10. From blocks to a database

### Which blocks are ours?

A mistake here would destroy somebody's card. `tools/make-card` prepares a card
with two partitions. The first one starts the machine. The second one is for the
history, and its first block has a mark that repeats the partition's own number
and size. The monitor writes only if all four are true:

1. The partition table and its checksums are right (GPT, UEFI 2.10, section 5.3).
2. Exactly one partition has our type number.
3. It lies inside of the card, and overlaps no other one.
4. Its first block has our mark, with this partition's number and size.

The monitor never writes a mark. A card without one is not ours. And the function
that writes blocks takes their numbers from the beginning of the partition. It
refuses what lies outside, whoever calls it.

### SQLite's files on numbered blocks

SQLite asks for files through a table of functions, its **virtual file system**
(VFS): open, read, write, truncate, sync, size. We have no files on the card,
only blocks. Ours divides the partition in a fixed way:

```text
 block 0        the mark, never written
 blocks 1, 2    the size of the database, two copies, written in turn
 blocks 3 ...   the log, 4096 blocks = 16 MiB
 after that     the database, up to the end of the partition
```

This is a port of devloop's `user/db/vfs.c` (435 lines). Devloop tested it with a
simulated card that lost its power 20,000 times, and lost no confirmed
transaction. We bring that trial along and run it with our version.

What is "the log" here? SQLite writes a change first to a second file, the
*write-ahead log* (WAL), and copies it into the database later. If the power goes
in the middle of a change, the log has an incomplete end, whose checksum does not
fit. SQLite ignores it at the next start, and the database is as it was before the
change.

Why two copies of the size? The number itself is written to the card, and the
power can go in that moment. Then the other copy is still whole.

### Saving once a second

SQLite can have two databases in one connection.

```sql
attach 'card' as kept;

-- once a second, and at each freeze, crash and replacement
begin;
insert or replace into kept.runs select * from main.runs where run >= :newest;
insert into kept.events select * from main.events
  where (run, seq) > (:run, :seq) order by run, seq limit 20000;
insert or ignore into kept.places select * from main.places where run >= :newest;
commit;
```

`:run` and `:seq` are the last event that the card has. We do not remember them.
We ask the card, so they are right after every kind of accident. At a loss of
power the last second is missing.

### One history, although there are two databases

After a start of the machine, the live database is empty, and the card has
yesterday's runs. Two problems follow.

**The numbers of the runs.** The nucleus starts at once, and the card is found a
second later. The first run already has the number 1, and so has a run on the
card. When the card is opened, the monitor therefore adds a number to all runs in
memory, so that they continue where the card ends. This happens once, while there
are only a few of them.

**The names of the tables.** `events` should mean all events. SQLite looks for a
name first among the temporary tables and views. So we create temporary views:

```sql
create temp view events as
  select * from kept.events where run < :first_run_of_this_boot
  union all select * from main.events;
```

The same question works with and without a card. Who wants only one of them writes
`main.events` or `kept.events`.

### Taking it to another computer

`GET /history.db` brings the live database only. The card can have gigabytes, and
an answer has to fit into the monitor's memory. So `tools/read-card` reads the
card in the developer's own reader. It finds the partition by the same four
rules, and writes the database and its log as `history.db` and `history.db-wal`.
Every SQLite puts these two together when it opens them.

## 11. Decisions

**Record events in the nucleus, not log lines.** Turning lines into rows would
need no change in the nucleus. But a line costs microseconds and has to be
understood again afterwards. *Consequence:* the nucleus gets a ring of 160 KiB
that nobody reads in the finished system without a monitor. Milestone 4 reads it
from inside.

**No reentrancy.** Section 7. *Consequence:* a slow question stops the monitor for
up to two seconds, and a slow card for as long as it takes.

**SQL over HTTP, not fixed routes.** The roadmap had `/trace`. Each new question
would need another route. *Consequence:* the names of tables and columns are now an
interface. They may change, but the page and `glim` have to change with them.

**A copy for the download.** Pausing the recording during a download would save a
third of the memory. A slow client could then stop the recording for half a
minute. *Consequence:* the live database has about 70 MiB instead of 105.

**Runs are renumbered once.** The number of the boot, which the firmware counts,
would also tell runs apart. It starts again at 1 when the firmware's memory is
erased, and a card can move to another machine. *Consequence:* a run number that
somebody noted in the first second can change.

## 12. The steps

Each step ends with something that can be tried. The tests are functions in
`tests/run.sh`.

1. **The check before the interrupt.** `monitor/nucleus.c`, `trial=deaf`.
   *Try:* freeze such a nucleus. It is refused, and `glim start` still works.
2. **Events and the layout number.** `lib/kernel/events.c`, `layout.c`, calls in
   the nucleus. *Try:* `tests/run.sh events`: four threads write, one reads, and
   no event is torn.
3. **SQLite in the monitor.** `vendor/sqlite/`, `monitor/history/`. *Try:*
   `glim sql "select * from runs"`.
4. **Live tables and `differences`.** `monitor/history/live.c`, a new
   `trial=leak` that keeps one of 100 pages. *Try:* start twice, once with
   `trial=leak`, and find the page that was kept.
5. **The file and the page.** `/history.db`, a section "History" on the page.
   *Try:* open the file with `sqlite3`.
6. **The guard.** *Try:* `select fail()`, then `glim state`.
7. **The card reader.** `monitor/usb/storage.c`. QEMU gets one USB controller
   with a card reader and the network adapter, as in the laptop.
8. **The database on the card.** `monitor/history/card.c`, `files.c`, saving and
   thinning. *Try:* switch the machine off, start it again, ask about the
   earlier run. `tests/run.sh powercut`.
9. **`tools/read-card`.** *Try:* read the image that step 8 has written.

## 13. What QEMU cannot show

- How fast the laptop's card is, and whether its reader tells the truth about
  SYNCHRONIZE CACHE. Devloop measured 0.07 ms for it, which is suspiciously fast.
- Whether the laptop's firmware starts from a card with a GPT.
- USB 3 links. QEMU's devices are simpler than real ones.
- What happens when the card is pulled out during a write.

They belong to step 7 of design 01, together with everything else on the laptop.

## 14. Where to look

| Question | File |
|---|---|
| What does the monitor do all the time? | `monitor/main.c`, the loop |
| How is the nucleus held and replaced? | `monitor/nucleus.c`, `lib/kernel/stop.h` |
| How does it read foreign memory? | `monitor/look.c` |
| What can be asked? | `monitor/routes.c`, the table `routes[]` |
| How does a request arrive? | `monitor/net/http.c`, `http_take()` |
| How does USB work here? | `monitor/usb/xhci.h`, then `device.c` |
| What is on a card? | `tools/make-card` |
| Which decisions were made before? | designs 01 and 02 of this ticket |

Outside of this repository: [virtual tables](https://sqlite.org/vtab.html),
[deserialize](https://sqlite.org/c3ref/deserialize.html),
[the write-ahead log](https://sqlite.org/wal.html),
[the authorizer](https://sqlite.org/c3ref/set_authorizer.html), and the USB and
SCSI manuals in the earlier project under `reference/usb-storage/`.

## 15. What turned out differently

- **An event carries a seal, not a number.** The plan in section 4 has a gap. A
  writer reserves a place and is then held up, before it has written anything.
  Meanwhile the others go once around the ring, and one of them writes a complete
  event into the same place. Now the first one goes on and writes *its* fields
  over it. The number is right and the content is a mixture. In a simulator this
  is not far-fetched, because the host can take a processor away from us at any
  instruction. The test with four threads found 1,908 mixed events among 12
  million. Now the field holds the number XOR all the other fields. The reader
  computes the number back, and for a mixture it comes out wrong. In two runs with
  12 million events each, none was mixed.
- **`b` of a `trap` is the trap's number**, not the address that it wanted. The
  report of the crash has the address already.
- **Deaf for two seconds** was accepted, and has not been a problem in any test.
- **The stack was the first limit for questions, not the time.** A chain of 49
  `union` used 47 of our 64 KiB. Now 20 are allowed, and expressions may be 60
  deep. If the stack is full all the same, the guard catches that as well.
- **A question blocked the next upload for 40 seconds.** The monitor remembers
  when the last part of an upload has arrived, so that two uploads do not mix. The
  bytes of a question counted, too. The test for the card found it, because it
  was the first one that asks before it sends a nucleus.
- **The nucleus can be much faster than the monitor.** A trial that takes and
  gives back all memory writes about 20 million events a second. The monitor
  stored 5 to 12 % of them. `runs.lost` has the rest, and the last 4096 are always
  there. For the events of real work this rate is not realistic.
- **The card reader begins again with the network adapter**, because both are at
  one controller and our only repair is to start that afresh. The card is opened
  again within a second. If there is a card but no adapter, the monitor looks for
  one only every ten seconds.
- **A card that comes late** is possible: the runs in memory are renumbered then,
  too. With a full memory this takes seconds, in which the monitor is deaf.
- **The monitor grew** from 90,736 to 954,184 bytes. SQLite is nearly all of it.
- **`differences` was right and useless.** Its first version was one `full join`,
  for which SQLite used no index. Two runs with 7,000 events each took 1.8 s, and
  a little more ended at the limit of two seconds. Two left joins take 5 ms, or
  13 ms if a card is there. No test had compared runs of that size.
