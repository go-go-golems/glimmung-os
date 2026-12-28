---
Title: Diary
Ticket: GLIM-NUCLEUS
Status: active
Topics:
    - kernel
DocType: reference
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/first-reader.txt
      Note: New developer review of guide 02 at f7b86e1
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/second-reader.txt
      Note: Independent reading of the revised draft and outstanding questions
ExternalSources: []
Summary: Source investigation, dependency measurement and receiver replacement model.
LastUpdated: 2026-12-27T20:16:15.779083977-05:00
WhatFor: ""
WhenToUse: ""
---

# Diary

## Step 1: Follow the life of a request

The question was what to keep when starting over. I followed a request across a
change of server because it exercises scheduling, isolation and the ability to
edit a live system. The queue and the running server already have different
lifetimes. The kernel also knows who shipped the desktop.

### Prompt context

**User prompt (verbatim)**

> Ok, we've made a big bunch of progress on our kernel book/kern/devloop , but it's turned into a complete pile of stuff added on to pof each other and i don't fully understand what's going on anyway.
>
> I want to start fresh in ~/code/wesen/go-go-golems/glimmung , and keep the entire project very educational
>
> The first thing I want to do is for you to study the kernel slop and tell me how you would structure the nucleus, based on all we learned.
>
> Think hard and long, do experiments if you want (create a docmgr ticket in ~/code/wesen/go-go-golems/glimmung/ and store them there along with writeups, or any other scripts), then answer concisely here so I can confirm.

**Correction (verbatim)**

> glimmung-os sorry

**Interpretation and intent** • Give Manuel an understandable design to approve.
Keep implementation pending.

### What I did

Read the F12 roadmap first and checked HANDOFF.md, the code and the G2
replacement log. F12 git rev-parse HEAD gave
`c15741831b4f8e0f562c3bff176eade029c7f06f`. Read kernel/kmain.c,
bench.c, loop.c, proc.c, service.c, ucall.c, message.c, names.c and devices.c
along the paths in the guide. Checked user/kit/counter.c for a stateful example.

### Why

A file inventory alone would hide the difference between changing the receiver
and losing a request it has taken.

### What worked

`docmgr status --summary-only` in glimmung-os showed zero tickets and an
initialized root. Created GLIM-NUCLEUS there. `nm -A -g -P
book/kern/devloop/out/k/message.o` showed service_name and loop_did imports.
The short careful.sh probe read both kernel-symbols.elf and loop.o with nm.

### What didn't work

Before the correction, `docmgr status` in the empty glimmung directory said
`Error: root directory does not exist: /home/manuel/code/wesen/go-go-golems/glimmung/ttmp`.
Removed only that newly created empty directory with rmdir. A search under
25 December gave `zsh:1: no matches found: ttmp/2026/12/25/F12-SERVICES*`.
Searching all dates found the ticket under 24 December.

### What I learned

Only a current running instance can collect requests. The original test had
two clients, each with 169 correct answers, across 100 replacements.

### What was tricky to build

Existing object output includes optional test objects. Selecting all objects
blindly could misrepresent the linked image.

### What warrants a second pair of eyes

Check that changing who can acknowledge a picture still excludes an arbitrary
upload that claims the same name.

### What should be done in the future

Measure dependency reach before deciding if copying message.c intact helps.
If resolving its imports pulls in the device and desktop code, prefer to carry
over the rules and tests. Check removing the service name lookup in isolation.

### Code review instructions

Compare message.c msg_take and msg_drop, then service.c service_of and
names.c s_ready_view. See the design for line references.

### Technical details

The local build output has its own provenance. Treat it as a separate sample
from the source snapshot and from the G2 laptop run.

## Step 2: Can we keep the message implementation intact?

The object graph reached every represented object even after omitting the
service name lookup. A path through the idle loop alone takes messaging into
window management. This argues against using unchanged object files.

### Prompt context

See Step 1. This is a dependency experiment for the design decision.

### What I did

Ran the following from the F12 repository. T stands for the absolute path
of this ticket.

