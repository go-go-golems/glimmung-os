---
Title: Keeping debug history on the card
Ticket: GLIM-MONITOR
Status: active
Topics:
    - kernel
DocType: design-doc
Intent: long-term
Owners: []
RelatedFiles:
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/scripts/04-debug-partition.py
      Note: Card layout, refusals, event size and killed writers
    - Path: repo://ttmp/2026/12/27/GLIM-NUCLEUS--what-belongs-in-the-nucleus/sources/debug-partition.txt
      Note: Recorded output
ExternalSources: []
Summary: The monitor's SQLite history can be kept on its own card partition. The missing piece is a small storage driver in C.
LastUpdated: 2026-12-28T10:59:47.270463338-05:00
WhatFor: Decide how debug history survives a reset and how the card is divided.
WhenToUse: Read before preparing a card or writing the history code.
---

# Keeping debug history on the card

## The answer first

Yes to both questions. The history can be saved, and a card can have a
partition for it.

- **Partition.** Prepare a card on the workstation with a boot partition
  and a debug partition. This takes two commands. It was tried on an image
  file, not yet on a card.
- **Saving.** The card reader and the network adapter share one USB
  controller, so the monitor can reach both. Devloop's SQLite storage
  layer fits. What is missing is a storage driver in C, since devloop's is
  written in JavaScript. I expect about 300 lines.

Until that exists, the workstation can fetch the history over HTTP.

## What is lost, and when?

| Event | In the monitor's memory | On the card | Fetched by the workstation |
|---|---|---|---|
| Nucleus hangs or restarts | kept | kept | kept |
| Monitor's database code fails | lost | kept | kept |
| Triple fault, reset, power off | lost | kept, except about the last second | kept up to the last fetch |
| Card removed or broken | kept | lost | kept |

`GET /history.db` needs no driver at all, so it comes first. The card adds
what no connected workstation is needed for, and it brings the runs of
last week along by itself.

The final event before a sudden reset is in neither. The crash record of
GLIM-BOOT covers it if the nucleus noticed the fault.

## What has to be built

| Piece | Source | Work |
|---|---|---|
| Transfers to a USB device | `kernel/xhci18.c`, already needed for the network | none |
| Storage commands: ready, sense, inquiry, capacity, read, write, flush | `js/services/card/service.js`, `js/drivers/disk.js` | rewrite in C |
| Find the partition, check that it is ours | `find()` in the experiment | rewrite in C |
| SQLite's files on numbered blocks | `user/db/vfs.c`, 435 lines | port |
| Copy new rows, remove old runs | the experiment's `writer()` | small |
| Turn the partition into a `.db` file on the workstation | `vfs_copy` in the same file shows the layout | small script |

The storage layer asks for three functions: read blocks, write blocks and
flush. While one of them waits for the card, it keeps the network going.
It must not start another SQL statement meanwhile.

## How rows get to the card

The live database is in memory, and the one on the card is attached to it.

```sql
attach 'history' as kept;
-- once a second, and at every freeze or crash
insert into kept.events
  select * from main.events where run = :run and seq > :last_saved;
```

One transaction for many rows is what makes this cheap. Devloop measured
1.38 ms for one row saved alone and 8.2 ms for a thousand rows together
on this laptop's card. Writing every event as it happens would slow the
monitor for no benefit.

Three rules come from devloop's trials, in which a simulated card lost its
power 20,000 times.

- Run `pragma wal_checkpoint(truncate)` each time the database is opened.
  Without it 200 confirmed transactions were lost.
- Keep the length of the database in two blocks, written in turn.
- Never report a refused flush as success.

One doubt remains. The reader answers a flush in 0.07 ms, and nobody knows
whether it really waits for the card. For debug history this is acceptable.

## Dividing the card

```text
 sector 0        partition table (GPT)
 1 MiB           boot        1 GiB   FAT32   loader, kernels, glimmung.cfg
 1 GiB + 1 MiB   debug       8 GiB   raw     the monitor's history
 9 GiB + 1 MiB   free                        for the storage services of M5
```

The monitor never writes to the boot partition, and nothing else writes to
the debug partition. A mistake in one cannot damage the other as long as
the monitor checks the borders on every write.

Raw blocks need no file system code in the monitor. The price is that the
workstation cannot simply open the file, which the small script solves.

### Before the first write

Writing to the wrong place would destroy somebody's card. The monitor
writes only after all of these hold.

1. The table and its checksums are correct.
2. Exactly one partition has our type number,
   `23dbfd18-fb41-48e2-a1f4-08e8a1621d7f`.
3. It lies inside the card and overlaps no other partition.
4. Its first block carries our mark, which repeats the partition's own
   number and size.

The mark is written when the card is prepared. The monitor never creates
one. A card without it is a card we do not write to.

### GPT or the older table?

Devloop's card uses the older kind (MBR), and the laptop's firmware 03.09
starts from it. GPT gives a partition a 16-byte type number of our own,
where MBR has one byte that anybody may use. That makes rule 2 meaningful.
The firmware has not been seen to start from a GPT card. The first laptop
run of GLIM-BOOT will show it. With MBR, rule 4 would have to be enough.

### Preparing a card

These are the experiment's commands with a device in place of the file.
They erase the card. Check the name with `lsblk` first.

```sh
sudo sfdisk /dev/sdX <<END
label: gpt
start=1MiB, size=1GiB, type=c12a7328-f81f-11d2-ba4b-00a0c93ec93b, name="GLIMMUNG BOOT"
size=8GiB, type=23dbfd18-fb41-48e2-a1f4-08e8a1621d7f, name="GLIMMUNG DEBUG"
END
sudo mkfs.vfat -F 32 -n GLIMMUNG /dev/sdX1
```

The mark comes after that. `tools/make-card` will do all of it, refuse a
disk that is not removable, and ask for the size as a confirmation. It is
a task of GLIM-BOOT.

Use a new card of 16 GB or more. Devloop's card is full: its three
partitions cover all of it, and the largest holds files. Making room would
mean erasing the system we compare against.

## How much fits?

The experiment stored a million invented events with the fields we expect.
One took 47 bytes, or 60 with an index that finds all events of one
request. In 90% of 8 GiB that is about 129 million events with the index.

How long that lasts depends on a rate we do not know yet. If the nucleus
recorded 10,000 events a second, the partition would fill in about three
and a half hours of running. So old runs must be thinned out. When the
partition is 90% full, reduce the oldest runs to their last 100,000 events
and keep their row in `runs`. The end of a run is the part we ask about.

```sql
runs(run, boot, build, started, ended, why_ended)
events(run, seq, t, cpu, thread, event, object, request, a, b)
```

## What the experiment showed, and what it did not

`scripts/04-debug-partition.py` in GLIM-NUCLEUS uses ordinary files.

- A 32 GB image with this layout. `fsck.fat` accepts the boot partition.
- The search finds the debug partition and refuses six other cases: an
  erased mark, a changed mark, a damaged header, a damaged list, no table,
  and devloop's own card.
- A writer that copies batches from memory to a file was killed 100 times.
  Each database was whole, no batch was torn, and no confirmed batch was
  missing.

It did not use devloop's storage layer, a card reader or a power cut. Killing
a program leaves the workstation's own write cache intact, so it is a weaker
test than losing power.
