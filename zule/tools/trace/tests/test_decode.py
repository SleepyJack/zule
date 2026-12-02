"""Decoding a trace against the schedule it ran, and rendering what it says."""

import io
import json
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout
from pathlib import Path

from test_packets import FAULT, RELEASE, TASK_END, TASK_START, packet
from zule_trace import cli, packets, rendering, schedule, timeline

SWITCH = packets.KINDS.index("schedule_switch")
TICK_START = packets.KINDS.index("tick_start")
TICK_END = packets.KINDS.index("tick_end")
RUN_START = packets.KINDS.index("run_start")

# Two schedules sharing three tasks, as the modes example has. Task IDs are
# sorted task-name order: control 0, mode_manager 1, sense 2. Schedule IDs are
# sorted schedule-name order: operational 0, startup 1.
MODES = {
    "slot_us": 10000,
    "tasks": {
        "sense": {"budget_slots": 2},
        "control": {"budget_slots": 3},
        "mode_manager": {"budget_slots": 1},
    },
    "schedules": {
        "startup": {"slots": 5, "windows": [{"task": "mode_manager", "start_slot": 4}]},
        "operational": {
            "slots": 10,
            "windows": [
                {"task": "sense", "start_slot": 0},
                {"task": "control", "start_slot": 2},
                {"task": "mode_manager", "start_slot": 9},
            ],
        },
    },
}

ONE = {
    "slot_us": 1000,
    "tasks": {"only": {"budget_slots": 1}},
    "cycle": {"slots": 2, "windows": [{"task": "only", "start_slot": 0}]},
}


def written(document):
    """Write a schedule to a file and return its path, for the duration of a test."""
    directory = tempfile.TemporaryDirectory()
    path = Path(directory.name) / "schedule.json"
    path.write_text(json.dumps(document), encoding="utf-8")
    return directory, path


class ScheduleTests(unittest.TestCase):
    def test_ids_follow_sorted_name_order(self):
        keep, path = written(MODES)
        with keep:
            ran = schedule.load(path)
            self.assertEqual(ran.tasks, ("control", "mode_manager", "sense"))
            self.assertEqual([cycle.name for cycle in ran.cycles], ["operational", "startup"])
            self.assertEqual(ran.task(1), "mode_manager")
            self.assertEqual(ran.cycle(1).name, "startup")

    def test_a_single_cycle_is_the_schedule_named_main(self):
        keep, path = written(ONE)
        with keep:
            ran = schedule.load(path)
            self.assertEqual([cycle.name for cycle in ran.cycles], ["main"])
            self.assertEqual(ran.window(0, 0).task, "only")

    def test_a_window_carries_its_task_s_budget(self):
        keep, path = written(MODES)
        with keep:
            window = schedule.load(path).window(0, 1)
            self.assertEqual((window.task, window.start_slot, window.end_slot), ("control", 2, 5))

    def test_an_id_the_file_has_not_got_is_named_as_a_number(self):
        keep, path = written(ONE)
        with keep:
            ran = schedule.load(path)
            self.assertEqual(ran.task(7), "task 7")
            self.assertIsNone(ran.cycle(7))
            self.assertIsNone(ran.window(0, 7))