```sh
SHORT=1 tools/careful.sh python3 -I "$T/scripts/01-dependencies.py" \
    book/kern/devloop/out "$T/sources/edges.txt"
```

### Why

The local out directory had linked symbols and individual objects together.
Using them avoided rebuilding or disturbing the laptop. The recorded edges
are sufficient for replay if the original objects change.

### What worked

nm in POSIX format exposed definitions and references. After filtering, the
graph had 152 objects. From message, 152 were reachable and 138 could reach
message as well. Omitting service_name changed the direct provider count
from seven to six. Both reachability counts stayed the same.

### What didn't work

The first run of the command above stopped at `AssertionError: ucall`.
`nm -g -A -P book/kern/devloop/out/k/*.o` showed W entries for ucall and
program_ended in proc.o. proc.c lines 86–93 define weak hooks. Use the strong
definitions in ucall.o and exclude the linker script's section boundaries.
The rerun succeeded.

### What I learned

Even the time source is in kmain.o. The path from message via loop_did and
surface_due returns via msg_event.

### What was tricky to build

Eleven files had no global definition in the image, including optional
imitations and interpreter objects. The script filters those out and checks
that the global symbols have providers.

### What warrants a second pair of eyes

Object-level edges include data and functions unrelated to a particular
execution. Function-level elimination could greatly reduce reach. These
numbers say nothing about cost per call or the installed image.

### What should be done in the future

Keep a link test with the policy and driver objects absent from the outset.

### Code review instructions

Run `python3 -I scripts/01-dependencies.py sources/edges.txt` from the ticket.
Inspect the lines beginning message, loop and surface in sources/edges.txt.

### Technical details

Each line gives consumer, provider, symbol. Forward traversal includes the
starting object. Its intersection with reverse traversal gives the mutually
reachable set. The second traversal experiment omits only message's reference
to service_name.

## Step 3: Compare the reports and interrupt a call

The historical results changed how I would teach scheduling and how I
would present the replacement test. The original G2 interpreters still
ran inside the kernel. The workload is useful, but needs repeating with
the new programs.

### Prompt context

See Step 1. **User follow-up (verbatim)**

> remember, we're starting from scratch, so we are taking the best we can find in devloop, and all the knowledge we learned (see the project reports in ~/code/wesen/go-go-golems/go-go-parc)

**Interpretation and intent** • Use the evidence as input to a clean design.
No source import, inherited ABI, or changes to the vault.

### What I did

Listed the F12 reports under go-go-parc/Projects/2026/12, read the relevant
sections cited in the guide at b440fa66ba1d and compared them with source
and the original menu and idle records. Tried all cut points of a single
request in scripts/02-at-the-cut.py. Wrote the guide.

### Why

If automatic retry can duplicate the effect at any cut, keep only queued
work for the successor. The external counter gives a visible witness.

### What worked

`python3 -I scripts/02-at-the-cut.py` printed the four rows in
sources/at-the-cut.txt and all assertions passed. Repeated under
`SHORT=1 tools/careful.sh` on f. Replay of the dependency edges matched
the last eight lines of sources/dependencies.txt.

### What didn't work

Retry after the effect produced 2 for one increment, the intended negative
control. No new run of either OS. The historical power.tickless check
reported two network exceptions despite lower watts.

### What I learned

The later thread report corrects the earlier scheduling summary. Time
charged is actual elapsed turn time. A pending wake can also keep an
already running program from reading its own inbox.

### What was tricky to build

The teaching example must distinguish a counter held by the process from an
external effect which outlives it. Only the latter exposes the duplicate.

### What warrants a second pair of eyes

Review whether a fixed set of bundled services is enough for the first live
demonstration, given the longer-term goal of interactive replacement.

### What should be done in the future

Confirm scope with Manuel. No kernel work in this ticket pending approval.

### Code review instructions

Start with the two scripts and sources. Compare the design with the
correction at the end of the vault report “Who gets the processor next,
and how threads wait for each other” and the menu medians from run 50.

### Technical details

The model uses a single receiver death and one effect with no rollback.
The script does not simulate a kernel, a clock or a transaction.

