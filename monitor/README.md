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

## How it works

With `monitor=on` in the settings, the loader starts the monitor instead of the
nucleus. The monitor takes the first processor and 256 MiB, writes a boot record
for the nucleus in which both are missing, and starts it on the second processor.
The nucleus cannot tell the difference.

After that there is one loop, at the end of [`main.c`](main.c). It has no threads
and uses no interrupts:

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

| File | What it does |
|---|---|
| `main.c` | the start, and the loop |
| `nucleus.c` | start, replace, hold and continue the nucleus |
| `look.c` | read the nucleus's memory by following its page tables |
| `routes.c` | what can be asked, and the answers |
| `pci.c` | find the USB controller |
| `usb/xhci.c`, `device.c`, `ethernet.c` | the controller, the devices at it, the network adapter |
| `net/net.c`, `tcp.c`, `http.c` | from an Ethernet frame to a request |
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
- The history of events, in a database that can be asked with SQL, is not built.
- The key is not encrypted. Use it on a cable between two computers, and on no
  other network.
- Before `freeze` it looks whether the nucleus's tables for traps are whole, and
  refuses if they are not: the interrupt would restart the machine. It cannot see
  whether the processor still uses these tables. `tools/glim start` works in
  every case.
- It finds the nucleus's log, crash record and stop word by their names,
  `the_log`, `the_crash` and `the_stop`, and takes their layout from
  [`lib/kernel/`](../lib/README.md). Nobody checks that both kernels were built
  from the same headers. After a change there, restart the machine.

## Read on

- Labs [5](../handbook/05-two-kernels.md) to
  [9](../handbook/09-watch-in-the-browser.md) build it.
- [A second kernel that answers over the network](../reports/03-a-second-kernel-that-answers-over-the-network.md)
  and [Holding, reading and replacing a running kernel](../reports/04-holding-reading-and-replacing-a-running-kernel.md)
  tell how it came about.
