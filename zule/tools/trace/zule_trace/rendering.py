"""Render a decoded trace: as lines to read, or as JSON a viewer opens.

The lines are for reading a trace where it was captured, in the order the
scheduler reported the events, with the time of each from the trace's start.
The JSON is Chrome's trace event format, which Perfetto's web UI reads, so a
timeline needs no viewer of Zule's own: each schedule becomes a group, each
task a track within the schedules it ran in, each execution a span on that
track, and releases and faults the marks between them.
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

    # Chrome's format groups threads under processes, which the UI names and
    # folds: a schedule is the group here, and a task running in it a track
    # within that group, so a run that switches schedules shows its tasks
    # under each schedule they ran in.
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

    def track(schedule: str, task_id: int, task: str) -> tuple[int, int]:
        pid = process(schedule)
        tid = task_id + 1
        if (pid, tid) not in named:
            named.add((pid, tid))
            events.append(
                {
                    "name": "thread_name",
                    "ph": "M",
                    "pid": pid,
                    "tid": tid,
                    "args": {"name": task},
                }
            )
        return pid, tid

    # The schedule the run began in leads, whether or not it ran a task first.
    if timeline.moments:
        process(timeline.moments[0].schedule)

    for execution in timeline.executions:
        pid, tid = track(execution.schedule, execution.task_id, execution.task)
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
        if moment.event.kind_name in ("run_start", "release", "schedule_switch", "fault"):
            pid = process(moment.schedule)
            events.append(
                {
                    "name": f"{moment.event.kind_name} {moment.task or moment.note}".strip(),
                    "cat": moment.event.kind_name,
                    "ph": "i",
                    "s": "g",
                    "ts": moment.us,
                    "pid": pid,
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