### Review notes before revision

- The first draft introduced `init` without saying who starts it. Explain
  the initial image selection, what is trusted and who grants the handles.
- “Frame” names both memory and saved registers. Define both before use.
  Replace the stray “task record” with the program terminology.
- Explain how the receiver hears the control endpoint when detached. Make
  the same wait cover arrival, exit and deadlines, and make expiry work
  even at the instant a receiver tries to take a request.
- Show a trace the learner can predict and identify the first decision
  that changes when the server dies. State how to judge the sleep allowance.
- The old G2 test used echo with a version and a counter. Say explicitly
  how it differs from the new teaching example.

### Revision and validation

Added the initial grants, definitions, shared wait and a numbered trace.
Separated the old echo workload from the new counter example. Rechecked
the affected sections together. The two scripts and source graph are
ticket evidence only. `docmgr doctor --ticket GLIM-NUCLEUS --stale-after 30`
reported all checks passed. The scope confirmation remains open.

## Step 4: Make the ticket the system roadmap

Manuel approved the revised direction. The first headless development
session now determines the boot dependencies. The previous document
remains an investigation of the nucleus. The new guide owns the sequence
of milestones and the system boundary.

### Prompt context

**User prompts (verbatim)**

> this needs to become a real full fledged OS, no compromise, so we don't have to handhold either. We need a clean composable core that is based aorund this core idea of having JS as a primitive (and later a compiler as a primitive), HTTP as a development "UART" so that we can interact with the system right from the getgo, even before having a real screen, and the use of Blink/Chromium as a UI toolkit used by all.
>
> How would you change your assessment (answer concisely).
>
> Also, sketch out the code structure (files, APIs)

> Perfect, Create  a detailed analysis / design / implementation guide that is for a new intern, explaining all the parts of the system needed to understand what it is, with prose paragraphs and bullet point sand pseudocode and diagrams and api references and file references. It should be very clear and technical. Store in the ticket and the nupload to remarkable.
>
>
> This is going to be the roadmap + overall design ticket, so be very expansive but also know that the individual tasks will get their own ticket, and we will have time to adjust things as we build out and don't need to figure out every little detail.
>
> Create the roadmap milestones in the tasks of the ticket as well.

**Interpretation and intent** • Deliver the overall roadmap, preserve the
reasoning from 01be4e1 and leave the individual implementations for child
tickets. Mark the scope decision complete, no implementation boxes.

### What I did

Used docmgr to retitle the index, add guide 02 and add M1 through M7.
Read the USB, network, grammar, VM, store, browser and database sources
at F12 204af8b2043e34359b91bdc8f08ee2b174cc08c1, plus the reports on
two browsers, compilation and self-hosting in go-go-parc b440fa66ba1d.

### Why

An HTTP server implemented solely as a JS service cannot explain why
the JS service failed to launch. The first network path must be native.
USB DMA safety is therefore a dependency of M3, even though most drivers
come in M5.

### What worked

Node v24.18.0 accepted a module with top-level await with
`node --input-type=module --check`. A short Node probe loaded the F12
grammar and returned one service with a call labeled "fn 1" and a separate
handler. Installed `remarquee upload bundle --help` lists the destination,
name, table of contents and non-interactive options.

### What didn't work

No failure in setup. The fresh tree contains no loader or runtime to test.

### What I learned

The two-browser report records an upload changing the origin check even
when the source matched. Give presentation authority to the selected
instance and revoke it on replacement.

### What was tricky to build

M1 and M2 must remain diagnosable before TCP exists. Preserve first-entry
records and a last-resort reset path. Separate those from live control.

### What warrants a second pair of eyes

Review the line between local UI authority and remote developer authority,
and the scope of the first compiler versus full self-hosting.

### What should be done in the future

Maintain this parent ticket across the seven child milestones.

### Code review instructions

Read guide 02 first, compare the milestone names with tasks.md, then run
the ticket experiments from the index.

### Technical details

The new guide proposes interfaces. F12 results only establish prior
behaviour. No new hardware run.

## Step 5: Exercise the existing language and review the guide

