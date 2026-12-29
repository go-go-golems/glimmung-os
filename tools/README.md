# The tools

Small programs for building the system, starting it, and looking into it. Each
one says at its top how it is used. They run on Linux and can be called from any
folder.

| Tool | What it does |
|---|---|
| `build.sh` | builds the loader, both kernels and the programs into `out/`, in about three seconds. The first time it compiles SQLite and QuickJS, too, which takes a minute more |
| `qemu.sh` | starts them in a simulated computer and shows the log |
| `glim` | asks the monitor of a running machine: where does the nucleus stand? |
| `ask-qemu` | asks the simulator instead: registers, page tables, physical memory |
| `where` | says which line of the source an address belongs to |
| `make-card` | prepares a memory card for the laptop, or the same as a file |
| `read-card` | takes the monitor's history from such a card, as a file for `sqlite3` |
| `lab` | prepares a folder in which you work through a lab |
| `aarch64/build.py` | builds the nucleus, the monitor and the programs for AArch64 into `out/arm64/card/`, and what the labs need into `out/arm64/` |
| `aarch64/qemu.sh` | starts them, with the same words as `qemu.sh`. `UEFI=1` starts by firmware, and then `network=on` and `DISK` work as well |
| `aarch64/far.sh` | the Arm tests on a computer with an Arm processor, over `ssh` |
| `aarch64/run.py` | the Arm labs: 28 machines, stopped and compared with what they said |
| `aarch64/get-qemu.sh` | the simulator for Arm without being root |
| `careful.sh` | runs a command with little memory and processor time. For the computer that we work on; you can leave it out |
| `far.sh` | runs tests on another computer with more processors |
| `browser.mjs` | a browser without a window, for tests of web pages |

The tests are in `tests/`. `tests/run.sh` starts all of them, and
`tests/run.sh hang page` only these two.

## Start a machine

```sh
tools/qemu.sh                   # ends when the kernel is done
tools/qemu.sh trial=null        # words with "=" are settings for the kernels
```

These variables change what `qemu.sh` does:

| Variable | Meaning | Without it |
|---|---|---|
| `KEEP=1` | the machine stays until the time is over | it ends with the kernel |
| `WAIT` | the time, in seconds | 20 |
| `PROCESSORS`, `MEMORY` | how many, and how many MiB | 4 and 512 |
| `RUN` | a name. Machines with different names run side by side | `main` |
| `UNTIL` | end when the log says this | `end of run` |
| `DISK` | start from a card that `make-card` has made | a small disk with `out/card/` |
| `PORT` | the port that leads to the monitor | one that is free |
| `BEHIND_HUB=1` | the network adapter is behind a USB hub | directly at the controller |

The log stays in `out/run/NAME/serial.txt`.

## Look into it

A machine with a monitor answers questions:

```sh
KEEP=1 WAIT=600 PROCESSORS=3 tools/qemu.sh monitor=on trial=hang &
tools/glim freeze               # where does it hang?
tools/glim memory the_log 64    # what is in its memory?
tools/glim start                # put out/nucleus.elf into its place
tools/glim open                 # all of this in the browser
tools/glim differences          # what did this run do otherwise than the last?
tools/glim sql "select * from runs"
```

`DISK=out/my-card.img` with a file from `make-card` keeps the history from one
start of the machine to the next.

Without a monitor, the simulator can be asked. This works at every moment, even
before our first instruction, but only in the simulator:

```sh
KEEP=1 tools/qemu.sh &
tools/ask-qemu "info registers" "xp /4xg 0x1000"
```

An address in a log becomes a line with `where`. Without arguments it takes the
last log of `main`:

```sh
tools/where
```

It needs the symbols of exactly that build. `build.sh` keeps those of every build
in `out/symbols/`.

## A card for the laptop

`make-card` writes to a whole disk, and **everything on it is lost**. Look with
`lsblk` which name the card has. It refuses disks that are in use or not
removable, and you have to type the card's size before it writes.

```sh
lsblk
tools/make-card --check /dev/sdX        # only say whether it would be accepted
sudo tools/make-card /dev/sdX            # or with settings: … /dev/sdX trial=null
```

`CARD=out/arm64/card` before it makes one for an Arm computer.

## The key

`build.sh` makes up a key at its first run and keeps it in `out/key`. Whoever has
it may do everything with a machine that runs the monitor. It is not in git.
