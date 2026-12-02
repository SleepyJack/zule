"""Turn a trace's events into what ran when, against the schedule it ran.

Timestamps are timebase counts that wrap every 2^32, so time is measured from
the trace's first event by the difference between each event and the one before
it, which is right across a wrap and does not pretend to know when the run
began.

An event names a task and a window, not a schedule: the window index is into
whichever schedule was active. A run records which schedule it started in, and
a switch records each change after that, so a trace that holds its run start
needs nothing told to it; one that does not, because the build does not record
that event or because the ring has overwritten it, takes the schedule it is
given, defaulting to the first by name, which is the one zule_run() starts
without configuration.
"""

from dataclasses import dataclass, field

from .packets import Event, Packet
from .schedule import Schedule

# zule_result_t, in its declared order; see zule.h. Values are appended there,
# so an unknown one is reported as a number rather than guessed at.
RESULTS = (
    "OK",
    "NOT_INITIALIZED",
    "INVALID_SCHEDULE",
    "DISPATCH_MISSED",
    "EXECUTION_OVERRUN",
    "PORT_ERROR",
    "ALREADY_RUNNING",
    "INVALID_CONFIG",
    "TICK_TIMING",
    "TERMINATED",
)


def result_name(reason: int) -> str:
    return RESULTS[reason] if reason < len(RESULTS) else f"result {reason}"


@dataclass(frozen=True)
class Moment:
    """One event, placed in time and against the schedule."""

    us: float
    event: Event
    schedule: str
    task: str
    # The window the event is in, where its kind has one.
    window: int | None
    start_slot: int | None
    # What the event says besides its task: a slot, a schedule, or a reason.
    note: str


@dataclass(frozen=True)
class Execution:
    """One task's run, from its start to its end, with the wait before it."""

    task: str
    task_id: int
    schedule: str
    window: int | None
    start_us: float
    # None for a task that started and never ended, which a fault can leave.
    end_us: float | None
    released_us: float | None

    @property
    def duration_us(self) -> float | None:
        return None if self.end_us is None else (self.end_us - self.start_us)

    @property
    def latency_us(self) -> float | None:
        return None if self.released_us is None else (self.start_us - self.released_us)


@dataclass(frozen=True)
class Tick:
    """One tick, from its start to the end of its processing."""

    slot: int
    start_us: float
    # None for the tick a fault ended, which never reported its end.
    end_us: float | None

    @property
    def duration_us(self) -> float | None:
        return None if self.end_us is None else (self.end_us - self.start_us)


@dataclass(frozen=True)
class Cycle:
    """One cycle of a schedule, from one slot 0 to the next.

    Numbered within the trace rather than by the scheduler's own count, which
    no event carries: a trace that joined a run late has not seen the cycles
    before it.
    """

    number: int
    schedule: str
    start_us: float
    # None for the cycle the trace ends in, which never reached its next slot 0.
    end_us: float | None

    @property
    def duration_us(self) -> float | None:
        return None if self.end_us is None else (self.end_us - self.start_us)


@dataclass
class Timeline:
    """What a trace says, ready to render."""

    slot_us: int
    timebase_hz: int
    moments: list[Moment] = field(default_factory=list)
    executions: list[Execution] = field(default_factory=list)
    ticks: list[Tick] = field(default_factory=list)
    cycles: list[Cycle] = field(default_factory=list)
    problems: list[str] = field(default_factory=list)

    @property
    def span_us(self) -> float:
        return self.moments[-1].us if self.moments else 0.0


