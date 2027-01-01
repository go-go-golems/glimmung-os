# Glimmung OS

An operating system for one laptop, the Framework Laptop 12, built from an empty
folder. The system is one half of the project. The other half is its explanation:
everything here is meant to be read, and to be built again by somebody who has
never written a kernel.

![The monitor's page. A kernel hangs, and the page says in which function.](handbook/pictures/09-held.png)

This is a kernel that hangs with its interrupts switched off. A second, separate
kernel on another processor has stopped it, says where it stands, and shows its
memory. It can send a new one into the running machine, two seconds after you
have saved a file.

## Try it

You need Linux on an Intel or AMD processor with KVM. On Ubuntu:

```sh
sudo apt install qemu-system-x86 ovmf clang lld llvm mtools python3 curl \
    unzip sqlite3
```

Build everything, and start it in a simulated computer:

```sh
tools/build.sh
tools/qemu.sh
```

Let the kernel write to an address that does not exist. It restarts the machine,
and the next start says which build crashed, and at which instruction:

```sh
tools/qemu.sh trial=null
```

Let it hang, and look at it in your browser. This is the picture above, after a
click on "Freeze":

```sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on trial=hang &
tools/glim open
```

Start it again with other settings, and ask what it did otherwise than before:

```sh
tools/glim again trial=tidy
tools/glim again trial=leak
tools/glim differences
tools/glim sql "select run, settings, why from runs"
```

Give the running system a service in JavaScript, and use it:

```sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on &
tools/glim services
tools/glim js 'const c = await use("counter"); await c.increment(1)'
tools/glim service counter services/counter/service.js   # change it before
tools/glim get /services/counter/docs
```

Leave the monitor away. The USB driver is a program then. A service with a setting
is kept on a card, and is still there after you have ended the simulator:

```sh
tools/make-card out/card-disk.img
DISK=out/card-disk.img KEEP=1 WAIT=600 tools/qemu.sh network=on &
tools/glim service heater tests/heater.js
tools/glim js 'const h = await use("heater"); await h.set(63)'
```

## The same on an Arm processor

The nucleus also runs on AArch64. No Arm computer is needed: the simulator imitates
one. With KVM on an Arm computer it runs on the real processor.

```sh
sudo apt install qemu-system-arm        # or: tools/aarch64/get-qemu.sh
python3 tools/aarch64/build.py
tools/aarch64/qemu.sh demo=trouble      # six programs misbehave, and are ended
tools/aarch64/qemu.sh demo=js           # JavaScript
UEFI=1 KEEP=1 WAIT=600 RUN=arm tools/aarch64/qemu.sh network=on &
RUN=arm tools/glim services             # and it answers over the network
```

| | x86-64 | AArch64 |
|---|---|---|
| Where it has run | QEMU with KVM. The Framework Laptop 12 comes next | QEMU, and with KVM on a Cortex-X925 and A725 |
| Nucleus, programs, messages, replacement, several processors | yes | yes, the same source |
| JavaScript, and services over the network | yes | yes |
| Start by the computer's firmware (UEFI) | yes | yes |
| Report of a crash after the restart | yes | yes |
| Monitor: holds, replaces, history, web page | yes | yes, the same one. A kernel that hears nothing at all needs a restart of the machine |
| USB driver, network adapter, settings on a card | yes | yes, the same programs |

[`arch/README.md`](arch/README.md) explains what a processor has to provide, and where
code for one of them belongs.

## Read it

**[The lab handbook](handbook/README.md)** builds the system step by step. You
need to know C and what a pointer is, nothing about kernels.

| Lab | Afterwards the machine can … |
|---|---|
| [1. Initial boot: loader + nucleus](handbook/01-initial-boot.md) | start our own loader and our own kernel |
| [2. Physical memory: free pages](handbook/02-physical-memory.md) | hand out memory without giving away a page that is in use |
| [3. Exceptions and crash reports](handbook/03-exceptions.md) | say what went wrong, and at which line |
| [4. Crash record across a restart](handbook/04-crash-record.md) | report a crash after the restart |
| [5. Monitor: a second kernel](handbook/05-monitor.md) | run a second kernel that watches the first |
| [6. Monitor: stop, inspect and replace the nucleus](handbook/06-stop-and-replace.md) | stop it, say where it stands, and replace it |
| [7. USB network adapter](handbook/07-usb-network.md) | find a USB network adapter and receive |
| [8. TCP/IP and HTTP](handbook/08-tcp-ip-and-http.md) | answer questions over the network |
| [9. Monitor web page](handbook/09-monitor-web-page.md) | show all of this on a page of its own |

**[The Arm handbook](handbook/aarch64/README.md)** asks the same nine questions on the
other processor, and has a chapter about [programs](handbook/aarch64/programs.md).

**The patterns** describe methods that the source uses, for looking them up:
[guarded call](docs/patterns/guarded-call.md).

**The reports** tell the same work from its end: what we believed, what corrected
it, and what we would do again.

1. [From the first instruction to memory that can be trusted](reports/01-from-the-first-instruction-to-memory-that-can-be-trusted.md)
   (labs 1 to 4)
2. [How a stopped kernel names its own line after the restart](reports/02-how-a-stopped-kernel-names-its-own-line-after-the-restart.md)
   (labs 3 and 4)
3. [A second kernel that answers over the network](reports/03-a-second-kernel-that-answers-over-the-network.md)
   (labs 5, 7 and 8)
4. [Holding, reading and replacing a running kernel](reports/04-holding-reading-and-replacing-a-running-kernel.md)
   (labs 6 and 9)
5. [What did the kernel do differently this time?](reports/05-what-did-the-kernel-do-differently-this-time.md)
   (the history in SQLite; there is no lab for it yet)
6. [Replacing a program while others wait for its answer](reports/06-replacing-a-program-while-others-wait-for-its-answer.md)
   (milestone 3: programs and messages)
7. [Changing a service while others use it](reports/07-changing-a-service-while-others-use-it.md)
   (milestone 4: HTTP and services in JavaScript)
8. [A driver that may die, and settings that may not](reports/08-a-driver-that-may-die-and-settings-that-may-not.md)
   (milestone 5, as far as a simulator can show it)
9. [An interrupt is a write to memory](reports/09-an-interrupt-is-a-write-to-memory.md)
   (milestone 5: how a device is kept from causing any interrupt)
10. [The same kernel on another processor](reports/10-the-same-kernel-on-another-processor.md)
   (x86-64 and AArch64 from one source, and a mistake that a simulator cannot show)
11. [No interrupt ever came, and it worked anyway](reports/11-no-interrupt-ever-came-and-it-worked-anyway.md)
   (USB, network and storage on AArch64, and two mistakes that only a real processor showed)
12. [Stopping a processor that only stops itself](reports/12-stopping-a-processor-that-only-stops-itself.md)
   (the monitor on AArch64: hold and replace without a message that stops a processor)

**A local web page** shows labs, reports, diaries and source side by side. Every
name in the source and in the texts is a link. The page comes from
[Marginalia](https://github.com/go-go-golems/marginalia), a program of its own:

```sh
marginalia names allow          # once: clang may read the source
marginalia serve                # then open http://127.0.0.1:8767/
```

## How it works

```mermaid
flowchart LR
    F[Firmware] -->|starts| L[Loader<br/>boot/]
    L -->|a finished system| N[Nucleus<br/>nucleus/]
    L -->|during development| M[Monitor<br/>monitor/]
    M -->|starts, watches,<br/>stops, replaces| N
    B[Your browser,<br/>tools/glim] <-->|HTTP| M
```

- The **loader** is started by the laptop's firmware. It puts a kernel into
  memory, describes the machine to it, and is gone.
- The **nucleus** is the kernel. It is going to hold only what must stay true
  even if a program stops at its very next instruction: who owns which memory,
  who may send a message to whom, which thread runs. Drivers and everything else
  will run outside of it.
- The **monitor** is a second kernel, for development. It has a processor, memory
  and a network adapter of its own, so it still answers when the nucleus does
  not. The nucleus knows nothing about it. Both kinds of start use the same file.

| Folder | What is in it |
|---|---|
| `boot/` | the loader, and what it agrees with the kernels: boot record, crash record, file format |
| [`arch/`](arch/README.md) | what only one processor has: page tables, traps, the start of another processor. One folder for x86-64, one for AArch64, and the agreement between them |
| [`lib/`](lib/README.md) | what both kernels use |
| [`nucleus/`](nucleus/README.md) | the kernel |
| `abi/` | what a program can ask of the nucleus |
| `services/` | the programs that make up the running system: `http`, the USB driver `usb`, the `store`, and the services in JavaScript |
| `programs/` | the first programs. `init` is the first one and starts the others. `demo=NAME` in the settings chooses what it shows |
| `runtimes/quickjs/` | the program `js`: a JavaScript engine, and the few functions through which a script reaches the nucleus |
| `js/` | what that program runs |
| [`monitor/`](monitor/README.md) | the second kernel: USB, network, HTTP, its page, and the history of all runs in SQLite |
| `vendor/` | code of others: [SQLite](vendor/sqlite/README.md), [QuickJS](vendor/quickjs/README.md), and the [mathematics](vendor/musl/README.md) of musl |
| [`tools/`](tools/README.md) | build it, start it, look into it |
| `tests/` | `tests/run.sh` starts whole machines in the simulator and checks what they say |
| `handbook/`, `reports/` | the labs and the reports |
| `reader/` | what the local web page knows about registers and instructions, and the readers' comments, which git ignores |
| `ttmp/` | a folder for each piece of work: design, diary with every wrong turn, tasks |

## Where it stands

28 December 2026. Everything runs in the simulator. **Nothing has run on the
laptop yet**, and there is no screen.

| Milestone | It adds | |
|---|---|---|
| M1 Bootstrap | our own start, and the record of a crash | runs in the simulator |
| M2 Monitor | watch, stop and replace the kernel from another computer | runs in the simulator |
| M3 Nucleus | separate programs, and services that can be replaced | runs in the simulator |
| M4 Programmable OS | network and JavaScript services, changed while they run | runs in the simulator |
| M5 Hardware and persistence | drivers outside of the kernel, storage, power | drivers and storage run in the simulator |
| M6 Graphical runtime | a desktop on the Blink browser engine | |
| M7 Compiler and self-hosting | the system builds itself | |

These are the milestones on x86-64. AArch64 has M1, M3, M4, the drivers and the storage of
M5, and the monitor of M2, in the simulator and under KVM on an Arm computer.

[The roadmap](ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/index.md)
explains the order. [AGENTS.md](AGENTS.md) says how we work.
