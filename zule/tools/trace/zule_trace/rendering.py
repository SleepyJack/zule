"""Render a decoded trace: as lines to read, or as JSON a viewer opens.

The lines are for reading a trace where it was captured, in the order the
scheduler reported the events, with the time of each from the trace's start.
The JSON is Chrome's trace event format, which Perfetto's web UI reads, so a
timeline needs no viewer of Zule's own: each schedule becomes a group, each
task a track within the schedules it ran in, and each execution a span on that
track, with its release marked on the same track. What belongs to the run
rather than to one schedule — the start, the switches, a fault, the cycles, and
the ticks, each a span of its processing — goes in a group of its own, which
leads the schedules.
"""

import json

from .timeline import Timeline


def _time(us: float) -> str:
    return f"{us / 1000.0:10.3f}"


def lines(timeline: Timeline, problems: bool = True) -> list[str]:
    """Return the trace as lines: a heading, every event, then what it adds up to."""
    slot_ms = timeline.slot_us / 1000.0
    drawn = [
        f"{len(timeline.moments)} events over {timeline.span_us / 1000.0:.3f} ms"
        f" · slot {slot_ms:g} ms · timebase {timeline.timebase_hz} Hz",
        "",
        f"{'ms':>10}  event",
    ]
    for moment in timeline.moments:
        what = moment.event.kind_name
        if moment.task:
            where = f" window {moment.window}" if moment.window is not None else ""
            if moment.start_slot is not None:
                where += f" (slot {moment.start_slot})"
            detail = f"{moment.task}{where}"
        else:
            detail = moment.note
        drawn.append(f"{_time(moment.us)}  {what:<16}{detail}")

    if timeline.executions:
        drawn.append("")
        drawn.append(f"{'task':<16}{'runs':>5}{'longest ms':>12}{'worst wait ms':>15}")
        for task in sorted({execution.task for execution in timeline.executions}):
            runs = [
                execution for execution in timeline.executions if execution.task == task
            ]
            durations = [
                execution.duration_us for execution in runs if execution.duration_us is not None
            ]
            waits = [
                execution.latency_us for execution in runs if execution.latency_us is not None
            ]
            longest = f"{max(durations) / 1000.0:.3f}" if durations else "-"
            worst = f"{max(waits) / 1000.0:.3f}" if waits else "-"
            drawn.append(f"{task:<16}{len(runs):>5}{longest:>12}{worst:>15}")
        unfinished = [
            execution.task for execution in timeline.executions if execution.end_us is None
        ]
        for task in unfinished:
            drawn.append(f"{task} was still running where the trace ends")

    if problems and timeline.problems:
        drawn.append("")
        for problem in timeline.problems:
            drawn.append(f"note: {problem}")
    return drawn


# Tracks of the run's group. A task's track is its ID plus one, and an ID is a
# byte, so these are above any of them.
_SCHEDULE_TRACK = 1001
_CYCLE_TRACK = 1002
_TICK_TRACK = 1003

# Events that belong to the run rather than to a task or a schedule: where they
# happened is the whole run, so they sit outside every schedule's group. The
# tick events are not among them because they are drawn as spans, a tick's
# start and end being the two ends of its processing.
_RUN_EVENTS = ("run_start", "schedule_switch", "fault")


