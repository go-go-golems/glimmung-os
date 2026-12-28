I reviewed this from the draft text. I did not open the repository, and I could not see the linked screenshot, so the review treats the prose, tables, diagrams and alt text as the evidence.

## What problem it solves

A leaked page is nearly invisible while it happens. The kernel still works; only the free-page count is one lower. By the time something fails, the cause is far away. Text logs are poor evidence because they are expensive to write and hard to compare.

The design gives the nucleus a cheap, bounded way to record what it does: a ring of small events in memory. A separate monitor copies those events into SQLite and lets a developer query them. Because the monitor is outside the failing kernel, its history may survive a nucleus crash. Because SQLite runs as a library, the monitor can ask quite general questions with SQL instead of growing a custom query language. The `differences` query then turns “one page is missing” into “the runs first diverge here, and this is the page.”

## A normal use, in my words

1. The machine starts with the monitor and a nucleus running a trial.
2. When the nucleus takes or gives a page, it writes an event into the next slot of the ring. The event carries the page address and the new free count. The ring eventually overwrites old events.
3. The monitor follows the nucleus from another processor, copies new events into SQLite, and records a new run and any sequence gaps. A gap means events were overwritten before the monitor reached them.
4. The developer runs `tools/glim again trial=tidy`, then again, then `differences`. The two tidy runs match, so the result is `no rows`.
5. The developer runs the leaking trial. `differences` shows the first differing step: the earlier run returned page `2e000`, the later one returned `2f000`, and from there the later run is one page ahead. That identifies `2e000` as the page that was never returned.
6. A query against `frames` asks the current nucleus which pages are still given out. It reports `2e000`, connecting the history to the present state.

For persistence, the monitor writes changes to a prepared memory card. After a restart it opens the card, combines its history with the fresh in-memory database, and renumbers runs so two databases do not both claim run 1.

## A failure, in my words

The important failure is not a nucleus crash. It is a torn event.

Writer A reserves ring slot 5, then is delayed before writing anything. Other writers advance the ring by a whole round. Writer B reaches slot 5, writes a complete event numbered 4101, and then Writer A resumes and writes its old fields over B’s event. A reader sees the number 4101, sees no inconsistency in `begun`, and accepts a mixture of A and B.

The repair is to stop treating one field as a certificate for all the others. The seal is computed from every field. If the reader sees fields from different events, recomputing the seal will not produce the expected event number, so the copy is rejected. This also rejects a half-written event without depending on write order. It is explicitly not a proof: XOR collisions remain possible, and the draft’s argument that the time field “always differs” needs a guarantee about tick resolution.

SQLite failure is handled differently. Calls go through `guarded()`. If SQLite executes a bad instruction, the trap handler returns to the end of the guard instead of the faulting instruction. The monitor then discards the SQLite state, starts an empty database, and rereads what remains in the nucleus ring. That is how a failed query can erase runs 1–3 in memory while run 4 reappears. On the card, the protection is different again: SQLite’s consistency depends on the card layer honoring flushes, and the simulated power-cut test checks that promise.

## What ran, and what did not

**Ran or was measured**

- A host-side concurrency test with four writers and one reader found 1,908 torn events among about 12 million. After the seal change, two runs read 24 million events with none torn.
- The integrated monitor/nucleus system ran under QEMU with KVM. The report gives concrete observations from those runs: the `differences` result, the `frames` result, the all-pages trial storing roughly 5–6 % of 111,288 events, and the 40-second refusal caused by the upload rule.
- A simulated card test ran 5,000 power losses over 34,524 changes with no lost confirmed change, and two planted-fault runs produced positive failures. Eleven malformed cards were refused.
- Stack use, the `fail()` query, run renumbering after restart, and the guarded SQLite reset were exercised in the reported examples.
- The 65 ns per page claim comes from the simulator, but the draft gives no baseline or measurement method.

**Not shown, or still proposed**

- Nothing has run on the real laptop with the real card reader. Real flush timing, real partial transfers, and the reader branch for ending a transfer in the middle are untested.
- Multi-processor behavior is not solved. The draft says runs will stop being repeatable and `differences` will then be insufficient, but it offers no replacement.
- The design alternatives in “What we decided against the plan” are decisions, not evidence from tests.
- The claim that a SQLite failure costs “only history” needs more than the trap guard: it needs a demonstration that SQLite cannot corrupt the monitor before trapping. Silent corruption and non-faulting infinite loops are not covered by the description.
- The design document is useful for rationale, but it was written before the code and should not be read as a description of what exists.

## What I would try first

I would start with the host test that produced the torn event, if it is runnable by itself. It tests the central correctness claim without requiring QEMU, a monitor, or a card. I would want to see the writer pause after reserving a slot, the ring wrap, and the reader accept a torn event before the fix.