The part worth reusing crosses the service, generated client, HTTP routes
and the editor. I traced those boundaries and ran the existing generators
before deciding which parts the new runtime has to change.

### Prompt context

**User prompts (verbatim)**

> i think we havr a more detailed API url scheme no? we'll add more languages later, and we have src/docs for both eval and import, no?

> Remember the guidelines for JS API are following, but really I think we should take over as much as we can, I think it's already pretty good:
>
> Create a JS API based on a fluent builder pattern around a core grammar of composable components that can be customized with lambdas (that can be run at build time, but also at runtime depending on the component / grammar), with an IR / DAG pattern, or a more direct one (say, mutations) if used for runtime stuff like an agent interacting with the environment. You don't need to build your own parser or interpreter, JS even if not sandboxed is fine. The JS can define parameters (sliders, etc...). Implementation can use proxy objects to return better diagnostics when the API is used improperly. You can use "fragments" to extend individual components methods / attributes.
>
>
> Also allow  different objects / constructs to take a doc() method with object doc({}) or doc(x => ...) in order to have dynamic docs, to do rich doc / highlights / autocomplete / etc...

**Interpretation and intent** • Preserve the language and its tests.
Separate the language of a client from the language accepted at an
evaluator. Keep the native recovery path independent of either.

### What I did

Read `js/services/web/service.js:581–634`, `js/host.js:26–65,389–392`,
`js/bench.js:1039–1098`, the grammar and the generators in the checkout
identified in step 4. Ran `node scripts/03-counter.mjs F12_ROOT` from
the ticket with the trusted checkout as F12_ROOT. The recorded output
is `sources/counter.txt`.

### Why

A shape in a document can look convincing even if the existing builder
rejects it. Exercise real declarations and dynamic descriptions first.

### What worked

The generated JS client called a local handler and returned 41. The
fragment read the changed state. The live description changed with it.
The client signature, evaluator scope and executable source differed as
expected. The Scheme, Lisp and Go generators included the method name.

### What didn't work

The first jobs declaration combined a setting with no way to change it.
The Node command stopped in the grammar with this diagnostic.

```text
Misuse: setting "target": there is no call "target" to change it
  at jobs.js:73
```

Added the missing call and kept a failing fixture as an assertion.

### What I learned

The service has `/docs`. Each language branch uses `/doc`. The old
router already uses both import paths for the other generated languages.
Its evaluation source handler is specific to JS. An evaluator with no
service script can still publish useful documentation.

### What was tricky to build

The local client fixture must bind the handler from the very declaration
it just evaluated. It checks generated code and live docs without assuming
that any new interprocess transport is running.

### What warrants a second pair of eyes

Check that discovery exposes only authorized resources. Distinguish
documentation of a sandbox from permission to execute a line inside it.

### What should be done in the future

Run the generators' own tests in the new tree when they move. Exercise
actual clients in each language before claiming interoperability.

### Code review instructions

Compare the guide's counter declaration and fragment to the script. Read
the resource table alongside the old router. Follow request 7 past
delivery and identify the point after which replay is unsafe.

### Technical details

Simulated newcomer review before editing guide 02, not an independent
reader test. The request diagram and the crash table explained why the
client survives a version change. The following gaps remained.

- Section 4 named a revocation input with no corresponding output.
  Make the parent and child rights explicit and show how the receiver
  takes a request. The new ABI is a proposal.
- Section 5 asked for a description from a stopped process. Separate
  starting the restricted process from activating the service, following
  the two phases in `js/host.js`.
- Section 6 showed a live call and a declaration but omitted the
  installation step. Add an example and distinguish the existing
  `use` binding from proposed management operations. Preserve
  `call(id)` in the experiment as in the existing host.
- Section 7 mixed a host fixture with HTTP resource names. Label which
  text was generated locally, and show the addresses for one service
  together. Section 13 named two boot headers. Keep a single definition.
- The index still asked for confirmation. Direct readers to the current
  guide and mark the older study as background.

### Revision and validation