class TimelineTests(unittest.TestCase):
    def decode(self, events, document=MODES, started_in=0, **header):
        keep, path = written(document)
        with keep:
            read = packets.read(packet(events, **header))
            self.assertEqual(read.problems, [])
            return timeline.build(read.packets, schedule.load(path), started_in)

    def test_times_run_from_the_first_event(self):
        decoded = self.decode(
            [(1000, RELEASE, 2, 0), (1500, TASK_START, 2, 0), (3000, TASK_END, 2, 0)],
            timebase_hz=1000000,
        )
        self.assertEqual([moment.us for moment in decoded.moments], [0.0, 500.0, 2000.0])

    def test_a_timestamp_that_wraps_still_measures_forwards(self):
        decoded = self.decode(
            [(0xFFFFFF00, TASK_START, 2, 0), (0x00000100, TASK_END, 2, 0)],
            timebase_hz=1000000,
        )
        self.assertEqual(decoded.moments[1].us, 512.0)

    def test_an_execution_pairs_a_start_with_its_end_and_wait(self):
        decoded = self.decode(
            [(0, RELEASE, 2, 0), (100, TASK_START, 2, 0), (1100, TASK_END, 2, 0)],
            timebase_hz=1000000,
        )
        self.assertEqual(len(decoded.executions), 1)
        execution = decoded.executions[0]
        self.assertEqual((execution.task, execution.window), ("sense", 0))
        self.assertEqual((execution.duration_us, execution.latency_us), (1000.0, 100.0))

    def test_a_task_still_running_at_the_end_has_no_duration(self):
        decoded = self.decode([(0, TASK_START, 0, 1), (10, FAULT, packets.NO_TASK, 4)])
        self.assertEqual(len(decoded.executions), 1)
        self.assertIsNone(decoded.executions[0].duration_us)
        self.assertEqual(decoded.moments[-1].note, "EXECUTION_OVERRUN")

    def test_events_are_placed_in_the_schedule_that_is_active(self):
        decoded = self.decode(
            [
                (0, RELEASE, 1, 0),
                (10, SWITCH, packets.NO_TASK, 0),
                (20, RELEASE, 2, 0),
            ],
            started_in=1,
        )
        self.assertEqual(decoded.moments[0].schedule, "startup")
        self.assertEqual(decoded.moments[0].start_slot, 4)
        self.assertEqual(decoded.moments[1].note, "operational")
        self.assertEqual(decoded.moments[2].schedule, "operational")
        self.assertEqual(decoded.moments[2].start_slot, 0)
        self.assertEqual(decoded.problems, [])

    def test_a_run_start_says_which_schedule_a_run_began_in(self):
        """A trace that records its run start needs nothing told to it."""
        decoded = self.decode(
            [(0, RUN_START, packets.NO_TASK, 1), (10, RELEASE, 1, 0)],
            started_in=0,
        )
        self.assertEqual(decoded.moments[0].note, "startup")
        self.assertEqual(decoded.moments[1].schedule, "startup")
        self.assertEqual(decoded.moments[1].start_slot, 4)

    def test_a_run_start_that_differs_from_what_was_assumed_is_reported(self):
        decoded = self.decode([(0, RUN_START, packets.NO_TASK, 1)], started_in=0)
        self.assertEqual(
            decoded.problems, ["the run started in startup, and was read against operational"]
        )

    def test_a_run_start_that_agrees_says_nothing(self):
        decoded = self.decode([(0, RUN_START, packets.NO_TASK, 1)], started_in=1)
        self.assertEqual(decoded.problems, [])

    def test_a_switch_after_a_run_start_still_follows(self):
        decoded = self.decode(
            [
                (0, RUN_START, packets.NO_TASK, 1),
                (10, SWITCH, packets.NO_TASK, 0),
                (20, RELEASE, 2, 0),
            ],
            started_in=1,
        )
        self.assertEqual(decoded.moments[2].schedule, "operational")
        self.assertEqual(decoded.problems, [])

    def test_the_wrong_schedule_for_a_trace_is_reported(self):
        decoded = self.decode([(0, RELEASE, 2, 2)], started_in=1)
        self.assertTrue(any("may be the wrong one" in problem for problem in decoded.problems))

    def test_a_window_running_another_task_is_reported(self):
        decoded = self.decode([(0, RELEASE, 2, 1)])
        self.assertTrue(any("runs control" in problem for problem in decoded.problems))

    def test_a_tick_start_reports_its_slot(self):
        decoded = self.decode([(0, TICK_START, packets.NO_TASK, 7)])
        self.assertEqual(decoded.moments[0].note, "slot 7")

    def test_an_end_without_a_start_is_reported(self):
        decoded = self.decode([(0, TASK_END, 2, 0)])
        self.assertTrue(any("without a start" in problem for problem in decoded.problems))


