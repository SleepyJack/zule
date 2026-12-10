"""Read the packets a target exported from its trace.

A packet is what zule_trace_pack() writes, laid out in zule_trace.h: a sync
word, a header of little-endian words, and events of eight bytes each, with a
CRC-32 over the whole packet. Each packet stands alone, so a stream is read by
finding the next sync word, which is how a transport that loses or corrupts one
packet costs that packet alone.

Packets reach a host either as those bytes or, where they share a console with
an application's printing, as base64 on marked lines, which unwrap() takes back
to bytes; see its own description.

Reading is a pure function of the bytes: every packet that fails its CRC, or
ends short, or carries a version this does not know, is reported rather than
guessed at, since a trace that reads plausibly but wrongly is worse than one
that reports a hole.
"""

import base64
import binascii
import struct
import zlib
from dataclasses import dataclass, field
from typing import Iterator

SYNC = b"ZTRC"
VERSION = 1
HEADER_BYTES = 32
EVENT_BYTES = 8

# What marks a line of encoded packet on a console the application also prints
# to, as examples/trace/main.c writes it.
MARKER = b"ZTRC64:"

_HEADER = struct.Struct("<4sIIIIII")
_CRC = struct.Struct("<I")
_EVENT = struct.Struct("<IBBH")
_CRC_OFFSET = 28

# The kinds zule_trace_kind_t defines, by value.
KINDS = (
    "tick_start",
    "tick_end",
    "release",
    "schedule_switch",
    "task_start",
    "task_end",
    "fault",
    "run_start",
)
NO_TASK = 255


@dataclass(frozen=True)
class Event:
    """One event, as the target recorded it."""

    time_counts: int
    kind: int
    task_id: int
    detail: int

    @property
    def kind_name(self) -> str:
        return KINDS[self.kind] if self.kind < len(KINDS) else f"kind {self.kind}"

    @property
    def has_task(self) -> bool:
        """Whether the event is about a task, which is what makes detail a window."""
        return self.task_id != NO_TASK


@dataclass(frozen=True)
class Packet:
    """One packet's header and events, once its CRC has been checked."""

    version: int
    reserved: int
    slot_us: int
    timebase_hz: int
    kinds: int
    events: tuple[Event, ...]

    def records(self, kind_name: str) -> bool:
        """Whether the build that wrote this packet records a kind of event."""
        return kind_name in KINDS and (self.kinds & (1 << KINDS.index(kind_name))) != 0


@dataclass
class Reading:
    """What a stream of bytes held: its packets, and what was wrong with it."""

    packets: list[Packet] = field(default_factory=list)
    problems: list[str] = field(default_factory=list)
    # Bytes passed over because they were not the start of a sound packet.
    skipped: int = 0

    @property
    def events(self) -> list[Event]:
        return [event for packet in self.packets for event in packet.events]


def _packet_at(data: bytes, start: int) -> tuple[Packet | None, int, str | None]:
    """Read the packet at an offset: the packet, its length, and what was wrong.

    The sync word is tested first, so bytes that are not a packet are passed
    over silently however few of them are left: a stream that ends in console
    text would otherwise report a short packet for each of its last bytes.
    """
    if data[start : start + len(SYNC)] != SYNC:
        return None, 0, None
    if (len(data) - start) < HEADER_BYTES:
        return None, 0, f"a packet at byte {start} is shorter than a header"
    _, version, reserved, count, slot_us, timebase_hz, kinds = _HEADER.unpack_from(data, start)
    length = HEADER_BYTES + (count * EVENT_BYTES)
    if (len(data) - start) < length:
        return None, 0, (
            f"a packet at byte {start} says {count} events, which is "
            f"{length} bytes, and {len(data) - start} are left"
        )
    (expected,) = _CRC.unpack_from(data, start + _CRC_OFFSET)
    checked = bytearray(data[start : start + length])
    _CRC.pack_into(checked, _CRC_OFFSET, 0)
    actual = zlib.crc32(bytes(checked)) & 0xFFFFFFFF
    if actual != expected:
        return None, length, (
            f"a packet at byte {start} fails its CRC: it says {expected:#010x}, "
            f"its bytes give {actual:#010x}"
        )
    if version != VERSION:
        return None, length, f"a packet at byte {start} is version {version}, not {VERSION}"
    events = tuple(
        Event(*_EVENT.unpack_from(data, start + HEADER_BYTES + (index * EVENT_BYTES)))
        for index in range(count)
    )
    return Packet(version, reserved, slot_us, timebase_hz, kinds, events), length, None


def read(data: bytes) -> Reading:
    """Read every packet in a stream of bytes, reporting what could not be read.

    Bytes that are not a packet are skipped a byte at a time, looking for the
    next sync word, so a stream joined late or interrupted still yields the
    packets it does hold.
    """
    reading = Reading()
    at = 0
    while at < len(data):
        packet, length, problem = _packet_at(data, at)
        if problem is not None:
            reading.problems.append(problem)
        if packet is not None:
            reading.packets.append(packet)
            at += length
        elif length != 0:
            # A packet whose header read but whose contents did not: step over
            # it, since its length is known and its sync word was sound.
            at += length
        else:
            reading.skipped += 1
            at += 1
    return reading


@dataclass
class Unwrapped:
    """Packet bytes recovered from a capture, and what could not be read."""

    data: bytes
    # Marked lines the capture held, which is 0 when it was packet bytes
    # already and data is then the capture unchanged.
    lines: int = 0
    problems: list[str] = field(default_factory=list)


def unwrap(data: bytes) -> Unwrapped:
    """Take a capture back to packet bytes, whether or not it is encoded.

    A target with one console sends its packets as base64 on lines marked with
    MARKER, so that what it prints and what it exports can share a serial port
    without either spoiling the other: the encoding survives a console that
    translates newlines, and a line is a unit the host can recover whole or
    discard. A capture is then the console's log, and the lines it also holds
    are passed over.

    A capture holding no marked line is packet bytes already, and is returned
    unchanged; read() finds the packets in it either way. A marked line that is
    not sound base64, which a console that dropped or mangled bytes would give,
    costs that line's packet and is reported.
    """
    unwrapped = Unwrapped(data)
    if MARKER not in data:
        return unwrapped
    recovered = bytearray()
    for number, line in enumerate(data.split(b"\n"), start=1):
        for payload in line.split(MARKER)[1:]:
            unwrapped.lines += 1
            try:
                recovered += base64.b64decode(payload.strip(), validate=True)
            except (binascii.Error, ValueError):
                unwrapped.problems.append(f"line {number} is not sound base64")
    unwrapped.data = bytes(recovered)
    return unwrapped


def events_of(data: bytes) -> Iterator[Event]:
    """Yield the events of every sound packet, for a caller with nothing to report."""
    for packet in read(data).packets:
        yield from packet.events
