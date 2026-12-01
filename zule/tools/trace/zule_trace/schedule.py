"""What a trace is read against: the names and windows of the schedule it ran.

A trace names tasks, windows and schedules by ID, which the schedule JSON gives
meaning to. The rules are the generated constants' own, documented with the
[configuration](../../../../doc/configuration.md#task-names-and-ids): IDs start
at zero in sorted name order, for tasks and for schedules alike, and a file
written as one cycle has a single schedule named main.

Only reading is done here, with no validation: a trace is decoded against the
schedule an application already generated its tables from, so the schedule tool
has passed on it long before. A schedule that does not match the build a trace
came from gives wrong names rather than an error, which is why IDs are of a
build; see the configuration.
"""

import json
from dataclasses import dataclass
from pathlib import Path


@dataclass(frozen=True)
class Window:
    """One window of a cycle: when it starts, and what runs in it."""

    task_id: int
    task: str
    start_slot: int
    budget_slots: int

    @property
    def end_slot(self) -> int:
        """The slot after the window's last, which may be the cycle's length."""
        return self.start_slot + self.budget_slots


@dataclass(frozen=True)
class Cycle:
    """One schedule's cycle: its length, and its windows in start order."""

    schedule_id: int
    name: str
    slots: int
    windows: tuple[Window, ...]


@dataclass(frozen=True)
class Schedule:
    """A schedule file, by the IDs a trace uses."""

    slot_us: int
    tasks: tuple[str, ...]
    cycles: tuple[Cycle, ...]

    def task(self, task_id: int) -> str:
        """Return a task's name, or a placeholder for an ID the file has not got."""
        if 0 <= task_id < len(self.tasks):
            return self.tasks[task_id]
        return f"task {task_id}"

    def cycle(self, schedule_id: int) -> Cycle | None:
        if 0 <= schedule_id < len(self.cycles):
            return self.cycles[schedule_id]
        return None

    def window(self, schedule_id: int, window_index: int) -> Window | None:
        cycle = self.cycle(schedule_id)
        if cycle is not None and 0 <= window_index < len(cycle.windows):
            return cycle.windows[window_index]
        return None


def load(path: Path) -> Schedule:
    """Read a schedule file into the names and windows a trace is read against."""
    document = json.loads(path.read_text(encoding="utf-8"))
    tasks = tuple(sorted(document["tasks"]))
    budgets = {name: document["tasks"][name]["budget_slots"] for name in tasks}
    cycles = document["schedules"] if "schedules" in document else {"main": document["cycle"]}
    read: list[Cycle] = []
    for schedule_id, name in enumerate(sorted(cycles)):
        cycle = cycles[name]
        windows = tuple(
            Window(
                task_id=tasks.index(window["task"]),
                task=window["task"],
                start_slot=window["start_slot"],
                budget_slots=budgets[window["task"]],
            )
            for window in cycle["windows"]
        )
        read.append(Cycle(schedule_id, name, cycle["slots"], windows))
    return Schedule(document["slot_us"], tasks, tuple(read))
