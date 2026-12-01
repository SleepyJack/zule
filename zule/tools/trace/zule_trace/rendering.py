"""Render a decoded trace: as lines to read, or as JSON a viewer opens.

The lines are for reading a trace where it was captured, in the order the
scheduler reported the events, with the time of each from the trace's start.
The JSON is Chrome's trace event format, which Perfetto's web UI reads, so a
timeline needs no viewer of Zule's own: each schedule becomes a group, each
task a track within the schedules it ran in, and each execution a span on that
track, with its release marked on the same track. What is about the run rather
than a task — the start, the switches, a fault — goes on a track of the
schedule's own, and the ticks, where a build records them, on another.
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


# Tracks of a schedule's group that are not a task. A task's track is its ID
# plus one, and an ID is a byte, so these are above any of them.
_SCHEDULE_TRACK = 1001
_TICK_TRACK = 1002

# Events placed on the schedule's own track: the few that are about the run
# rather than about one task.
_SCHEDULE_EVENTS = ("run_start", "schedule_switch", "fault")
_TICK_EVENTS = ("tick_start", "tick_end")


def perfetto(timeline: Timeline) -> str:
    """Return the trace as Chrome trace event JSON, which Perfetto's UI reads."""
    events: list[dict] = []

    # Chrome's format groups threads under processes, which the UI names and
    # folds: a schedule is the group here, and a task running in it a track
    # within that group, so a run that switches schedules shows its tasks
    # under each schedule they ran in. Beside the tasks, a schedule's group
    # holds a track for the run's own events and, where the build records
    # them, one for the ticks, so neither crowds a task's row.
    processes: dict[str, int] = {}

    def process(name: str) -> int:
        if name not in processes:
            processes[name] = len(processes) + 1
            events.append(
                {
                    "name": "process_name",
                    "ph": "M",
                    "pid": processes[name],
                    "args": {"name": f"schedule {name}"},
                }
            )
        return processes[name]

    named: set[tuple[int, int]] = set()

    def track(schedule: str, tid: int, name: str, sort: int) -> tuple[int, int]:
        """Name a track within a schedule's group, once, and return where it is."""
        pid = process(schedule)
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
        return track(schedule, task_id + 1, task, task_id)

    # The schedule the run began in leads, whether or not it ran a task first.
    if timeline.moments:
        process(timeline.moments[0].schedule)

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

    for moment in timeline.moments:
        kind = moment.event.kind_name
        if kind == "release":
            # On the track of the task it released, where the span it precedes
            # is, so the wait before a run is one glance rather than two.
            pid, tid = task_track(moment.schedule, moment.event.task_id, moment.task)
            name = kind
        elif kind in _SCHEDULE_EVENTS:
            pid, tid = track(moment.schedule, _SCHEDULE_TRACK, "schedule", -2)
            name = f"{kind} {moment.note}".strip()
        elif kind in _TICK_EVENTS:
            # Only a build that records ticks has this track, which is why it
            # does not crowd the common case: those events are off by default.
            pid, tid = track(moment.schedule, _TICK_TRACK, "ticks", -1)
            name = f"{kind} {moment.note}".strip()
        else:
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
