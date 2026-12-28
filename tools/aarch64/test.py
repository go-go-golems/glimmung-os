#!/usr/bin/env python3
"""Offline checks. Pass a complete saved run. ACPI tables are synthetic."""
import json
from pathlib import Path
import struct
import sys
import unittest

from hostcheck import parse
from run import MODES, check_stopped, decode, outstanding, read_meta
from run import verify_serial
from walk import DIRECT, PAGE, TOP, check_span, physical, translate

SAVED = Path("out/session")


def table(name, data):
    result = bytearray(36) + data
    struct.pack_into("<4sIB", result, 0, name.encode(), len(result), 6)
    result[9] = -sum(result) % 256
    return result


class Handbook(unittest.TestCase):
    def test_companions(self):
        root = Path(__file__).resolve().parents[2] / "handbook"
        arm = root / "aarch64"
        pattern = "[0-9][0-9]-*.md"
        main = sorted(p.name for p in root.glob(pattern))
        self.assertTrue(main)
        self.assertEqual(main, sorted(p.name for p in arm.glob(pattern)))
        for name in main:
            with self.subTest(chapter=name):
                original = (root / name).read_text()
                companion = (arm / name).read_text()
                title = original.splitlines()[0].replace(": ", " · ", 1)
                self.assertEqual(companion.splitlines()[0], title)
                self.assertIn(f"](../{name})", companion)
                self.assertIn(f"]({name})", (arm / "README.md").read_text())
                for section in ("What you will see", "What you need to know",
                                "Building it", "Try it", "Questions",
                                "How we know", "Answers"):
                    self.assertIn("## " + section, companion)


class Evidence(unittest.TestCase):
    def setUp(self):
        saved = json.loads((SAVED / "manifest.json").read_text())
        self.symbols = saved["symbols"]
        self.events = (SAVED / "hang/events.bin").read_bytes()

    def test_image(self):
        live = read_meta()["symbols"]
        self.assertEqual(live["_start"], 0xffffffff80000000)
        self.assertEqual(live["__load"], 0x40080000)

    def test_transcripts(self):
        for mode in MODES:
            with self.subTest(mode=mode):
                text = (SAVED / mode / "serial.log").read_text()
                verify_serial(text, mode, self.symbols)
        bad = (SAVED / "missing/serial.log").read_text()
        with self.assertRaises(ValueError):
            verify_serial(bad + "trial memory: ran anyway", "missing",
                          self.symbols)
        with self.assertRaises(ValueError):
            verify_serial(bad, "badalias", self.symbols)

    def test_memory_and_uart(self):
        self.assertEqual(decode(self.events, self.symbols),
                         json.loads((SAVED / "hang/events.json").read_text()))
        uart = (SAVED / "hang/serial.log").read_bytes()
        self.assertEqual((SAVED / "hang/log.bin").read_bytes(),
                         struct.pack("<Q", len(uart)) + uart)

    def test_accounting(self):
        for mode in ["tidy", "leak"]:
            raw = (SAVED / mode / "events.bin").read_bytes()
            rows = decode(raw, self.symbols, mode)
            kept = outstanding(rows, self.symbols, mode)
            self.assertEqual(len(kept), int(mode == "leak"))
            rows[4]["a"] = rows[3]["a"]
            with self.assertRaisesRegex(ValueError, "duplicate take"):
                outstanding(rows, self.symbols, mode)

    def test_stopped(self):
        good = (SAVED / "hang/regs.txt").read_text()
        self.assertIn("wait_here", check_stopped(good, self.symbols))
        pc = next(iter(self.symbols["wait_sites"]))
        for bad in ["PC=0 PSTATE=3c5", "PC=" + pc + " PSTATE=5", "unknown"]:
            with self.assertRaises(ValueError):
                check_stopped(bad, self.symbols)

    def test_torn(self):
        for offset in [0, 8, 16, 24, 32, 40, 42, 88]:
            bad = bytearray(self.events)
            bad[offset] ^= 1
            with self.assertRaises(ValueError):
                decode(bad, self.symbols)
        with self.assertRaises(ValueError):
            decode(self.events[:-1], self.symbols)

    def test_valid_seal_wrong_payload(self):
        bad = bytearray(self.events)
        bad[88] ^= 1
        bad[104] ^= 1
        with self.assertRaisesRegex(ValueError, "payload"):
            decode(bad, self.symbols)


