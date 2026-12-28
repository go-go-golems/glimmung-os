"""Can one card boot Glimmung and keep the monitor's debug database?

Works on an image FILE only. It refuses block devices, so it cannot
format a real card. Needs Python 3, sfdisk, mkfs.vfat and fsck.fat.

    python3 -I scripts/04-debug-partition.py WORKDIR

1. Lay out a sparse 32 GB image with a GPT, a FAT32 boot partition and a
   raw debug partition.
2. Find the debug partition the way the monitor would have to, and refuse
   every damaged or foreign card.
3. Measure how many bytes one trace event takes in SQLite.
4. Copy events from a database in memory to one on disk in batches, kill
   the writer, and see what is left.
"""
import os
import random
import signal
import sqlite3
import stat
import struct
import subprocess
import sys
import time
import uuid
import zlib

SECTOR, BLOCK = 512, 4096
SIZE = 32_000_000_000 // BLOCK * BLOCK
ESP = uuid.UUID("c12a7328-f81f-11d2-ba4b-00a0c93ec93b")
DEBUG = uuid.UUID("23dbfd18-fb41-48e2-a1f4-08e8a1621d7f")
MARK = b"GLIMDEBUG 1\n".ljust(16, b"\0")
os.environ["PATH"] += ":/usr/sbin:/sbin"


class Refused(Exception):
    pass


def regular(path):
    if not stat.S_ISREG(os.stat(path).st_mode):
        sys.exit(path + " is not a regular file")
    return path


def run(*words, text=None):
    return subprocess.run([str(w) for w in words], input=text, text=True,
                          check=True, capture_output=True).stdout


def make(path):
    with open(path, "wb") as f:
        f.truncate(SIZE)
    regular(path)
    run("sfdisk", path, text=f"""label: gpt
start=1MiB, size=1GiB, type={ESP}, name="GLIMMUNG BOOT"
size=8GiB, type={DEBUG}, name="GLIMMUNG DEBUG"
""")
    run("mkfs.vfat", "-F", 32, "-n", "GLIMMUNG", "--offset", 2048, path,
        1 << 20)
    with open(path, "r+b") as f:
        first, last, unique = entries(f)[1][1:]
        f.seek(first * SECTOR)
        f.write(mark(unique, (last - first + 1) * SECTOR))
    return path


def mark(unique, size):
    b = MARK + unique.bytes_le + struct.pack("<Q", size)
    return (b + struct.pack("<I", zlib.crc32(b))).ljust(BLOCK, b"\0")


def entries(f):
    size = f.seek(0, 2)
    f.seek(SECTOR)
    h = f.read(SECTOR)
    if h[:8] != b"EFI PART":
        raise Refused("no GPT")
    n = struct.unpack_from("<I", h, 12)[0]
    if not 92 <= n <= SECTOR:
        raise Refused("GPT header size")
    crc = struct.unpack_from("<I", h, 16)[0]
    if zlib.crc32(h[:16] + bytes(4) + h[20:n]) != crc:
        raise Refused("GPT header checksum")
    at, count, each, crc = struct.unpack_from("<QIII", h, 72)
    if each != 128 or not 0 < count <= 128:
        raise Refused("GPT list shape")
    f.seek(at * SECTOR)
    b = f.read(count * each)
    if zlib.crc32(b) != crc:
        raise Refused("GPT list checksum")
    out = []
    for i in range(count):
        e = b[i * each:(i + 1) * each]
        if any(e[:16]):
            first, last = struct.unpack_from("<QQ", e, 32)
            if not first <= last < size // SECTOR:
                raise Refused("partition outside the card")
            out.append((uuid.UUID(bytes_le=e[:16]), first, last,
                        uuid.UUID(bytes_le=e[16:32])))
    return out


def find(path):
    """The only place the monitor may write: (first byte, length)."""
    with open(path, "rb") as f:
        parts = entries(f)
        ours = [p for p in parts if p[0] == DEBUG]
        if len(ours) != 1:
            raise Refused(f"{len(ours)} debug partitions")
        _, first, last, unique = ours[0]
        if any(p is not ours[0] and p[1] <= last and first <= p[2]
               for p in parts):
            raise Refused("partitions overlap")
        size = (last - first + 1) * SECTOR
        if first % 8 or size % BLOCK:
            raise Refused("not on whole blocks")
        f.seek(first * SECTOR)
        if f.read(BLOCK) != mark(unique, size):
            raise Refused("no mark of ours")
        return first * SECTOR, size


def patch(path, at, new):
    with open(path, "r+b") as f:
        f.seek(at)
        old = f.read(len(new))
        f.seek(at)
        f.write(new)
    return at, old