class RenderingTests(unittest.TestCase):
    def decoded(self):
        keep, path = written(MODES)
        with keep:
            read = packets.read(
                packet(
                    [
                        (0, RELEASE, 2, 0),
                        (100, TASK_START, 2, 0),
                        (1100, TASK_END, 2, 0),
                        (2000, FAULT, packets.NO_TASK, 3),
                    ],
                    slot_us=10000,
                    timebase_hz=1000000,
                )
            )
            return timeline.build(read.packets, schedule.load(path), 0)

    def test_the_lines_say_what_ran_and_what_it_adds_up_to(self):
        drawn = rendering.lines(self.decoded())
        self.assertIn("4 events over 2.000 ms", drawn[0])
        self.assertIn("slot 10 ms", drawn[0])
        self.assertTrue(any("release" in line and "sense" in line for line in drawn))
        self.assertTrue(any("window 0 (slot 0)" in line for line in drawn))
        self.assertTrue(any("DISPATCH_MISSED" in line for line in drawn))
        self.assertTrue(any(line.startswith("sense") and "1.000" in line for line in drawn))

    def test_perfetto_json_is_a_span_per_execution_and_marks_between(self):
        document = json.loads(rendering.perfetto(self.decoded()))
        self.assertEqual(document["displayTimeUnit"], "ms")
        spans = [event for event in document["traceEvents"] if event["ph"] == "X"]
        self.assertEqual(len(spans), 1)
        self.assertEqual((spans[0]["name"], spans[0]["ts"], spans[0]["dur"]), ("sense", 100.0, 1000.0))
        self.assertEqual(spans[0]["args"]["schedule"], "operational")
        marks = {event["name"]: event for event in document["traceEvents"] if event["ph"] == "i"}
        self.assertIn("release", marks)
        self.assertIn("fault DISPATCH_MISSED", marks)
        # Every mark is scoped to the track it is on, not to the whole trace.
        self.assertEqual({mark["s"] for mark in marks.values()}, {"t"})
        groups = [event for event in document["traceEvents"] if event["name"] == "process_name"]
        self.assertEqual([group["args"]["name"] for group in groups], ["run", "schedule operational"])

    def test_perfetto_puts_a_release_on_the_track_of_the_task_it_released(self):
        document = json.loads(rendering.perfetto(self.decoded()))
        span = next(event for event in document["traceEvents"] if event["ph"] == "X")
        release = next(
            event for event in document["traceEvents"] if event["name"] == "release"
        )
        self.assertEqual((release["pid"], release["tid"]), (span["pid"], span["tid"]))
        self.assertLess(release["ts"], span["ts"])

    def test_perfetto_puts_the_run_s_own_events_in_a_group_of_their_own(self):
        document = json.loads(rendering.perfetto(self.decoded()))
        groups = {
            event["pid"]: event["args"]["name"]
            for event in document["traceEvents"]
            if event["name"] == "process_name"
        }
        tracks = {
            (event["pid"], event["tid"]): event["args"]["name"]
            for event in document["traceEvents"]
            if event["name"] == "thread_name"
        }
        fault = next(
            event for event in document["traceEvents"] if event["name"].startswith("fault")
        )
        self.assertEqual(tracks[(fault["pid"], fault["tid"])], "schedule")
        self.assertEqual(groups[fault["pid"]], "run")
        # The schedule's group holds the task that ran in it, and nothing else.
        span = next(event for event in document["traceEvents"] if event["ph"] == "X")
        self.assertEqual(groups[span["pid"]], "schedule operational")
        self.assertNotIn("ticks", tracks.values())

    def test_perfetto_draws_a_tick_as_a_span_of_its_processing(self):
        """A build that records ticks gets the track; one that does not has none."""
        keep, path = written(MODES)
        with keep:
            read = packets.read(
                packet(
                    [
                        (0, TICK_START, packets.NO_TASK, 3),
                        (40, TICK_END, packets.NO_TASK, 0),
                        (1000, TICK_START, packets.NO_TASK, 4),
                        (1100, TASK_START, 2, 0),
                    ],
                    timebase_hz=1000000,
                )
            )
            decoded = timeline.build(read.packets, schedule.load(path), 0)
        self.assertEqual(
            [(tick.slot, tick.start_us, tick.duration_us) for tick in decoded.ticks],
            [(3, 0.0, 40.0), (4, 1000.0, None)],
        )
        document = json.loads(rendering.perfetto(decoded))
        tracks = {
            (event["pid"], event["tid"]): event["args"]["name"]
            for event in document["traceEvents"]
            if event["name"] == "thread_name"
        }
        groups = {
            event["pid"]: event["args"]["name"]
            for event in document["traceEvents"]
            if event["name"] == "process_name"
        }
        span = next(
            event for event in document["traceEvents"] if event.get("cat") == "tick"
        )
        # Every tick shares a name, so a viewer's statistics cover them all,
        # and the slot it processed is an argument.
        self.assertEqual((span["name"], span["ts"], span["dur"]), ("tick", 0.0, 40.0))
        self.assertEqual(span["args"]["slot"], 3)
        self.assertEqual(tracks[(span["pid"], span["tid"])], "ticks")
        self.assertEqual(groups[span["pid"]], "run")
        # The tick the trace ends in has no span, so it is marked instead, and
        # no tick is left as a pair of marks on top of each other.
        marks = [
            event
            for event in document["traceEvents"]
            if event["ph"] == "i" and tracks.get((event["pid"], event["tid"])) == "ticks"
        ]
        self.assertEqual(
            [mark["name"] for mark in marks], ["tick slot 4 (the trace ends in it)"]
        )

    def test_cycles_run_from_one_slot_zero_to_the_next(self):
        """A cycle is bounded by tick starts, so only a build that records them has any."""
        keep, path = written(MODES)
        with keep:
            read = packets.read(
                packet(
                    [
                        (0, TICK_START, packets.NO_TASK, 3),
                        (1000, TICK_START, packets.NO_TASK, 0),
                        (2000, TICK_START, packets.NO_TASK, 1),
                        (3000, TICK_START, packets.NO_TASK, 0),
                        (4000, TICK_START, packets.NO_TASK, 1),
                    ],
                    timebase_hz=1000000,
                )
            )
            decoded = timeline.build(read.packets, schedule.load(path), 0)
        # Nothing before the first slot 0 is a cycle: the trace joined that one
        # part way through. The last never reaches its next slot 0.
        self.assertEqual(
            [(cycle.number, cycle.start_us, cycle.duration_us) for cycle in decoded.cycles],
            [(1, 1000.0, 2000.0), (2, 3000.0, None)],
        )

    def test_a_cycle_belongs_to_the_schedule_it_ran_under(self):
        """A switch is reported after the tick start of the cycle it begins."""
        keep, path = written(MODES)
        with keep:
            read = packets.read(
                packet(
                    [
                        (0, RUN_START, packets.NO_TASK, 1),
                        (10, TICK_START, packets.NO_TASK, 0),
                        (1000, TICK_START, packets.NO_TASK, 0),
                        (1010, SWITCH, packets.NO_TASK, 0),
                        (2000, TICK_START, packets.NO_TASK, 0),
                    ],
                    timebase_hz=1000000,
                )
            )
            decoded = timeline.build(read.packets, schedule.load(path), 1)
        self.assertEqual(
            [(cycle.number, cycle.schedule) for cycle in decoded.cycles],
            [(1, "startup"), (2, "operational"), (3, "operational")],
        )

    def test_a_trace_without_tick_events_has_no_cycles(self):
        keep, path = written(MODES)
        with keep:
            read = packets.read(packet([(0, RELEASE, 2, 0), (10, TASK_START, 2, 0)]))
            decoded = timeline.build(read.packets, schedule.load(path), 0)
        self.assertEqual(decoded.cycles, [])

    def test_perfetto_draws_a_cycle_as_a_span_above_the_ticks(self):
        keep, path = written(MODES)
        with keep:
            read = packets.read(
                packet(
                    [
                        (0, TICK_START, packets.NO_TASK, 0),
                        (5, TICK_END, packets.NO_TASK, 0),
                        (1000, TICK_START, packets.NO_TASK, 0),
                        (1005, TICK_END, packets.NO_TASK, 0),
                        (2000, TICK_START, packets.NO_TASK, 0),
                        (2005, TICK_END, packets.NO_TASK, 0),
                    ],
                    timebase_hz=1000000,
                )
            )
            decoded = timeline.build(read.packets, schedule.load(path), 0)
        document = json.loads(rendering.perfetto(decoded))
        tracks = {
            (event["pid"], event["tid"]): event["args"]["name"]
            for event in document["traceEvents"]
            if event["name"] == "thread_name"
        }
        sorting = {
            (event["pid"], event["tid"]): event["args"]["sort_index"]
            for event in document["traceEvents"]
            if event["name"] == "thread_sort_index"
        }
        spans = [event for event in document["traceEvents"] if event.get("cat") == "cycle"]
        # Cycles of one schedule share a name, so a viewer's statistics are
        # the spread of that schedule's cycle lengths.
        self.assertEqual(
            [span["name"] for span in spans], ["operational cycle", "operational cycle"]
        )
        self.assertEqual([span["dur"] for span in spans], [1000.0, 1000.0])
        self.assertEqual(spans[0]["args"], {"cycle": 1, "schedule": "operational"})
        where = (spans[0]["pid"], spans[0]["tid"])
        self.assertEqual(tracks[where], "cycles")
        ticks = next(event for event in document["traceEvents"] if event.get("cat") == "tick")
        self.assertLess(sorting[where], sorting[(ticks["pid"], ticks["tid"])])
        mark = next(event for event in document["traceEvents"] if event["ph"] == "i")
        self.assertEqual(mark["name"], "operational cycle (the trace ends in it)")

    def test_a_tick_that_ends_without_a_start_is_reported(self):
        keep, path = written(MODES)
        with keep:
            read = packets.read(packet([(0, TICK_END, packets.NO_TASK, 0)]))
            decoded = timeline.build(read.packets, schedule.load(path), 0)
        self.assertEqual(decoded.ticks, [])
        self.assertTrue(any("tick ended without a start" in note for note in decoded.problems))


