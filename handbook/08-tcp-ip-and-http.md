# Lab 8: TCP/IP and HTTP

Lab 7 ended with a question from the network that nobody answered. At the end of
this lab, a program on another computer can ask the monitor what runs, where it
stands and what its memory contains. It can also send a new nucleus, which then
runs a tenth of a second later. From now on this is how we work on the nucleus.

In this lab, you will learn:

- how ARP, IP, TCP and HTTP build on each other
- how to answer an ARP request, and how to compute a checksum
- how TCP numbers its bytes, and what happens when a packet is lost
- how to write a small HTTP server, and how to protect it with a key
- how to send a new nucleus over the network and start it
- how to find the cause when a network connection works, but slowly

## Expected output

```text
$ KEEP=1 WAIT=600 PROCESSORS=2 tools/qemu.sh monitor=on trial=hang &
$ tools/glim freeze
nucleus: build e959cb110d9bc5e6, start 1 of boot 1: held
processor 1 of the nucleus: held
  stands at ffffffff80003410 (trial_hang + 16)  nucleus/trials.c:76
  called from ffffffff800031d4 (trial_start + 276)  nucleus/trials.c:110
  called from ffffffff8000307d (kernel_main + 333)  nucleus/main.c:38
  called from ffffffff80000008 (start + 8)  arch/x86_64/entry.S:8
```

Now change a line in `nucleus/main.c`, and:

```text
$ tools/build.sh && tools/glim start
nucleus: build 48192914ed688f83, start 2 of boot 1: running
```

Building takes 2 seconds, the replacement 0.09. The machine does not restart.

## Background

### Protocol layers

The question "GET /" travels inside of three other messages, each with a head of
its own:

![One frame with a request. Every head answers another question.](pictures/08-one-request.svg)

Each layer solves one problem and does not look into the next one:

