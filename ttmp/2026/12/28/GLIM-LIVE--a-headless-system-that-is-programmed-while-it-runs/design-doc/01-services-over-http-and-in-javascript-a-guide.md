---
Title: 'Services over HTTP and in JavaScript: a guide'
Ticket: GLIM-LIVE
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://abi/calls.h
      Note: Everything that a program can ask of the nucleus
    - Path: repo://abi/ring.h
      Note: The network card made of memory
    - Path: repo://monitor/net/tcp.c
      Note: The TCP that the HTTP service is built from as well
    - Path: repo://programs/init.c
      Note: Becomes the supervisor and knows the names of services
ExternalSources: []
Summary: Guide for milestone M4. A network for programs, an HTTP service as an ordinary program, services in JavaScript that can be installed, asked, inspected and replaced while the machine runs.
LastUpdated: 2026-12-28T17:30:00-05:00
WhatFor: Understand and build milestone M4 without knowing the project before.
WhenToUse: Read before working in services/, runtimes/quickjs/, js/ or programs/init.c.
---

# Services over HTTP and in JavaScript: a guide

This guide is for milestone M4. You should know C and some JavaScript. Section 2
explains what existed before. The rest was written before the code and corrected while
it was built.

## 1. What will work at the end?

The machine has no screen. From your own computer you send it a service, eleven lines
of JavaScript, and use it at once:

```text
$ tools/glim service counter counter.js
counter: version 1 serves
$ tools/glim js 'const c = await use("counter"); await c.increment(1)'
41
$ curl http://10.0.2.15:8080/services/counter/js/import/doc
/** Add amount and return the new count. */
increment(amount: number): Promise<number>;
```

Then you change a line and send it again. The count is still 41, and a client that is
asking at this moment only waits a little. If your new version has a mistake, the old
one goes on, and you read why.

Four rules have to hold meanwhile:

- **The nucleus does not change.** Installing a service leaves its file as it was.
- **HTTP works without JavaScript.** If the engine fails, you can still look and repair.
- **A service has only the rights that it was given.**
- **One bad service harms nobody else.** It may loop for ever, use all its memory, or
  crash.

## 2. What exists

- The **nucleus** runs programs in memory of their own. They take turns. They send
  messages of up to 64 KiB through *endpoints*, queues whose *receiver* can be changed.
  `abi/calls.h` lists all calls. The guide of GLIM-EXEC explains them.
- **init** is the first program. It starts all others from a *bundle*, a file with
  programs that the loader brings along.
- The **monitor** is a second kernel for the developer, on a processor of its own. It
  drives the only network adapter and answers at TCP port 80.
- **Devloop**, our earlier system, has a grammar in JavaScript for describing services
  (`js/grammar.js`) and generators for clients and documentation (`js/describe.js`).
  Both are plain JavaScript without any reference to a kernel, and have 189 checks.

## 3. A network for programs

The adapter belongs to the monitor. A driver in a program of its own comes with M5.
Until then the monitor passes frames on.

### Whose frame is it?

Two ways were open. The programs could have a network address of their own. Then the
adapter would have to accept frames for a second hardware address, and nobody has
tried this with the laptop's adapter. Or both share one address, and the monitor looks
at the **TCP port**. We take the second way. Port 80 is the monitor's. All other TCP
messages go to the programs, and `http` answers at port **8080**. This needs nothing
from the adapter.

### The ring

Monitor and program share some pages (`abi/ring.h`). There is a ring of 64 frames for
each direction. The writer fills a place and then counts `written` up. The reader
copies the frame and then counts `read` up. Each counter has one writer, so nobody
needs a lock.

```text
 monitor                         shared pages                   program "http"
 a frame, port 8080  --->  in:  [ ][x][ ]...  written=8 read=7
 send interrupt 0x50 --------------------------------------->  wait() returns
                                                 read=8  <---  takes the frame
 looks in its loop   <---  out: [x][ ]...     written=4 read=3 <--- its answer
```

The program sleeps in `wait()` until something happens. So the monitor sends an
interrupt to the nucleus's processor after it has written. The nucleus knows interrupts
as objects with handles. A program that has the handle is woken. M5 uses the same for
real devices. The monitor needs no interrupt, because it never sleeps.

The nucleus sees in its boot record: there is a network card of this kind at this
address. It lends the pages to `init`, and `init` lends them on to `http`. In a start
without a monitor there is no such card, and no network until M5.

### The same TCP twice

