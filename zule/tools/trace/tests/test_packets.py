"""Reading packets: the layout of zule_trace.h, and what a transport does to it.

The packets here are built from that layout rather than by the code under test,
so the two agree about the format rather than about each other.
"""

import base64
import struct
import unittest
import zlib

from zule_trace import packets


def packet(events, version=1, slot_us=100, timebase_hz=1000000, kinds=0x7C, reserved=0):
    """Build a packet the way zule_trace_pack() does, from the documented layout."""
    body = bytearray(b"ZTRC")
    body += struct.pack(
        "<IIIIII", version, reserved, len(events), slot_us, timebase_hz, kinds
    )
    body += struct.pack("<I", 0)
    for time_counts, kind, task_id, detail in events:
        body += struct.pack("<IBBH", time_counts, kind, task_id, detail)
    struct.pack_into("<I", body, 28, zlib.crc32(bytes(body)) & 0xFFFFFFFF)
    return bytes(body)


RELEASE = packets.KINDS.index("release")
TASK_START = packets.KINDS.index("task_start")
TASK_END = packets.KINDS.index("task_end")
FAULT = packets.KINDS.index("fault")


class PacketTests(unittest.TestCase):
    def test_a_packet_reads_back_what_it_holds(self):
        data = packet([(10, RELEASE, 0, 1), (20, TASK_START, 0, 1)])
        read = packets.read(data)
        self.assertEqual(read.problems, [])
        self.assertEqual(read.skipped, 0)
        self.assertEqual(len(read.packets), 1)
        held = read.packets[0]
        self.assertEqual((held.version, held.slot_us, held.timebase_hz), (1, 100, 1000000))
        self.assertEqual([event.time_counts for event in held.events], [10, 20])
        self.assertEqual(read.events[1].kind_name, "task_start")
        self.assertTrue(read.events[1].has_task)

    def test_a_packet_of_no_events_is_its_header(self):
        read = packets.read(packet([]))
        self.assertEqual(len(read.packets), 1)
        self.assertEqual(read.events, [])

    def test_packets_follow_one_another(self):
        data = packet([(1, TASK_START, 0, 0)]) + packet([(2, TASK_END, 0, 0)])
        read = packets.read(data)
        self.assertEqual(read.problems, [])
        self.assertEqual(len(read.packets), 2)
        self.assertEqual([event.kind_name for event in read.events], ["task_start", "task_end"])

    def test_a_kind_the_build_records_is_reported(self):
        read = packets.read(packet([], kinds=0x7C))
        self.assertTrue(read.packets[0].records("release"))
        self.assertFalse(read.packets[0].records("tick_start"))

    def test_an_event_with_no_task_says_so(self):
        read = packets.read(packet([(1, FAULT, packets.NO_TASK, 4)]))
        self.assertFalse(read.events[0].has_task)

    def test_a_changed_byte_fails_the_crc(self):
        data = bytearray(packet([(10, TASK_START, 0, 1)]))
        data[32] ^= 0x01
        read = packets.read(bytes(data))
        self.assertEqual(read.packets, [])
        self.assertEqual(len(read.problems), 1)
        self.assertIn("fails its CRC", read.problems[0])

    def test_a_mangled_header_fails_the_crc_too(self):
        data = bytearray(packet([(10, TASK_START, 0, 1)]))
        struct.pack_into("<I", data, 16, 999)
        read = packets.read(bytes(data))
        self.assertIn("fails its CRC", read.problems[0])

    def test_a_packet_cut_short_is_reported(self):
        data = packet([(10, TASK_START, 0, 1), (20, TASK_END, 0, 1)])
        read = packets.read(data[:-4])
        self.assertEqual(read.packets, [])
        self.assertIn("says 2 events", read.problems[0])

    def test_a_version_this_does_not_know_is_refused(self):
        read = packets.read(packet([(1, TASK_START, 0, 0)], version=2))
        self.assertEqual(read.packets, [])
        self.assertIn("version 2", read.problems[0])

    def test_junk_before_a_packet_is_skipped(self):
        data = b"\x00noise, and a partial ZTR" + packet([(1, TASK_START, 0, 0)])
        read = packets.read(data)
        self.assertEqual(len(read.packets), 1)
        self.assertEqual(read.skipped, 25)

    def test_a_corrupt_packet_costs_only_itself(self):
        good = packet([(1, TASK_START, 0, 0)])
        bad = bytearray(packet([(2, TASK_END, 0, 0)]))
        bad[32] ^= 0xFF
        read = packets.read(good + bytes(bad) + good)
        self.assertEqual(len(read.packets), 2)
        self.assertEqual(len(read.problems), 1)

    def test_a_reserved_word_a_reader_does_not_know_is_kept(self):
        read = packets.read(packet([], reserved=0xABCD))
        self.assertEqual(read.packets[0].reserved, 0xABCD)

    def test_events_of_yields_the_sound_packets_events(self):
        data = packet([(1, TASK_START, 0, 0)]) + b"rubbish"
        self.assertEqual([event.time_counts for event in packets.events_of(data)], [1])

    def test_text_after_the_last_packet_is_passed_over_quietly(self):
        """A console capture ends in whatever the application printed last."""
        data = packet([(1, TASK_START, 0, 0)]) + b"Zule trace: exported 1 event\r\n"
        read = packets.read(data)
        self.assertEqual(len(read.packets), 1)
        self.assertEqual(read.problems, [])
        self.assertEqual(read.skipped, 30)


