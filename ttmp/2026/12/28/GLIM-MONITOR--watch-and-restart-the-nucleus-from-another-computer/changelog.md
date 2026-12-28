# Changelog

## 2026-12-28

- Initial workspace created

## 2026-12-28

Wrote the design of the monitor, and the study of saved debug history with its own card partition. Nothing is built yet.

## 2026-12-28

Steps 1 to 3 in QEMU: the monitor starts the unchanged nucleus on another processor, holds it when it hangs and names function and line, and replaces it 100 times in half a second. Labs 5 and 6.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/arch/x86_64/launch.S — How another processor begins
- /home/manuel/code/wesen/go-go-golems/glimmung-os/lib/kernel/stop.h — The agreement for holding
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/nucleus.c — Start, hold and replace

## 2026-12-28

Step 4 in QEMU: the monitor has a USB driver for one kind of network adapter, answers over HTTP and replaces the nucleus from there. Labs 7 and 8. A changed nucleus runs 2.1 s after saving.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/net/tcp.c — Connections, and what happens when messages get lost
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/routes.c — Everything that can be asked
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/usb/xhci.h — How we talk to the controller
- /home/manuel/code/wesen/go-go-golems/glimmung-os/tools/glim — The command on the workstation

## 2026-12-28

A page for the browser at `GET /`, opened with `tools/glim open`. Lab 9.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/page/page.js — What the page asks and how it shows it
- /home/manuel/code/wesen/go-go-golems/glimmung-os/tests/page.mjs — A developer's way through the page

## 2026-12-28

Two reports are in the vault and in `reports/`: how the monitor is built, and what it does with a nucleus. Writing them showed that `freeze` restarts the machine if the nucleus has emptied its trap table. Labs 2, 6 and 8 and three comments are corrected.

## 2026-12-28

Steps 5 and 6 in QEMU: the history of every run in SQLite, asked over HTTP, with glim or on the page, and saved to a partition of the card. Before that, freeze looks at the nucleus's trap tables. Design 03 is the guide.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/lib/kernel/events.h — The events, and why they are sealed
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/history/card.c — The only place that decides where the monitor may write
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/history/history.h — What the history offers
- /home/manuel/code/wesen/go-go-golems/glimmung-os/monitor/history/save.c — Rows go to the card, and earlier runs are found there
- /home/manuel/code/wesen/go-go-golems/glimmung-os/tools/read-card — From the card to an ordinary database

## 2026-12-28

Report 05 is in the vault and in reports/. Trying its examples showed that the comparison of two large runs took too long; it takes 5 ms now. glim warns when compared runs have lost events.

### Related Files

- /home/manuel/code/wesen/go-go-golems/glimmung-os/reports/05-what-did-the-kernel-do-differently-this-time.md — How the history came about