Revised the native API, activation sequence, JS example progression,
porting notes and route examples. Rechecked those changes against the
request and replacement traces, reading list and milestone demonstrations.
The management example keeps `bench.service` and `services.counter.eval`.
The new supervisor replaces the original privileged destination. The
guide uses `boot/bootinfo.h` as the one boot contract.

The checks from the index matched the archived outputs. In particular,
the client used `call(n.calls[0].run)`. The startup example put clock
first, report last, and detected the added cycle. Ran the following
additional test from the F12 root on revision `04c973355a6c`.

```sh
SHORT=1 tools/careful.sh node book/kern/devloop/host/describetest.mjs
```

`sources/describetest.txt` records 186 checks, 0 failed. The grammar and
generator were unchanged since the reading-list revision. Eight JS blocks
passed module syntax checking. Both JSON examples parsed. The service
declarations match the executable example. Local ticket links resolved,
all seven headings matched the open tasks and ticket doctor passed.
No HTTP listener, new nucleus or device driver was exercised.

## Step 6: Deliver the roadmap

The audience for the same Markdown now includes a local reader, an
unlisted Gist and the reMarkable cloud.

### Prompt context

**User prompts (verbatim)**

> open in `md-view view` when done

> and gist the design doc too

**Interpretation and intent** • Open the completed parent guide and
share that file alone. Use the unlisted default since public listing
was not requested.

### What I did

Checked `md-view view --help` for the foreground option and `gh gist
create --help` for visibility. Uploaded guide 02 with `remarquee upload
bundle`, created the Gist with `gh gist create` and opened the local file
in `md-view view --foreground` under tmux session `glim-nucleus-guide`.

### Why

The earlier study and executable experiments stay in the ticket. The
guide stands on its own and identifies the evidence and how to repeat it.

### What worked

```text
OK: uploaded Glimmung OS Roadmap and Implementation Guide.pdf -> /ai/2026/12/27/GLIM-NUCLEUS
```