`monitor/net/tcp.c`, `net.c` and `http.c` know nothing of the monitor. They call
`ethernet_room()`, `ethernet_send()` and `ethernet_receive()`. The service is compiled
from the same files with these three functions written for the ring.

One thing is new. A route of the monitor answers at once. A route of the service often
has to ask somebody else first. So a route may say "later", and give the answer when it
has come. Meanwhile other connections go on.

## 4. Who knows the names?

The nucleus knows no names. `init` does: it is the **supervisor**. For each service it
keeps a name, the endpoint for clients, the process that serves now, a second endpoint
that only `init` may send to (**control**), the version, and the source.

A program that wants to talk to a service asks `init` at the endpoint `system`. `init`
sees from the nucleus which process asks (`struct taken.client`), and gives it a handle.

The questions to `init` are lines of text, so that a program in C needs no parser for
JSON:

| First line | Rest | Answer after `+` |
|---|---|---|
| `list` | | JSON: name, version, state, language of each service |
| `find NAME` | | a handle for the asking program |
| `info NAME` | | the service's description as JSON |
| `source NAME` | | the text that was installed |
| `install NAME` | the source | what was installed |
| `remove NAME` | | |
| `control NAME` | a line for the service's control endpoint | its answer |

An answer begins with `+`, or with `-` and a sentence that says why not.

`init` must never wait for a service that does not answer. So it keeps a list of what it
has asked for whom, and goes on with other work.

Only `http` and the shell may install, remove and control. `init` gives these rights
when it starts them.

## 5. What a service hears

Every message to a service is JSON. At the clients' endpoint only calls are accepted:

```text
 {"call": "increment", "args": [1]}      ->  {"value": 41}
                                             {"error": "amount: a number is wanted"}
```

At its control endpoint, only for `init`, a message is a line and what belongs to it.
An answer begins with `+` or `-`, as above. So `init` never has to build or read JSON.

| Line | Rest | Answer after `+` |
|---|---|---|
| `load NAME` | the source | the description as JSON |
| `compare` | the description of the version before | nothing, if every old call is still there and takes the same |
| `start` | a state as JSON, or `null` | nothing: it is ready |
| `stop` | | its state. It can be started again |
| `eval` | a line | the value of its last expression as JSON |
| `make WHAT` | | a generated text: `import/src`, `import/doc`, `eval/doc`, `docs` |

A service in C can answer the same messages. For a client there is no difference.

## 6. JavaScript in a program

**QuickJS** is a JavaScript engine in C. It has no idea of files or networks. It is
compiled into the program `js`. Each JavaScript service is a process of its own with a
copy of this program.

What the engine needs, and where it comes from:

| Need | From |
|---|---|
| memory | `memory_more()`. The nucleus counts it, and the process has a limit |
| fractions | the nucleus saves the SSE registers when it changes the program |
| C functions | `runtimes/quickjs/library.c`, and mathematics from musl |
| the time | `now()`, and the date from the boot record |
| to be stopped | the engine calls a function of ours now and then. It says "enough" when a request has had two seconds |

The C part gives JavaScript only a few functions, in an object `native`:

```js
native.print(text)
native.now()                          // milliseconds since the start
native.date()                         // milliseconds since 1970
native.send(handle, text, ms, room)   // the number of the request, or a refusal < 0
native.collect(request)               // the text, or a refusal
native.take(handle)                   // [text, request, client], or a refusal
native.reply(request, text)
native.wait(ms)                       // [kind, which]
native.limit(ms)                      // how long the code may run from now on
native.evaluate(text, name)
native.file(name)                     // a text from the bundle: "grammar.js"
```

Everything else is JavaScript: `js/host.js` is the loop of a service.

```text
 evaluate grammar.js, describe.js
 wait for "load": evaluate the source, check it, answer with the description
 wait for "start"
 forever
     native.wait
     a message       -> check the arguments, run the function, reply
     an answer       -> settle the promise that waits for it
     run the engine's pending jobs
```

A function of a service can be `async` and ask other services. Then the reply comes
later, and other requests are served meanwhile.

## 7. Installing and replacing

```text
 POST /services/counter   (the source)
   http -> init: install counter
     init starts a new process js                       the old one serves
     -> {"load": ..., "text": ...}
     <- description, or an error: end the new process, report. Nothing has changed
     compare the calls: every old one must still be there
     take the receiver away from the clients' endpoint  requests wait
     -> old: {"stop": true}      <- its state
     -> new: {"start": state}    <- ready
     make the new one the receiver                      requests go on
     end the old process
   http <- "counter: version 2 serves"
```