class PageTables(unittest.TestCase):
    def setUp(self):
        self.s = json.loads((SAVED / "manifest.json").read_text())["symbols"]
        self.data = (SAVED / "hang/tables.bin").read_bytes()
        self.root = physical(self.s, "tables")

    def page(self, va):
        return translate(self.data, self.root, va)

    def test_code_and_alias(self):
        pc = self.s["kernel_main"]
        pa, text = self.page(pc)
        self.assertEqual(pa, physical(self.s, "kernel_main"))
        clone, direct = self.page(DIRECT + pa)
        self.assertEqual(clone, pa)
        self.assertTrue(text & 128 and direct & 128)  # both read-only
        self.assertFalse(text & (1 << 53))
        self.assertTrue(direct & (1 << 53))  # alias must not execute
        _, data = self.page(self.s["the_events"])
        self.assertTrue(data & (1 << 53))
        self.assertFalse(data & 128)

    def test_stack_and_boundaries(self):
        self.assertIsNone(self.page(TOP))
        self.assertIsNone(self.page(TOP - 16 * PAGE - 1))
        self.assertEqual(self.page(TOP - 16 * PAGE)[0],
                         physical(self.s, "__stack_bottom"))
        # Last byte of a page, then first and last bytes of a block.
        for p in [0x401fffff, 0x40200000, 0x403fffff]:
            pa, e = self.page(DIRECT + p)
            self.assertEqual(pa, p)
            self.assertEqual(e & 3, 3 if p < 0x40200000 else 1)

    def test_exclusions_and_uart(self):
        text = (SAVED / "hang/serial.log").read_text()
        uart = int(text.split("PL011=")[1].split()[0], 16)
        dt = int(text.split("DTB block=")[1].split()[0], 16)
        self.assertIsNone(self.page(DIRECT + dt))
        self.assertIsNone(self.page(DIRECT + dt + 0x1fffff))
        pa, e = self.page(DIRECT + uart)
        self.assertEqual(pa, uart)
        self.assertEqual((e >> 2) & 7, 0)  # MAIR index zero is Device
        self.assertIsNone(self.page(DIRECT + uart + PAGE))

    def test_bounded_reads(self):
        pc = self.s["kernel_main"]
        for target in [self.root | 3, 0x9000003, 2]:
            bad = bytearray(self.data)
            struct.pack_into("<Q", bad, 511 * 8, target)
            with self.assertRaises(ValueError):
                translate(bad, self.root, pc)
        with self.assertRaises(ValueError):
            translate(self.data[:PAGE], self.root, pc)
        with self.assertRaises(ValueError):
            self.page(0x40080000)

    def test_second_page(self):
        bad = bytearray(self.data)
        va = self.s["the_events"]
        table = self.root
        for shift in (39, 30, 21):
            off = table - self.root + ((va >> shift) & 511) * 8
            table = struct.unpack_from("<Q", bad, off)[0] & ~3
        off = table - self.root + (((va + PAGE) >> 12) & 511) * 8
        bad[off + 1] ^= 16
        check_span(bad, self.s, "the_events", 1)
        with self.assertRaises(ValueError):
            check_span(bad, self.s, "the_events", 8192)


class Acpi(unittest.TestCase):
    def test_psci(self):
        for flags, conduit in [(0, None), (1, "smc"), (3, "hvc")]:
            tail = bytearray(240)
            struct.pack_into("<H", tail, 129 - 36, flags)
            fadt = parse("FACP", table("FACP", tail))
            self.assertEqual(fadt["psci"], conduit)

    def test_gic(self):
        cpu = bytearray(82)
        struct.pack_into("<BB6xII", cpu, 0, 11, len(cpu), 123, 1)
        struct.pack_into("<QQ", cpu, 60, 0xabcd0000, 0x100000202)
        dist = struct.pack("<BB6xQ4xB3x", 12, 24, 0x88000000, 3)
        region = struct.pack("<BB2xQI", 14, 16, 0x99000000, 0x40000)
        data = bytearray(8) + cpu + dist
        record = parse("APIC", table("APIC", data))
        self.assertEqual(record["gicc"][0]["gicr_base"], "0xabcd0000")
        record = parse("APIC", table("APIC", data + region))
        self.assertEqual(record["gicc"][0]["mpidr"], "0x100000202")
        self.assertNotIn("gicr_base", record["gicc"][0])
        self.assertEqual(record["gicr"][0]["length"], 0x40000)
        self.assertEqual(record["gicd"][0]["version"], 3)

    def test_gtdt_spcr_mcfg(self):
        timer = bytearray(68)
        struct.pack_into("<IIII", timer, 20, 30, 4, 27, 0)
        gtdt = parse("GTDT", table("GTDT", timer))
        self.assertEqual(gtdt["virtual_el1"]["gsi"], 27)
        uart = bytearray(44)
        struct.pack_into("<B7xQ", uart, 0, 3, 0x11110000)
        spcr = parse("SPCR", table("SPCR", uart))
        self.assertEqual(spcr["base"], "0x11110000")
        mcfg = struct.pack("<8xQHBBI", 0x100000000, 7, 32, 64, 0)
        bus = parse("MCFG", table("MCFG", mcfg))
        self.assertEqual(bus["segments"][0]["segment"], 7)

    def test_invalid(self):
        for rec in [b"\x0b\x00", b"\x0b\x03", b"\x0b\x02", b"\x0c"]:
            with self.assertRaises(ValueError):
                parse("APIC", table("APIC", bytearray(8) + rec))
        bad = table("FACP", bytearray(240))
        bad[100] ^= 1
        with self.assertRaises(ValueError):
            parse("FACP", bad)
        with self.assertRaises(ValueError):
            parse("SPCR", table("FACP", bytearray(240)))


if __name__ == "__main__":
    if len(sys.argv) > 1 and not sys.argv[1].startswith("-"):
        SAVED = Path(sys.argv.pop(1))
    if not (SAVED / "tidy/events.bin").exists():
        sys.exit("Pass a full run directory from run.py --save PATH")
    unittest.main()
