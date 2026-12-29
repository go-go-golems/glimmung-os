# The Glimmung lab handbook

This handbook builds an operating system for one laptop, the Framework
Laptop 12, from an empty folder. Each lab adds one ability that you can see
working at its end. You write the decisive code yourself, and you break it on
purpose, because a system that you have only seen working is one that you
cannot repair.

You need to read C and know what a pointer is. You do not need to know how a
computer starts, what a page table is or how a kernel is organized. Each lab
introduces what it uses.

## Two tracks

These labs build the system for x86-64. The [Arm handbook](aarch64/README.md) has the
same nine chapter numbers for AArch64, and each chapter there links to the one here that
explains the shared idea. Begin here. Then read a chapter of both side by side, for
example [lab 3](03-when-an-instruction-fails.md) and
[its Arm version](aarch64/03-when-an-instruction-fails.md): what is different is the
processor, and what is equal is the system.

The labs here show the source as it was at the end of each lab (`git show lab-03:…`).
Since then, what depends on the processor has moved behind the headers in
[`arch/`](../arch/README.md). The Arm chapters describe the present state.

## What we are building

An operating system decides which program may use the processor, which memory
it may touch and how it reaches the devices. Ours has a small central part,
the **nucleus**. It holds only what must stay true even if a program stops at
its very next instruction: who owns which memory, who may send a message to
whom, which thread runs. Everything else, including the drivers for the
network and the screen, runs in programs outside it and can be replaced while
the machine is running.

Three pieces run on the machine, one after the other or side by side:

| Piece | What it does | Where its source is |
|---|---|---|
| Loader | The firmware starts it. It puts the others into memory and disappears. | `boot/` |
| Nucleus | The kernel of the finished system. | `nucleus/` |
| Monitor | A second, separate kernel for development. It watches the nucleus, stops it and starts a new one. The finished system leaves it out. | `monitor/`, from lab 5 on |

Our earlier attempt at such a system is called *devloop* in these texts. It
ran on the laptop for some days and taught us most of what these labs warn
about. You do not need it.

## The labs

| Lab | Afterwards the machine can … |
|---|---|
| [1. Initial boot: loader + nucleus](01-initial-boot.md) | start our own loader and our own kernel |
| [2. Which memory is free?](02-which-memory-is-free.md) | hand out memory without giving away a page that is in use |
| [3. When an instruction fails](03-when-an-instruction-fails.md) | say what went wrong and at which line, instead of restarting silently |
| [4. A record that survives](04-a-record-that-survives.md) | report a crash after the restart |
| [5. Two kernels in one machine](05-two-kernels.md) | run a second kernel that watches the first |
| [6. When a kernel hangs](06-when-a-kernel-hangs.md) | stop a kernel that hangs, say where, and replace it without a restart |
| [7. The first frame from outside](07-the-first-frame.md) | find a USB network adapter and show what arrives there |
| [8. Ask from another computer](08-ask-from-another-computer.md) | say over the network where the nucleus stands, and exchange it while it runs |
| [9. Watch in the browser](09-watch-in-the-browser.md) | show all of this on a page that lies inside of the monitor |

## How to work through a lab

Every lab has the same parts:

1. **What you will see.** The output at the end. Come back to it when you are
   lost.
2. **What you need to know**, with one example that goes all the way through.
3. **Building it**, in steps. After each step there is something to run.
4. **Try it.** Write down what you expect *before* you run the command. A wrong
   expectation is the most useful thing that a lab can give you.
5. **Questions**, with answers at the end.
6. **How we know.** What was measured, what was read, what is a guess.

Prepare a folder for each lab:

```sh
tools/lab 3 ../my-lab-3
```

It contains the source as lab 2 has left it. The new headers, tests and tools of
lab 3 are there already. The command ends with a list of the files that you
write, and how many lines we needed.

**Begin with the headers.** They are the agreement between the parts: names,
arguments, layouts of structures, and who may call what. The text of a lab
explains how things work and why. It gives a value only where no header has it.

Our finished state of lab 3 has the name `lab-03` in git. Compare when you are
done, or when you are stuck:

```sh
git show lab-03:arch/x86_64/traps.c
```

## Tools

The labs run in a simulated computer, QEMU, on Linux. What to install, and how
to check that it works, is at the beginning of
[lab 1](01-initial-boot.md#before-you-start). Our runs used QEMU 8.2.2 and
clang 18.1.3.

| Command | What it does |
|---|---|
| `tools/lab` | prepares a folder for a lab |
| `tools/build.sh` | builds everything into `out/` |
| `tools/qemu.sh` | starts it in the simulator and shows the log |
| `tools/ask-qemu` | looks into a simulated machine that is still there |
| `tools/glim` | asks a running machine over the network, from lab 8 on |
| `tests/run.sh` | runs every check of every lab so far |

`tools/careful.sh` limits memory and processor time on the computer that we
work on. You can leave it out.