def encoded(*blocks):
    """A console log holding packets the way examples/trace/main.c writes them."""
    lines = [b"Zule trace: starting in the startup schedule"]
    lines += [packets.MARKER + base64.b64encode(block) for block in blocks]
    lines.append(b"Zule trace: exported")
    return b"\r\n".join(lines) + b"\r\n"


class EncodedCaptureTests(unittest.TestCase):
    """Packets shared with an application's printing, as marked base64 lines."""

    def test_marked_lines_come_back_as_the_bytes_they_carried(self):
        one = packet([(1, TASK_START, 0, 0)])
        two = packet([(2, TASK_END, 0, 0)])
        unwrapped = packets.unwrap(encoded(one, two))
        self.assertEqual(unwrapped.problems, [])
        self.assertEqual(unwrapped.lines, 2)
        self.assertEqual(unwrapped.data, one + two)
        self.assertEqual(len(packets.read(unwrapped.data).packets), 2)

    def test_a_capture_of_packet_bytes_is_left_as_it_is(self):
        data = packet([(1, TASK_START, 0, 0)])
        unwrapped = packets.unwrap(data)
        self.assertEqual(unwrapped.lines, 0)
        self.assertEqual(unwrapped.data, data)

    def test_a_line_a_console_mangled_costs_its_packet_and_is_reported(self):
        log = bytearray(encoded(packet([(1, TASK_START, 0, 0)]), packet([(2, TASK_END, 0, 0)])))
        at = log.index(packets.MARKER) + len(packets.MARKER)
        log[at] = ord("!")
        unwrapped = packets.unwrap(bytes(log))
        self.assertEqual(unwrapped.lines, 2)
        self.assertEqual(len(unwrapped.problems), 1)
        self.assertEqual(len(packets.read(unwrapped.data).packets), 1)

    def test_printing_that_ran_into_a_marked_line_keeps_the_packet(self):
        """An application printing without a newline leaves the marker mid-line."""
        block = packet([(3, FAULT, packets.NO_TASK, 0)])
        log = b"working... " + packets.MARKER + base64.b64encode(block) + b"\r\n"
        unwrapped = packets.unwrap(log)
        self.assertEqual(unwrapped.problems, [])
        self.assertEqual(unwrapped.data, block)


if __name__ == "__main__":
    unittest.main()
