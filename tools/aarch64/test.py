#!/usr/bin/env python3
"""Offline checks. Pass a saved four-boot run. ACPI tables are synthetic."""
import json
from pathlib import Path
import struct
import sys
import unittest

from hostcheck import parse
from run import check_stopped, decode, outstanding, read_meta

SAVED = Path("out/session")


def table(name, data):
    result = bytearray(36) + data
    struct.pack_into("<4sIB", result, 0, name.encode(), len(result), 6)
    result[9] = -sum(result) % 256
    return result


class Evidence(unittest.TestCase):
    def setUp(self):
        saved = json.loads((SAVED / "manifest.json").read_text())
        self.symbols = saved["symbols"]
        self.events = (SAVED / "hang/events.bin").read_bytes()

    def test_image(self):
        self.assertEqual(read_meta()["symbols"]["_start"], 0x40080000)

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
            rows[7]["a"] = rows[6]["a"]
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
        for offset in [0, 8, 16, 24, 32, 40, 42, 208]:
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