def perfetto(timeline: Timeline) -> str:
    """Return the trace as Chrome trace event JSON, which Perfetto's UI reads."""
    events: list[dict] = []

    # Chrome's format groups threads under processes, which the UI names and
    # folds: a schedule is a group here, and a task running in it a track
    # within that group, so a run that switches schedules shows its tasks
    # under each schedule they ran in. The run's own events belong to no one
    # schedule, so they have a group of their own, which leads the others.
    processes: dict[str, int] = {}

    def process(key: str, label: str, sort: int) -> int:
        if key not in processes:
            processes[key] = len(processes) + 1
            events.append(
                {
                    "name": "process_name",
                    "ph": "M",
                    "pid": processes[key],
                    "args": {"name": label},
                }
            )
            events.append(
                {
                    "name": "process_sort_index",
                    "ph": "M",
                    "pid": processes[key],
                    "args": {"sort_index": sort},
                }
            )
        return processes[key]

    # Keyed apart from the schedules, which a schedule named "run" would meet.
    def run_group() -> int:
        return process("\0run", "run", -1)

    def schedule_group(name: str) -> int:
        return process(name, f"schedule {name}", len(processes))

    named: set[tuple[int, int]] = set()

    def track(pid: int, tid: int, name: str, sort: int) -> tuple[int, int]:
        """Name a track within a group, once, and return where it is."""
        if (pid, tid) not in named:
            named.add((pid, tid))
            events.append(
                {"name": "thread_name", "ph": "M", "pid": pid, "tid": tid, "args": {"name": name}}
            )
            events.append(
                {
                    "name": "thread_sort_index",
                    "ph": "M",
                    "pid": pid,
                    "tid": tid,
                    "args": {"sort_index": sort},
                }
            )
        return pid, tid

    def task_track(schedule: str, task_id: int, task: str) -> tuple[int, int]:
        return track(schedule_group(schedule), task_id + 1, task, task_id)

    # The run leads, and after it the schedule it began in, whether or not that
    # schedule ran a task first.
    if timeline.moments:
        run_group()
        schedule_group(timeline.moments[0].schedule)

    for execution in timeline.executions:
        pid, tid = task_track(execution.schedule, execution.task_id, execution.task)
        if execution.duration_us is None:
            # A task that never ended has no span; it is marked where it began.
            events.append(
                {
                    "name": f"{execution.task} (running at the end of the trace)",
                    "ph": "i",
                    "s": "t",
                    "ts": execution.start_us,
                    "pid": pid,
                    "tid": tid,
                }
            )
            continue
        events.append(
            {
                "name": execution.task,
                "cat": "task",
                "ph": "X",
                "ts": execution.start_us,
                "dur": execution.duration_us,
                "pid": pid,
                "tid": tid,
                "args": {
                    "schedule": execution.schedule,
                    "window": execution.window,
                    "wait_us": execution.latency_us,
                },
            }
        )

    for cycle in timeline.cycles:
        # A cycle is the beat of the run, so it is a span above the ticks it
        # is made of: it frames what happened in one turn of the schedule, and
        # the spread of their lengths is the drift of the run.
        pid, tid = track(run_group(), _CYCLE_TRACK, "cycles", 1)
        arguments = {"cycle": cycle.number, "schedule": cycle.schedule}
        # Named for its schedule, because a viewer counts by name and two
        # schedules have two cycle lengths: counting them together would
        # average a distribution that has no single shape.
        name = f"{cycle.schedule} cycle"
        if cycle.duration_us is None:
            events.append(
                {
                    "name": f"{name} (the trace ends in it)",
                    "ph": "i",
                    "s": "t",
                    "ts": cycle.start_us,
                    "pid": pid,
                    "tid": tid,
                    "args": arguments,
                }
            )
            continue
        events.append(
            {
                "name": name,
                "cat": "cycle",
                "ph": "X",
                "ts": cycle.start_us,
                "dur": cycle.duration_us,
                "pid": pid,
                "tid": tid,
                "args": arguments,
            }
        )

    for tick in timeline.ticks:
        # A tick is a span of its own, from its start to the end of the
        # scheduler's processing, which is what the two events bracket. Drawn
        # as marks they land on top of each other, since a tick's processing
        # is usually shorter than the timebase can tell.
        pid, tid = track(run_group(), _TICK_TRACK, "ticks", 2)
        if tick.duration_us is None:
            events.append(
                {
                    "name": f"tick slot {tick.slot} (the trace ends in it)",
                    "ph": "i",
                    "s": "t",
                    "ts": tick.start_us,
                    "pid": pid,
                    "tid": tid,
                }
            )
            continue
        events.append(
            {
                # Every tick shares one name, because a viewer aggregates
                # slices by name: naming each one for its slot would give
                # statistics per slot and none for the ticks as a whole. The
                # slot is an argument, where a selected tick still shows it.
                "name": "tick",
                "cat": "tick",
                "ph": "X",
                "ts": tick.start_us,
                "dur": tick.duration_us,
                "pid": pid,
                "tid": tid,
                "args": {"slot": tick.slot},
            }
        )

    for moment in timeline.moments:
        kind = moment.event.kind_name
        if kind == "release":
            # On the track of the task it released, where the span it precedes
            # is, so the wait before a run is one glance rather than two.
            pid, tid = task_track(moment.schedule, moment.event.task_id, moment.task)
            name = kind
        elif kind in _RUN_EVENTS:
            pid, tid = track(run_group(), _SCHEDULE_TRACK, "schedule", 0)
            name = f"{kind} {moment.note}".strip()
        else:
            # The ticks are drawn above, as spans rather than as marks.
            continue
        events.append(
            {
                "name": name,
                "cat": kind,
                "ph": "i",
                "s": "t",
                "ts": moment.us,
                "pid": pid,
                "tid": tid,
            }
        )
    document = {
        "traceEvents": events,
        "displayTimeUnit": "ms",
        "zule": {
            "slot_us": timeline.slot_us,
            "timebase_hz": timeline.timebase_hz,
            "problems": timeline.problems,
        },
    }
    return json.dumps(document, indent=2)