def refusals(path):
    at, size = find(path)
    print(f"debug partition at {at >> 20} MiB, {size >> 30} GiB")
    cases = {
        "mark erased": (at, bytes(BLOCK)),
        "one bit in the mark": (at + 20, b"\xff"),
        "GPT header damaged": (SECTOR + 40, b"\xff"),
        "GPT list damaged": (2 * SECTOR + 128 + 32, b"\xff"),
        "no table at all": (SECTOR, bytes(SECTOR)),
        "devloop's own card": (0, b"GLIMMUNG CARD 1\n".ljust(1024, b"\0")),
    }
    for name, (where, new) in cases.items():
        undo = patch(path, where, new)
        try:
            find(path)
            sys.exit("accepted: " + name)
        except Refused as e:
            print(f"refused  {name:22} {e}")
        patch(path, *undo)
    assert find(path) == (at, size)
    run("fsck.fat", "-n", fat_copy(path))
    print("boot partition passes fsck.fat")


def fat_copy(path):
    """fsck.fat takes no offset, so give it the partition as a file."""
    out = path + ".boot"
    run("dd", f"if={path}", f"of={out}", "bs=1M", "skip=1", "count=1024",
        "conv=sparse")
    return out


SCHEMA = """create table if not exists {}events(
  run int, seq int, t int, cpu int, thread int, event text,
  object int, request int, a int, b int,
  primary key(run, seq)) without rowid"""
KINDS = ("ready", "running", "send", "take", "reply", "block", "wake",
         "fault", "map", "alarm")


def events(run_no, first, n, rng):
    t = first * 20_000
    for seq in range(first, first + n):
        t += rng.randrange(500, 40_000)
        yield (run_no, seq, t, rng.randrange(1, 8), rng.randrange(1, 60),
               rng.choice(KINDS), rng.randrange(1, 200), seq // 5,
               rng.randrange(1 << 32), rng.randrange(1 << 16))


def bytes_per_event(work):
    path = os.path.join(work, "size.db")
    db = sqlite3.connect(path)
    db.execute("pragma page_size=4096")
    db.execute(SCHEMA.format(""))
    n = 1_000_000
    with db:
        db.executemany("insert into events values(?,?,?,?,?,?,?,?,?,?)",
                       events(1, 0, n, random.Random(1)))
    plain = os.path.getsize(path)
    db.execute("create index by_request on events(run, request)")
    db.commit()
    db.close()
    full = os.path.getsize(path)
    for what, b in (("events", plain), ("with an index on request", full)):
        print(f"{b / n:5.1f} bytes an event, {what}; "
              f"{int(0.9 * 8 * 2**30 * n / b / 1e6)} million in 90% of 8 GiB")


def writer(path, batch):
    """Live rows in memory, whole batches to the disk."""
    db = sqlite3.connect(":memory:", isolation_level=None)
    db.execute("attach ? as kept", (path,))
    db.execute("pragma kept.journal_mode=wal")
    db.execute("pragma kept.synchronous=full")
    db.execute(SCHEMA.format("main."))
    db.execute(SCHEMA.format("kept."))
    rng, seq = random.Random(2), 0
    while True:
        db.execute("begin")
        db.executemany("insert into main.events values(?,?,?,?,?,?,?,?,?,?)",
                       events(1, seq, batch, rng))
        db.execute("commit")
        db.execute("insert into kept.events select * from main.events"
                   " where run = 1 and seq >= ?", (seq,))
        seq += batch
        print(seq, flush=True)


def kills(work, rounds=100, batch=1000):
    rng = random.Random(3)
    for i in range(rounds):
        path = os.path.join(work, f"kill{i}.db")
        p = subprocess.Popen([sys.executable, "-I", __file__, "--writer",
                              path, str(batch)], stdout=subprocess.PIPE,
                             text=True)
        p.stdout.readline()
        time.sleep(rng.random() * 0.05)
        p.send_signal(signal.SIGKILL)
        said = [int(x) for x in p.stdout.read().split()]
        p.wait()
        told = max(said, default=batch)
        db = sqlite3.connect(path)
        assert db.execute("pragma integrity_check").fetchone() == ("ok",)
        n, top = db.execute("select count(*), max(seq) from events"
                            ).fetchone()
        db.close()
        assert n == top + 1 and n % batch == 0, "a torn batch"
        assert n >= told, "a confirmed batch is missing"
    print(f"{rounds} killed writers: databases whole, no torn batch, "
          "every confirmed batch present")


if __name__ == "__main__":
    if sys.argv[1] == "--writer":
        writer(sys.argv[2], int(sys.argv[3]))
    work = sys.argv[1]
    os.makedirs(work, exist_ok=True)
    refusals(make(os.path.join(work, "card.img")))
    bytes_per_event(work)
    kills(work)