[Gist](https://gist.github.com/wesen/92f317e1d827a9bba4a8811dbeb7216f) matched all 101,369 bytes
of the named local file. The desktop window manager reported
`md-view: Glimmung OS roadmap and implementation guide`.

### What didn't work

The first comparison of `gh gist view URL --raw` to the file gave
`differ: byte 1, line 1`. Selecting the Markdown filename explicitly
with `-f` yielded identical content. No second upload was necessary.
The first window search via xdotool returned no match. The process and
title were present in `wmctrl -lp`.

### What I learned

The file-specific Gist read is suitable for a byte comparison. The
cloud upload acknowledgement does not establish tablet sync.

### What was tricky to build

Keep the Markdown fixed for both remote copies and record delivery
details in the ticket outside the delivered guide.

### What warrants a second pair of eyes

Review the milestone boundaries before opening the first child ticket.

### What should be done in the future

Attach child ticket links and real demonstrations as milestones land.

### Code review instructions

Start at the ticket index. Compare the five counter URLs in section 7
with the two generator outputs and the evaluator documentation in
`sources/counter.txt`.

### Technical details

An unlisted Gist can be read by anyone with its URL. The parent ticket
stays active. M1 through M7 remain implementation work.

## Step 7: Read the roadmap as a new developer

The first edition followed the implementation sequence in places where
the reader needed a different order. I asked an independent Pi session to
read the entire first edition at `f7b86e1` before changing it. I retained
the earlier edition in Git and kept the review separate from the guide.

### Prompt context

**User prompt (verbatim)**

> review and revise the design doc so as to be pedagogical, motivation each section and explaining the necessary prerequisites in order ot introduce things in an understandable order. Have it review by a new developer persona using deepseek-4.1-flash in pi, and then use their comments on what they didn't undersand or found confusing or thought was not provided in the proper order.
>
> Then upload to remarkable again.

**Interpretation and intent** • Use the requested model to find breaks
in the explanation, fix them in guide 02, and send a separate edition
so the first PDF can keep its annotations.

### What I did

Checked the ticket and installed Pi 1.8.0. The review prompt lives in
`sources/first-reader-prompt.txt`. I supplied it and only the original
guide to a fresh Pi process in tmux with session saving, project context,
skills, tools and MCP disabled. Enabled the Lunaroute provider explicitly.

### Why

The reviewer should encounter the same gaps as a reader who has only
the PDF. An independent model response is a simulated onboarding review,
not evidence of understanding by a human intern.

### What didn't work

`pi --help` and `pi --list-models deepseek` first encountered
`EROFS: read-only file system, mkdir '/home/manuel/.pi/agent/trust.json.lock'`.
Running the commands with workspace permission resolved that. With all
extensions disabled the catalogue said `No models matching "deepseek-4.1-flash"`.
Enabling only `@lunaroute/pi-extension` restored the exact requested entry.

### First reading before editing

My own reading of the original, informed by the earlier design work,
found the replacement table easy to follow. The preceding chapters left
a few gaps. Section 2 measured scheduling before section 4 introduced
threads. Section 3 used the boot record before explaining its address
convention. Sections 4 and 8 called the same destination both a handle
and E without walking through the translation. The reader could try the
local counter only after reaching section 15. Bring a first observation
forward, teach the minimum vocabulary for each transition and explain
each measurement where the mechanism matters.

### Additional prompt context

**User clarification (verbatim)**

> the reader doesn't know the previous work, so things like "what the first system taught us" must be written out to explain what it is even abbout.

Treat the former system as a subject to teach. Introduce the machine,
old project, test setup, two callers, version number and accumulated
answer count before giving any totals. The earlier OS and the proposed
OS share the name Glimmung.

### Evidence for the revision

- The F12 `README.md` under “Where it stands” and
  `notes/diary/2026-12-25-99-a-start-that-asks-nobody.md` distinguish an
  independent microSD boot from the earlier Ubuntu-assisted procedure.
- The F12-SERVICES ticket's `scripts/06-replace.py` and
  `sources/06-replace-laptop.txt` show what each caller checked. The
  old echo service returned its input and a version. The teaching
  counter returns a new value. They share a question about replacement.
- F12 `204af8b2043e`, `kernel/message.c:207–230,261–279,380–398`
  distinguishes queuing from setting `q->taken`, checking the sender of
  an answer, and handling owner death. That is evidence for one rule.
  Per-process endpoint handles in guide 02 are proposed.
- `js/grammar.js:986–998` returns a description and local functions.
  `js/describe.js:9–20` produces caller code. `js/host.js:43–62,353–374`
  separates instance state from the description and dispatches submitted
  lines. Use the generated JS and local exercise as an entry to this.
- Old `kernel/kmain.c:602–609` gives a concrete case where simulator
  state hid a missing CPU setup step. The prior run 50 and run 49 logs
  in the guide show different scheduling and idle experiments.

### What worked

Pi returned the completed report in `sources/first-reader.txt` with
exit status zero. Its author understood the milestones, the HTTP versus
service requests and the replacement mechanism, but had inferred that
a kernel generation might be a service version.

### What I learned

`kernel/handover.c:96–105` increments a kernel generation. A service
version changes independently. An additional evidence correction matters
for the idle test. Lines 1–3 of the run 49 power log record the two
network warnings before the test. The later failure line alone cannot
place those warnings in either measured interval.

### What was tricky to build

The guide must support a reader with only the PDF as well as one with
two checkouts. Make the first prediction possible on the page and tell
each reader what the optional commands add.

### Review decisions before revision

| First-reader observation | Action |
|---|---|
| Several boxes in the opening diagram are unexplained. | Start with the real declaration, introduce each actor by what it does for the call and simplify the diagram. |
| The older OS, G2, run and generation are unclear. | Teach the old system and echo experiment from first principles. Drop G2 shorthand. Move the scheduling and idle results to their mechanisms. |
| The timer and interrupt terminology arrive late. | Teach clock, alarm, trap and retained record before the boot sequence. |
| The blocked call and shared CPU account require inference. | Show the saved return for one caller. Explain why accounting follows the process. |
| The process already runs when the service starts. | Give a supervisor and candidate timeline before the JS host loop. |
| The JS host, engine and transported bytes are unclear. | Name the contexts at first use and show source, description, call and result separately. |
| The URL wording collides with the Scheme language. | Use “URL layout” and motivate the client and evaluation branches separately. |
| The middle rows of the crash table appear contradictory. | Walk the two cuts twice, once with the experimenter's access and once with only the kernel's observations. |
| Later chapters and reading list assume prior knowledge. | Give each chapter an entry question, distinguish the SD media, connect compiler input to the local function ID and make provenance optional. |

The review found no reason to change the milestones. Keep the proposed
ABI, pairing, compiler backend and measured budgets open where appropriate.
The guide will teach reasons and examples without specifying them here.

### Revision and second reading

Moved the actual declaration into the opening, explained the earlier
laptop project and its experiments, and kept the two build orders
explicit. The description and client are taught first. The HTTP listener
is built before the JS runtime. The early sections now specify what
a reader with the PDF, this ticket, or both repositories can do.

A second fresh `lunaroute/deepseek-4.1-flash` session in Pi read the
revised draft with `sources/second-reader-prompt.txt`. It had no access
to the first report. It distinguished kernel generation from service
version, traced request 7, distinguished the two crash observations,
identified the M3 and M4 boundary and read the historical power result
correctly. See `sources/second-reader.txt`. Both reviews were model
simulations. I also reread the revised document in full.

The follow-up review asked for explicit prerequisites. I added an M1
readback test before trusting the fault record, made the M3 permission
sequence explicit, clarified the meaning of the service installation
input and changed the replacement table to say that A finishes only
work already taken. I kept the existing string and typed-array distinction
from `js/bench.js:1393–1398` instead of inventing a new encoding. Firmware
retention remains to be verified on the target. A display diagnostic
alone would not satisfy the milestone.

### What warrants a second pair of eyes

The model reports do not decide what the kernel should implement.
Review the evidence boundary in sections 1–3, the native-only
replacement exercise in M2, and the pairing decision in M3 before
starting those tickets.

### What should be done in the future

Keep this roadmap active. The first implementation belongs in M1.

### Code review instructions

Compare guide 02 with `f7b86e1`. Start with the counter and the earlier
OS in sections 1–2, then compare the questions in `sources/first-reader.txt`
with sections 3–9 and the second report. Section 15 gives the commands.
The Gist remains the first edition.

### Technical details

Both runs used Pi print mode in separate tmux sessions with the
repository resource wrapper. Each invocation included exactly the
guide and its corresponding prompt. From this ticket directory, the
review command for the first pass was equivalent to the following.

```sh
pi --no-session --no-extensions --no-skills --no-tools --no-mcp \
  --no-context-files --no-prompt-templates --no-approve \
  -e /home/manuel/.pi/agent/npm/node_modules/@lunaroute/pi-extension \
  --provider lunaroute --model deepseek-4.1-flash --print \
  @design-doc/02-glimmung-os-roadmap-and-implementation-guide.md \
  @sources/first-reader-prompt.txt
```

The second pass used `@sources/second-reader-prompt.txt`. The review
processes exited successfully. The final Markdown incorporates subsequent
clarifications and differs from the draft used in the second pass.

The three commands in section 15 reproduced the archived results. The
two service declarations matched the executable exercise. All eight JS
examples passed `node --input-type=module --check` and both JSON blocks
parsed. Checked local links, the seven task titles and ticket health.
No laptop code changed or ran. Cloud upload returned the receipt below.

```text
OK: uploaded Glimmung OS Roadmap and Implementation Guide Second Edition.pdf -> /ai/2026/12/27/GLIM-NUCLEUS
```

The new name preserves the first PDF. Physical tablet sync was not tested.

## Step 8: Put a separate monitor before the nucleus

Manuel asked for the HTTP milestone to become a development system that keeps
working when the nucleus does not. I checked what the laptop and devloop's code
allow, moved the milestone ahead of the nucleus, and wrote the two first child
tickets. I also tried the card layout and the saved history on an image file.

**Numbers changed here.** The monitor is M2 and the nucleus is M3. Steps 1 to 7
use the old numbers.

### Prompt context

**User prompts (verbatim)**

> the goal for M3 is basically develop an "in kernel bringup/development system" (maybe it can be built as its first service? but it really is there to be toplevel debug when microkernel has issues). Ideally, it would also have sqlite in memory, so m aybe having it separate from the main kernel, but basically a shadow kernel. What do you think? how would you architect that? it would not ship in production.

> Ok, so how would you update the tickets and design docs?

> ok, updat these edits. also, examine what it would take to persist the sqlite for debugging, and if we can format the SD card to have a separate partition for that?

> no need to branch, honestly. we can work on main

> this is greenfield, copy over / adapt the AGENTS.md. Progress over caution, honestly.

**Interpretation and intent** • A tool that can explain a dead nucleus, without
becoming part of the product. Move quickly, on main.

### What I did

- Compared four places for the monitor: first service, inside the nucleus, its
  own processor, underneath as a hypervisor. Chose its own processor.
- Edited guide 02 in sections 1 to 7, 9, 10 and 13 to 15. Swapped two
  milestones in `tasks.md` and kept their task IDs.
- Created GLIM-BOOT and GLIM-MONITOR with designs and steps.
- Wrote `scripts/04-debug-partition.py` and `sources/debug-partition.txt`.
- Adapted `AGENTS.md` from the F12 project and copied `tools/careful.sh`, so
  both projects share one turn for heavy work on `f`.

### Why

A user-mode USB driver needs a working nucleus and device isolation before the
first packet arrives. Devloop kept that driver in its kernel, and its switch for
isolation is off by default (`kernel/guard.h`). With a separate monitor the
network comes first and helps to build the rest.

### What worked

- The Intel manual, order number 325462-093US, volume 3A, section 11.4.2, says
  that after INIT the first processor runs the firmware's start code, while the
  others wait for a start message. That decides which processor the monitor gets.
- The cold start log of run 49 shows the card reader at USB port `0-5` and the
  Ethernet adapter at `0-4.1`. Both are on the first controller. The monitor
  needs only one controller for network and card.
- Firmware variables are better known than guide 02 said. Run 11 read back 295
  lines on the laptop, and run 27 found them empty after a hang.
- The image experiment passed in 17 s. One event takes 46.8 bytes, or 59.6 with
  an index on the request. 100 killed writers left whole databases.

### What didn't work

- My first draft of the milestone split still had driver isolation before
  control over HTTP. The separate monitor made that unnecessary.
- I first said that the production HTTP service simply moves to M4. It needs a
  network adapter, and the monitor owns the only one. The guide now has a ring in
  shared memory until M5.
- I created a branch for this work. Manuel prefers main. The branch had no
  commits and is gone.

### What I learned

Devloop's card driver is JavaScript (`js/services/card/service.js`), so saving
to the card needs a small driver in C. The SQLite layer below it needs only
read, write and flush.

### What was tricky to build

“The nucleus does not know the monitor” and “the monitor hands it network
frames” sound like a contradiction. The boot record describes the ring as a
network card. The nucleus treats it like any other device.

### What warrants a second pair of eyes

- The exception until M5: M4 has a network only in development boots.
- Protection by a key in the image is meant for a direct cable only.
- GPT on the card. Devloop's card uses MBR, and no start from GPT was tried on
  this firmware.

### What should be done in the future

Start GLIM-BOOT, step 1. A new card of at least 16 GB is needed for its last
step.

### Code review instructions

Read guide 02 from “Who can answer when the nucleus has stopped?” to the end of
section 3, then the first half of section 7. Run
`python3 -I scripts/04-debug-partition.py /tmp/card` and compare with
`sources/debug-partition.txt`.

### Technical details

Line references were checked against F12 revision `204af8b2043e`, which the
reading list names. The cited files are unchanged between it and `1dfb6179049a`.
The experiment used Python's SQLite on ordinary files. It did not use devloop's
storage layer, a card reader or a power cut. No card was formatted, no laptop
code ran, and neither the reMarkable copy nor the Gist was updated.