- **Ethernet** brings a frame to an adapter on the same cable.
- **IP** brings a message to a computer, over other networks if necessary
  ([RFC 791, section 3.1](https://www.rfc-editor.org/rfc/rfc791.html#section-3.1)).
- **TCP** makes a stream of bytes out of messages that can get lost
  ([RFC 9293](https://www.rfc-editor.org/rfc/rfc9293.html)).
- **HTTP** says what the bytes mean: a question about a path, and an answer
  ([RFC 9112](https://www.rfc-editor.org/rfc/rfc9112.html)).

Numbers in the first three have their highest byte first. Our processor stores
them the other way around. `get16()` and `set32()` in `monitor/net/net.h` do the
conversion, and they work at any address. That is necessary, because behind 14
bytes of Ethernet nothing lies at a multiple of 4.

### No ARP requests, router or DHCP

A normal computer has to find others: it asks for their adapters with ARP, knows
a router, and asks a server for its own address. The monitor needs none of that.
It never speaks first. When it answers, the frame with the question says which
adapter it came from, and the answer goes back there. Its own address is in
`glimmung.cfg`, and 10.0.2.15 if it is not.

This leaves one question from others that we have to answer, the one from lab 7.
`answer_arp()` fills in our adapter's address and sends it back.

### Checksums

The head of IP, and the whole TCP message, carry a sum of 16 bits. A receiver
adds up the same bytes, *including* the sum, and has to get all ones. The rule
is ([RFC 1071](https://www.rfc-editor.org/rfc/rfc1071.html#section-1)): add all
numbers of 16 bits, and add what does not fit into 16 bits again at the bottom.
The sum is the result with all bits turned around.

TCP also adds the two IP addresses, although they are not in its own message. A
message that arrived at the wrong computer is noticed this way.

### TCP sequence numbers

Messages can get lost, arrive twice, or in another order. TCP gives every byte a
number, and the receiver says which number it expects next
([section 3.4](https://www.rfc-editor.org/rfc/rfc9293.html#section-3.4)). Everything else follows from
that. This is a whole connection, recorded in the simulator:

| | Direction | Marks | Number | Expects | Bytes |
|---|---|---|---|---|---|
| 1 | in | SYN | 0 | | 0 |
| 2 | out | SYN, ACK | 0 | 1 | 0 |
| 3 | in | ACK | 1 | 1 | 0 |
| 4 | in | ACK, PSH | 1 | 1 | 78: `GET / HTTP/1.1 …` |
| 5 | out | ACK, PSH, FIN | 1 | 79 | 217: `HTTP/1.1 200 OK …` |
| 6 | in | ACK | 79 | 219 | 0 |
| 7 | in | ACK, FIN | 79 | 219 | 0 |
| 8 | out | ACK | 219 | 80 | 0 |

`Number` belongs to the first byte of the message, `Expects` is about the other
direction. Read line 5: "My bytes begin with number 1. I have everything from
you before 79." 78 bytes have come, and they had the numbers 1 to 78.

Why not 0 to 77? The mark **SYN**, "I begin", counts as a byte. So does **FIN**,
"I have said everything". Both have to be confirmed, and to be sent again when
they are lost. If they have a number, the rules for bytes hold for them, too. In
line 6 the other side expects 219: 217 bytes, one SYN and one FIN.

In reality the numbers do not begin with 0. Here they were 1,088,001 and
406,854,379. Every connection begins somewhere else, so that a late message of
an old connection does not fit into a new one by accident.

### Lost packets

The sender keeps every byte until it is confirmed. If no confirmation comes, it
sends again. But when? We wait 200 ms, and twice as long after each further
loss, at most 3.2 seconds
([section 3.8.1](https://www.rfc-editor.org/rfc/rfc9293.html#section-3.8.1)).

Usually there is a faster way. We have sent 20 messages at once, and the fourth
is lost. The receiver confirms each message that arrives after the gap, but it
can only name the number that is missing, the same one again and again. After
the third repetition we do not wait any longer ([RFC 5681, section
3.2](https://www.rfc-editor.org/rfc/rfc5681.html#section-3.2)). This was
recorded with `lose=7`, which throws away every seventh message:

```mermaid The first of three lost messages out of twenty. Without the repeated confirmations it would take 200 ms.
sequenceDiagram
    participant M as Monitor
    participant W as Workstation
    M->>W: 1460 bytes from 1, from 1461, from 2921
    M--xW: 1460 bytes from 4381: lost
    M->>W: 1460 bytes from 5841, from 7301, ...
    W->>M: I expect 4381
    W->>M: I expect 4381
    W->>M: I expect 4381
    W->>M: I expect 4381
    Note over M: repeated three times: 1.2 ms after sending
    M->>W: 1460 bytes from 4381, and what comes after it
    W->>M: I expect 14601
```

At the end the other side expects 14601, not 5841. It has kept what came after
the first gap, and now waits at the next one. We do not do this ourselves: what
arrives after a gap we throw away, and wait until the other side sends it again.
This saves the memory and the code for putting pieces together.

### Access key

Whoever can send a new nucleus owns the machine. So `tools/build.sh` makes up a
key of 32 digits, once, and writes it into `out/key`. The machine gets it in
`glimmung.cfg`. Each request has to carry it, except for `GET /`, which tells
nothing. Without a key in the file the monitor stays off the network.

Why in a header of our own, `Glimmung-Key`, and not in the address or in a
cookie? Think of a page on the internet that is open in the browser of a
developer. Its program can send requests to `127.0.0.1` or to the laptop,
because the browser is inside of our network. It does not know the key. But a
cookie would be added by the browser itself. For a header that is not one of the
usual ones, the browser first asks the server whether it agrees ([Fetch, "CORS
protocol"](https://fetch.spec.whatwg.org/#http-cors-protocol)). The monitor does
not know that question and refuses.

The key travels unencrypted. Whoever can listen on the cable has it. For a cable
between two computers on a desk this is good enough, and for anything else it is
not.

## Implementation

**Given** by `tools/lab 8 FOLDER`: the headers, the tests, and `tools/glim`,
which asks the questions.

**You write** `net.c`, `tcp.c` and `http.c` in `monitor/net/`, and
`monitor/routes.c`. `monitor/nucleus.c` and `monitor/main.c` change: the orders
from `glimmung.cfg` of lab 6 disappear.

You will want to see the frames. Add this to the line with `filter-buffer` in
`tools/qemu.sh`, and open the file with Wireshark or `tcpdump -r`:

```text
-object filter-dump,id=dump,netdev=net,file=out/frames.pcap
```

### Step 1: ARP replies

`net_look()` takes the frames from the adapter and looks at bytes 12 and 13:
`0806` is ARP, `0800` is IP. Everything else is ignored. `answer_arp()` answers.
In the dump, `curl` now goes one step further: behind your answer there is a
frame with a SYN.

### Step 2: IP and checksum

`take_ip()` trusts nothing. Is it version 4? Is the length that it names not
longer than the frame? Is the sum right? Is it for us, and is it whole? A long
message can be cut into pieces, and we do not accept pieces.

For sending there is a pair of functions. `net_room()` returns the place in one
of the adapter's 64 *sending* buffers where the content of an IP message begins.
You write there and call `net_send()`, which writes the heads in front of it and
gives the buffer to the controller. The next `net_room()` returns another
buffer, or 0 if all 64 are on their way. The buffers for receiving are separate,
so you may answer while you still read the question.

### Step 3: TCP connections

Begin with lines 1 to 3 of the table. `curl` says "Connected" even before that,
because the simulator accepts the connection for us. Trust the dump.

A connection has a state and its positions. `confirmed` is what the other side
has for certain, `next` is what we send next, and in between is what is on its
way. To send again means: set `next` back to `confirmed`. There is no other code
for repeating.

The bytes that are sent are copied into the adapter's buffer. For sending them
again, TCP needs the original, so the answer has to stay in memory until it is
confirmed. `tcp_answer()` gets two pieces, the head and the body, because the
body is often something that exists already, like the file of the nucleus with
28 KB. Everything else that an answer needs belongs to its connection:
`http_start()` takes 68 KiB for each of the 16, and they are used again only
when the connection is over.

A SYN can come twice, because our answer to the first one was lost. Simply begin
the connection again. The other side has never seen our first number, so another
one is just as good.

How much may be on its way? The other side says it in each message, the
**window** ([section 3.8.6](https://www.rfc-editor.org/rfc/rfc9293.html#section-3.8.6)). If it says 0,
its program is not reading. We then ask with a single byte from time to time,
because its message "now there is room" can get lost
([section 3.8.6.1](https://www.rfc-editor.org/rfc/rfc9293.html#section-3.8.6.1)).

### Step 4: HTTP

A request is a line, some headers and an empty line. `Content-Length` says how
many bytes follow. The bytes arrive in pieces of any size, also in the middle of
a word. So `http_take()` collects the head until the empty line is there, and
only then reads it. The body is not collected. Its bytes go directly to the
place that `route_room()` has named, and without such a place the answer is 413.

Answer every request on a new connection, and close it afterwards. Then the end
of an answer is clear, and no connection has to be remembered.

### Step 5: Routes

`routes.c` is a table with a method, a path and a function:

| Request | Answer |
|---|---|
| `GET /` | one line of text, without the key |
| `GET /state` | JSON: the nucleus's build and state, and where each held processor stands |
| `GET /log?from=N` | text |
| `GET /memory?at=HEX&n=N` | bytes, or 404 where nothing is mapped |
| `GET /symbols?at=HEX` or `?name=NAME` | JSON: an address and its name |
| `POST /freeze`, `POST /continue` | like `/state`, afterwards |
| `GET /nucleus` | the file of the nucleus that runs |
| `POST /nucleus?set=LINES` | a new nucleus from the body, or the same again. Like `/state`, or 409 and the reason |
| `POST /reset` | restarts the machine after 100 ms |

Without the key the answer is 403, for another path 404, for another method 405.
`state()` writes JSON. Addresses in it are texts, because the numbers of
JavaScript have only 53 bits.

`GET /log?from=N` returns what was written after the first N bytes, and says in
the header `Glimmung-Next` where to go on. Whoever wants to follow the log asks
again with this number. A log that is written faster than it is read loses its
beginning, but never an order.

### Step 6: Upload a nucleus

The new file arrives while the old nucleus runs, and it may be broken. So there
are two rooms of 16 MiB. One has the file of the nucleus that runs now, the
other one gets the upload. While one upload is under way, a second one gets 413.
An upload that has stopped must not block the room forever, so it is forgotten
after 40 seconds without a byte. This has to be longer than the 30 seconds after
which TCP gives up its connection, or two uploads could write into the same
room. Look at the new file *before* you stop the old nucleus. If it is no
kernel, answer 409, and the old one continues.

Why keep the file of the running one? For `glim again`, which starts the same
nucleus once more, and because its symbols are needed for every address.

### Step 7: Packet loss

`lose=10` in `glimmung.cfg` throws away every tenth message. `send()` and
`tcp_take()` count together, so both directions lose some, repeated messages as
well. `prepare_network()` in `monitor/main.c` reads the number.
Send a nucleus, fetch it again, and compare. Only now do you know that the code
for repeating works. On a good network it never runs.

## Two timing problems

### 500 ms per request

The first version was right and slow. Every request took 502 ms, always the
same. Such a number comes from a timer, not from work. Our own shortest waiting
time is 200 ms, so it was not ours.

The simulator is a program with a main loop. It sleeps until something happens
or one of its timers ends. A new connection from outside did not wake it as long
as our monitor was busy at the adapter. The longest sleep ended after half a
second. To test this guess, we gave the simulator a timer of its own that rings
every millisecond, and changed nothing else. The requests took 4 ms. The line
with `filter-buffer` in `tools/qemu.sh` is this timer.

### 10 s connection timeout

`tests/run.sh lossy` passed often and failed sometimes. The dump of a failed run
showed that our side had closed the connection. After 10 seconds without a
message the monitor took the other computer for gone.

It was not gone. It was repeating a message that had been lost. QEMU's network
waits 1.35 seconds before it repeats one, and twice as long each time the same
message is lost again: 2.7, 5.4, then 10.8 seconds. So more than ten seconds of
silence can be quite normal. Now we wait 30.

## Experiments

**1. SYN is no byte.** In `open_connection()`, set `expected` to the number of
the SYN without the `+ 1`. What does `curl -v` say, and what is in the dump?

**2. Without the timer.** Remove the `-object filter-buffer...` from
`tools/qemu.sh` and measure with
`curl -w '%{time_total}\n' -o /dev/null http://…/`.

**3. Heavy losses.** Start with `lose=3` and fetch the nucleus with `tools/glim
file out/back.elf`. How long does it take, and is it the same file? Then send
one with `tools/glim start`. Why is this direction so much worse?

**4. A page from elsewhere.** Open any page in your browser, then its console,
and try `fetch('http://127.0.0.1:PORT/freeze', {method: 'POST'})`. The port is
in `out/run/main/address`. Then add `headers: {'Glimmung-Key': 'x'}`. What does
the monitor see in each case?

## Questions

1. The monitor answers a message for a connection that it does not know with
   RST. When does this happen in normal work?
2. Our answer to a SYN gets lost. The other side sends its SYN again. What does
   `tcp_take()` do, and why is this right?
3. An upload stops in the middle, because somebody has pulled the cable. What
   keeps the next upload from being refused forever?
4. `GET /memory` reads the nucleus's memory while it runs. What can go wrong
   with a value that is longer than 8 bytes?

## Sources

- All output, times and messages are from runs in QEMU 8.2.2 with KVM on 28
  December 2026.
- `tests/run.sh key repair restart hang plug busy lossy large`. `lossy` loses
  every tenth message and sends 130 KB in both directions, `large` sends 12 MB
  and loses every 200th.
- 2,067 times "freeze, then a new nucleus" one after the other: none of the
  4,134 requests failed, and the slowest took 67 ms.
- **Not tried:** ping. The simulator's network does not pass it on, so
  `answer_echo()` has never run.
- **Not yet known:** how long a request takes on the laptop, with a real cable.
- Left out: IP version 6, congestion control
  ([RFC 5681](https://www.rfc-editor.org/rfc/rfc5681.html#section-3)), and more than 16 connections.
  Between us and the other computer there is nothing that could be congested.

## Answers

**Experiment 1.** `curl -v` says "Connected", then nothing until it gives up.
The dump shows our message "I expect 0", and the answer is RST: the other side
had sent number 0 and considers our message to be from another connection. After
6 seconds it tries again, with the same result.

**Experiment 2.** Half a second for each request.

**Experiment 3.** 1.5 seconds in our runs, and the file is the same. The upload
was not finished after 12 seconds. When the monitor sends, the workstation keeps
what comes after a gap. When the monitor receives, it throws that away, and with
every third message lost there is always a gap. For an ordinary network this
does not matter.

**Experiment 4.** Some browsers first ask you whether the page may reach devices
in your network. If you agree, the first request arrives: a simple one is sent
without asking the server. The monitor answers 403, because the key is missing.
In the second case only the browser's question arrives, a request with the
method `OPTIONS`. It is refused as well, and the browser never sends the real
one. The key alone would be enough here. The header makes sure that nothing
depends on the browser adding it.

1. When we have forgotten a connection and a late message comes. That is
   harmless. And after a restart of the machine: then RST tells the other side
   immediately that its connection does not exist any more.
2. It begins again with a new `open_connection()` and another first number.
   Sending the same answer once more would work as well. Beginning again is less
   code, and it also handles a workstation that has restarted and uses an old
   port again.
3. TCP gives up the connection after 30 seconds of silence, and `route_room()`
   forgets the upload after 40. The order matters. In our first version it was
   the other way around, and nobody noticed until we wrote this answer.
4. The nucleus may change it between two reads, and we get half of the old and
   half of the new value. If this matters, freeze it first. If the value reaches
   into a page that is not mapped, `look()` ends there and the answer is
   shorter.
