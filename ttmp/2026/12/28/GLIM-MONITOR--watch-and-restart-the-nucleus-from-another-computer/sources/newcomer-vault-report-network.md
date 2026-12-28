**What problem it solves**

The nucleus can hang with interrupts off, so no code inside it can answer a network request. The monitor is a second, smaller kernel on CPU 0 with its own memory and page tables. It launches the nucleus on the remaining CPUs, keeps its own memory out of the nucleus’s mappings, polls USB and the network, and answers an HTTP request by reading the nucleus’s stack and page tables. It does not depend on nucleus code still running.

**One request**

`glim freeze` opens a TCP connection, sends a request, and the monitor checks Ethernet/IP/TCP, the `Glimmung-Key` header, stops the nucleus’s processor, walks its stack, resolves the addresses to names, and writes JSON. The table shows the full exchange: SYN, SYN-ACK, ACK, POST, 675-byte response with FIN, then the closing ACKs. The monitor’s own work is reported as 35 µs; most of the 4.1 ms is attributed to QEMU’s network timing.

**One failure**

With `lose=7`, the first `GET /nucleus` is dropped. Nothing follows it, so the receiver cannot signal a gap; the client waits 1.35 s and retries. Later a data segment is dropped. The receiver sends repeated ACKs for the missing byte number, and after enough repeats the monitor retransmits from the last confirmed byte, resending everything after the gap. That costs about a millisecond, not 1.35 seconds.

**What ran and what did not**

According to the report, these ran under QEMU/KVM: monitor startup, APIC wake-up, page-table separation, USB/xHCI enumeration, HTTP, `freeze`, USB reset, packet-loss tests, the clock measurement, and plug removal detection. The report itself says nothing ran on the laptop. Still untested there: real cable/network timing, USB 3 hubs, a controller put to sleep by firmware, IOMMU restrictions, and the nucleus’s device-exclusion list. The `ping` path is explicitly unexecuted. The two-upload test is described, but its result is not given.

**Where I first had to guess**

- `"processor 1 of the nucleus: held"` — “held” is not defined at the point it appears. I guessed the monitor had paused the CPU; only later does the text say it “stopped the nucleus’s processor,” and the mechanism is deferred to another report. Define “held” beside the sample output.
- `"It knows where the nucleus's page tables are, because it has built them."` — This conflicts with the earlier statement that the nucleus changes its own page tables. I had to guess the timeline: monitor builds the initial tables, nucleus later modifies them, monitor reads the current tables without loading them. State that.
- `"All places still have a 1 from the first round, so the controller again stops exactly where we have stopped."` — I could not tell which old marks remain and which were overwritten when the ring wraps. My interpretation is that the producer flips the mark on wrap and writes new entries with the new value; the controller walks until it reaches an old entry with the previous value. The text should say that directly.
- `"And the two events that came back"` — Three orders are shown, but only two events. I had to guess that the first order does not produce an event.
- `"I expect 7301, thirteen times"` and `"the same three times more"` — I had to infer duplicate ACKs and fast retransmit. Explain why thirteen ACKs appear and what “three times more” means before showing the sequence.

**Contradictions and overclaims**

- `"Everything here ran in a simulated computer"` contradicts `"The monitor can answer ping. This code has never been executed."` Change the first to the narrower claim: all reported results except the ping path ran in QEMU.
- `"It also closes every connection after one answer"` and `"FIN ... is already in the frame with the answer"` are true for the single-frame `freeze` response, but the nucleus file is `"28,680 bytes in 20 messages."` Only single-message responses close that way; qualify it.
- `"The monitor has no clock"` sits beside `"once a second"` and `"20 seconds after the upload had begun."` It has no wall clock, but it clearly uses the processor tick counter for timeouts. Say that.
- `"The file was complete and identical in all three attempts"` does not name the three attempts. They appear to be normal, `lose=7`, and `lose=3`, but that should be explicit.
- `"sending one had not ended after 12 s"` is not a completion result. It says the upload was slow, not whether it finished correctly.
- `"A new test sends two uploads at once"` reports no result. Treat the 40-second fix as implemented-but-unreported until the test outcome is shown.
- `"the nucleus wrote into it, ended normally, and nobody noticed"` and `"ten quiet seconds are normal on a bad network"` are stronger than the evidence shown. Give the specific observation or narrow the wording.

**What I would try first**

Run the documented `monitor=on trial=hang` case and `tools/glim freeze`; confirm the build number and the `held` line. Then run with `PROCESSORS=1` and see what the monitor says when it has no nucleus CPU. After that, run `lose=3`, fetch `out/back.elf`, and compare it with `out/card/nucleus.elf`. Leave the USB timing and QEMU 1 ms timer experiment for after those three checks.

<summary>
This turn: Reviewed the monitor report for a C-only newcomer, tracing the request/failure and listing gaps, contradictions, and first checks.
Session so far: First response; no code or ticket changes.
Issues: “Held,” page-table ownership, USB ring wrap, and event/ACK counts need earlier explanation; several evidence claims are broader than shown.
Next steps: Clarify those passages, name the three loss attempts, and report the two-upload test result.
</summary>