def build(packets: list[Packet], schedule: Schedule, started_in: int = 0) -> Timeline:
    """Place a trace's events in time and pair the task starts with their ends."""
    events = [event for packet in packets for event in packet.events]
    slot_us = packets[0].slot_us if packets else schedule.slot_us
    timebase_hz = packets[0].timebase_hz if packets else 0
    timeline = Timeline(slot_us=slot_us, timebase_hz=timebase_hz)
    if timebase_hz == 0:
        timeline.problems.append("the packets give no timebase frequency, so times are counts")
    for packet in packets[1:]:
        if (packet.slot_us, packet.timebase_hz) != (slot_us, timebase_hz):
            timeline.problems.append("packets disagree about the slot length or the timebase")
            break

    # Until the trace says otherwise, the schedule the caller named.
    cycle = schedule.cycle(started_in)
    assumed = cycle.name if cycle is not None else f"schedule {started_in}"
    active = assumed
    active_id = started_in
    told = False

    counts = 0
    previous: int | None = None
    # The last release and start seen for each task, to pair with what follows.
    released: dict[int, float] = {}
    running: dict[int, Execution] = {}
    # The tick being processed, which its end closes. A tick's processing is
    # what the scheduler did before the application ran, so it is a span like
    # an execution rather than two marks.
    ticking: Tick | None = None
    # Where the cycle in progress began, which the next slot 0 closes. Only a
    # tick start says where a cycle begins, so a build that does not record
    # ticks has no cycles here rather than inferred ones.
    cycle_started_us: float | None = None

    for event in events:
        if previous is not None:
            counts += (event.time_counts - previous) & 0xFFFFFFFF
        previous = event.time_counts
        us = (counts * 1000000.0 / timebase_hz) if timebase_hz != 0 else float(counts)

        window = None
        start_slot = None
        note = ""
        task = schedule.task(event.task_id) if event.has_task else ""
        if event.has_task:
            window = event.detail
            placed = schedule.window(active_id, window)
            if placed is None:
                timeline.problems.append(
                    f"window {window} is not in schedule {active}, so the schedule may be"
                    " the wrong one for this trace"
                )
            else:
                start_slot = placed.start_slot
                if placed.task_id != event.task_id:
                    timeline.problems.append(
                        f"window {window} of {active} runs {placed.task}, and the trace"
                        f" says {task}"
                    )
        elif event.kind_name in ("schedule_switch", "run_start"):
            switched = schedule.cycle(event.detail)
            active_id = event.detail
            active = switched.name if switched is not None else f"schedule {event.detail}"
            note = active
            if event.kind_name == "run_start":
                if not told and (event.detail != started_in):
                    timeline.problems.append(
                        f"the run started in {active}, and was read against {assumed}"
                    )
                told = True
        elif event.kind_name == "fault":
            note = result_name(event.detail)
        elif event.kind_name == "tick_start":
            note = f"slot {event.detail}"
        else:
            note = ""

        timeline.moments.append(
            Moment(us, event, active, task, window, start_slot, note)
        )

        if event.kind_name == "tick_start":
            if ticking is not None:
                timeline.ticks.append(ticking)
            ticking = Tick(slot=event.detail, start_us=us, end_us=None)
            if event.detail == 0:
                if cycle_started_us is not None:
                    # The schedule is read as the cycle closes, because a
                    # switch is reported after the tick start of the cycle it
                    # takes effect in: until then, active is the schedule the
                    # cycle ending here ran under.
                    timeline.cycles.append(
                        Cycle(
                            number=len(timeline.cycles) + 1,
                            schedule=active,
                            start_us=cycle_started_us,
                            end_us=us,
                        )
                    )
                cycle_started_us = us
        elif event.kind_name == "tick_end":
            if ticking is None:
                timeline.problems.append("a tick ended without a start in the trace")
            else:
                timeline.ticks.append(Tick(ticking.slot, ticking.start_us, us))
                ticking = None
        elif event.kind_name == "release":
            released[event.task_id] = us
        elif event.kind_name == "task_start":
            running[event.task_id] = Execution(
                task=task,
                task_id=event.task_id,
                schedule=active,
                window=window,
                start_us=us,
                end_us=None,
                released_us=released.pop(event.task_id, None),
            )
        elif event.kind_name == "task_end":
            started = running.pop(event.task_id, None)
            if started is None:
                timeline.problems.append(f"{task} ended without a start in the trace")
            else:
                timeline.executions.append(
                    Execution(
                        task=started.task,
                        task_id=started.task_id,
                        schedule=started.schedule,
                        window=started.window,
                        start_us=started.start_us,
                        end_us=us,
                        released_us=started.released_us,
                    )
                )

    # A task running, or a tick being processed, when the trace stopped, which
    # is what a fault leaves.
    for started in running.values():
        timeline.executions.append(started)
    if ticking is not None:
        timeline.ticks.append(ticking)
    if cycle_started_us is not None:
        # The cycle the trace ends in, which never reached its next slot 0.
        timeline.cycles.append(
            Cycle(
                number=len(timeline.cycles) + 1,
                schedule=active,
                start_us=cycle_started_us,
                end_us=None,
            )
        )
    timeline.executions.sort(key=lambda execution: execution.start_us)
    return timeline