Then I would run the short QEMU sequence in “Try it”: two tidy runs, confirm `differences` says `no rows`, then a leak run and inspect the first differing step. After that, query `frames` and try the exercise of finding the forgotten page from `events` alone. The card test is the next layer, not the first thing to debug.

The “Where to read on” path is abbreviated with an ellipsis, so I could not use it as written.

## Where I first had to guess

**“The monitor reads along from its own processor. It remembers how far it has come, copies the new events…”**

I interpreted this as the monitor polling the shared ring using an expected sequence number. But at this point I did not know how it learns that a new event exists, whether `begun` is atomic, how memory visibility is guaranteed, or what happens if it starts after a wrap. The later `begun` section answers some of this, but the normal-use trace arrives before the mechanism.

**“After copying, the reader looks at `begun` again. If the counter has moved on by a whole round meanwhile, the copy could be a mixture, and it is thrown away.”**

I guessed “a whole round” meant an advance of at least 4096 events, not merely a changed counter. I also assumed this was an ABA check. The failure section then shows that this check is not enough: a delayed writer can overwrite the slot while `begun` does not move during the copy. Before that reveal, I did not know whether this rule was meant as a complete proof or only one case. A precise comparison rule, such as “if `begun_now - begun_before >= capacity`, discard,” would have helped.

**“`guarded()` notes the stack pointer … changes the saved registers … Afterward nothing in SQLite’s memory can be trusted.”**

I interpreted this as a `setjmp`/`longjmp` implemented through the trap handler. What I could not infer is the boundary of “SQLite’s memory.” SQLite runs in the monitor’s address space. A bad pointer could damage monitor data before the trap. The draft needs to say earlier whether SQLite is confined to its blocks by construction, by page tables, or by something else, and why carefully written SQLite configuration is enough.

**“The monitor renumbers its few runs when it opens the card. From then on, the names `runs` and `events` mean both databases together.”**

I interpreted this as rewriting run IDs in the new in-memory database and presenting a union through SQLite. I had to guess how old event rows are remapped, whether any run ID has already been handed out over the network, and what prevents a re-read of the ring from duplicating events that were already saved to the card. The restart table illustrates the result, but the mechanism comes after the claim.

**“The database is copied to a memory card about once a second.”**

This sounds like a full snapshot. Later the text says “saves new rows” and “write rows to a card.” I needed the storage model earlier: full database, changed pages, or append-only rows. That distinction matters because a 71 MiB database copied every second is a very different design from a small incremental write.

**“`e.seal = number ^ e.ticks ^ e.a ^ e.b ^ kind_and_processor` … As the time is one of the fields and always differs…”**

I interpreted the seal as an inexpensive consistency check, not a cryptographic one. “Always differs” is the part I had to accept on faith. Two events can occur in the same clock tick unless the clock is guaranteed to advance per event. I needed the field widths and tick granularity to know what collision cases are actually possible.

## Unseen figures and unsupported-looking numbers

The browser screenshot `_assets/glimmung-monitor-differences.png` was not available to me. I could review only its alt text, which says the first differing step is 145. I cannot verify the visual claim or the interface layout.

Other numbers would benefit from a sentence of method: 65 nanoseconds per page, 126,824 total frames, the earlier project’s 0.07 ms flush timing, and the 40-second refusal. The 1,908 torn events and the 5,000 power-loss runs at least have associated workloads and raw lines. The post-fix “24 million, none torn” has no raw output, and the power-cut test does not state a seed or how many distinct random schedules were used.

## Two statements that seem to contradict each other

**Query silence versus continuous saving.** The draft says: “During this time it does nothing else,” referring to the two-second query limit. It also says the monitor saves to the card “about once a second, and at once when the nucleus is stopped, crashes or is replaced.” If the monitor has one loop and is inside SQLite for two seconds, it cannot both do nothing else and save immediately when the nucleus crashes. Either periodic and crash-triggered saves are suspended during a query, or they are driven asynchronously in a way the report has not described. This affects what history can be lost during a query.

**Simulated only versus host tests.** The summary says: “All of this has run in a simulated computer only (QEMU 8.2.2 with KVM).” Earlier it says: “Before it went into the kernel, the code ran on an ordinary computer.” Both can be true if “all of this” means only the integrated monitor/nucleus path, but the summary is broader than that. The scope should be stated explicitly: host tests, simulated card, QEMU integration, real laptop.

There is also a tension between “when it fails, only the history is lost” and the fact that SQLite executes in the monitor’s address space. That is not yet a contradiction because the draft may be relying on an isolation mechanism it has not explained. It is the first claim I would ask the author to make precise.
