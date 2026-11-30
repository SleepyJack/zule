"""Render a decoded trace: as lines to read, or as JSON a viewer opens.

The lines are for reading a trace where it was captured, in the order the
scheduler reported the events, with the time of each from the trace's start.
The JSON is Chrome's trace event format, which Perfetto's web UI reads, so a
timeline needs no viewer of Zule's own: each task becomes a track, each
execution a span on it, and releases and faults the marks between them.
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


def perfetto(timeline: Timeline) -> str:
    """Return the trace as Chrome trace event JSON, which Perfetto's UI reads."""
    events: list[dict] = []
    tasks = sorted({execution.task_id for execution in timeline.executions})
    for task_id in tasks:
        name = next(
            execution.task
            for execution in timeline.executions
            if execution.task_id == task_id
        )
        events.append(
            {
                "name": "thread_name",
                "ph": "M",
                "pid": 1,
                "tid": task_id + 1,
                "args": {"name": name},
            }
        )
    for execution in timeline.executions:
        if execution.duration_us is None:
            # A task that never ended has no span; it is marked where it began.
            events.append(
                {
                    "name": f"{execution.task} (running at the end of the trace)",
                    "ph": "i",
                    "s": "t",
                    "ts": execution.start_us,
                    "pid": 1,
                    "tid": execution.task_id + 1,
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
                "pid": 1,
                "tid": execution.task_id + 1,
                "args": {
                    "schedule": execution.schedule,
                    "window": execution.window,
                    "wait_us": execution.latency_us,
                },
            }
        )
    for moment in timeline.moments:
        if moment.event.kind_name in ("run_start", "release", "schedule_switch", "fault"):
            events.append(
                {
                    "name": f"{moment.event.kind_name} {moment.task or moment.note}".strip(),
                    "cat": moment.event.kind_name,
                    "ph": "i",
                    "s": "g",
                    "ts": moment.us,
                    "pid": 1,
                    "tid": (moment.event.task_id + 1) if moment.event.has_task else 0,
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