class CommandTests(unittest.TestCase):
    def run_decode(self, data, document=MODES, extra=()):
        directory = tempfile.TemporaryDirectory()
        with directory:
            schedule_path = Path(directory.name) / "schedule.json"
            schedule_path.write_text(json.dumps(document), encoding="utf-8")
            trace_path = Path(directory.name) / "trace.ztrc"
            trace_path.write_bytes(data)
            with redirect_stdout(io.StringIO()), redirect_stderr(io.StringIO()):
                return cli.main(["decode", str(schedule_path), str(trace_path), *extra])

    def test_decoding_a_sound_trace_succeeds(self):
        data = packet([(0, TASK_START, 2, 0), (10, TASK_END, 2, 0)])
        self.assertEqual(self.run_decode(data), 0)

    def test_perfetto_output_is_json(self):
        data = packet([(0, TASK_START, 2, 0), (10, TASK_END, 2, 0)])
        self.assertEqual(self.run_decode(data, extra=("--format", "perfetto")), 0)

    def test_a_trace_with_a_corrupt_packet_fails(self):
        data = bytearray(packet([(0, TASK_START, 2, 0)]))
        data[32] ^= 0xFF
        self.assertEqual(self.run_decode(bytes(data)), 1)

    def test_a_trace_with_no_packet_fails(self):
        self.assertEqual(self.run_decode(b"not a trace at all"), 1)

    def test_the_schedule_a_run_started_in_can_be_named(self):
        data = packet([(0, RELEASE, 1, 0)])
        self.assertEqual(self.run_decode(data, extra=("--started-in", "startup")), 0)
        self.assertEqual(self.run_decode(data, extra=("--started-in", "nowhere")), 1)


if __name__ == "__main__":
    unittest.main()