The old process lives until the new one has said that it is ready. If the new one fails
in `start`, the old one gets `start` with its own state, and its requests go on.

These are the rules for the cases in between:

- **What the old one has taken it still answers**, also after `stop`, as long as it
  lives. If it has not finished when it is ended, its client learns that the outcome is
  unknown. So a call that takes long should not be running during a replacement.
- **Only one installation of a service at a time.** A second one is refused.
- **If the old one does not hand over its state within a second**, it is ended, and the
  new one begins as its description says. `init` writes that into the log.
- **State is JSON**, 32 KiB at most. Promises, timers and handles are no part of it. A
  field that is new in this version gets the value from the description. If the new
  version cannot use the old state, it has to say so by failing in `start`.
- **A service that crashes** is started again from its source, with an empty state, at
  most three times in a minute. After that it stays away, and the list says why.
- **Requests for a service that is away** wait in its endpoint until their time is over,
  and then the client learns that nobody has taken them.
- **A removed service**: requests that wait end at once with the same answer.

### Who may do what

`http` and `shell` may install, remove, read sources and evaluate lines inside of others.
Everybody may ask for a handle to any service. That is more than most programs need. A
service can also call the shell, but the shell offers no calls, so its rights cannot be
borrowed. Real limits for each service come with the first service that must be kept away
from another one.

### Time

| What | Limit |
|---|---|
| code of a service without a pause | 2 s, then it fails with an error |
| a call, with all waiting | 10 s, or what the caller says |
| `load` | 10 s |
| `start`, `compare` | 5 s |
| `stop` | 1 s |
| a request over HTTP | 20 s |

## 8. Addresses

```text
 GET    /                         a page for the browser
 GET    /services                 the list
 GET    /services/N/info          description, version, state
 GET    /services/N/source        the text that was installed
 GET    /services/N/docs          its documentation
 GET    /services/N/js/import/src client library       GET .../import/doc  how to use it
 POST   /services/N/js/eval       a line inside of it  GET .../eval/doc    what it can use
 POST   /services/N/call          {"call": ..., "args": [...]}
 POST   /services/N               install or replace
 DELETE /services/N               end it and forget it
 POST   /js/eval                  a line in the shell
```

Every request but `GET /` carries a key in the header `Glimmung-Key`. It is another key
than the monitor's: whoever may change services need not be able to replace the kernel.

The **shell** is a service in JavaScript with the name `shell`. It has `use(name)`, which
asks `init` for a handle, reads the description and returns an object with one function
for each call.

## 9. Decisions

- **One process for each service.** An engine costs about 1 MB. *Consequence:* a loop or
  a crash in one service cannot stop another.
- **Text lines for init, JSON for services.** *Consequence:* `init` and `http` pass JSON
  on without understanding it. A mistake in a parser cannot end the supervisor.
- **New `host.js`, ported grammar.** Devloop's `host.js` has 615 lines, and most calls in
  it are questions to its kernel. The grammar and the generators come over unchanged,
  with their tests.
- **Sharing one network address.** *Consequence:* ping and all other protocols are
  answered by the monitor, and M5 has to give the programs the whole adapter.

## 10. The steps

1. **The ring.** Monitor, nucleus, a program that counts frames.
2. **http.** `GET /` and `/services` answer. *Try:* a browser.
3. **The engine.** The program `js` evaluates lines. *Try:* a loop is stopped after two
   seconds, and memory has a limit.
4. **Grammar and host.** The counter of the roadmap runs from the bundle.
5. **install, call, eval, replace.** *Try:* section 1.
6. **The shell and the generated texts.**
7. **What goes wrong.** A bad source, a loop, a crash of the engine, a kill of `js` while
   `http` answers.

## 11. What this does not show

The laptop. Services that ask each other in a circle: each waits for the other until the
time is over, and nobody detects that. Encryption: the key goes over the cable as it is.

## 12. What turned out differently

- **Control messages are lines and not JSON.** `init` would have had to put a source
  into a JSON text.
- **`compare` is asked of the new service**, because it can read JSON and `init` cannot.
- **Who creates an endpoint is its first receiver.** `init` has no handle for itself and
  could not have made itself one.
- **An interrupt is told to everybody who has a handle.** `init` had one too, came first
  and used the news up, and `http` was never woken.

