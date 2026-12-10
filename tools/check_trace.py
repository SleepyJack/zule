"""Run the trace example and decode what it exported, checking the whole path.

The example records a run, faults on purpose, and exports the trace as packets
over the console it also prints to; the host tools read those packets against
the same schedule and say what ran. Checking the two halves separately would let
the format drift between them, so this runs the one into the other and checks
the decoded timeline, which is what a user of the module ends up reading.

The console is captured as bytes, since it holds the packets as they were
packed: reading it as text would translate a carriage return inside one.

Each of the example's targets is checked the same way, so the module is held to
the same timeline on a board as on the host. How the example runs is
tools/check_examples.py's, which knows how to start a target build under QEMU.

The committed capture under examples/trace/capture/ is not compared against.
A target run is deterministic, so comparing the bytes would catch anything that
changed what the scheduler does or when — including every change to the core
that moves a cycle, which is noise rather than a finding.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

from check_examples import binary, build, command

ROOT = Path(__file__).resolve().parents[1]
EXAMPLE = "trace"
SCHEDULE = ROOT / "examples" / EXAMPLE / "config" / "schedule.json"
TRACE_TOOLS = ROOT / "zule" / "tools" / "trace"
TARGETS = ("posix", "qemu-mps2-an385")

# What the example's console is captured to, which is the trace: the export
# shares the console with the printing, as a target with one serial port must.
CONSOLE_FILE = "console.capture"

# How long a run may take. A target build runs in QEMU, which emulates the
# four tenths of a second the run lasts rather than living through it.
SECONDS = 300.0

# What the example prints, which says it faulted as intended and exported.
RUN_CONTAINS = (
    "mode_manager: startup complete, switching to operational",
    "Zule trace: control overran",
    "Zule trace: exported ",
)

# What the decoded trace has to say. Every kind the example records appears,
# in the order the run produced them, so a gap in the path shows up here.
DECODED_IN_ORDER = (
    "run_start       startup",
    "tick_start      slot 0",
    "release         mode_manager window 0 (slot 3)",
    "task_start      mode_manager window 0 (slot 3)",
    "task_end        mode_manager window 0 (slot 3)",
    "schedule_switch operational",
    "release         sense window 0 (slot 0)",
    "task_end        sense window 0 (slot 0)",
    "task_start      control window 1 (slot 2)",
    "fault           EXECUTION_OVERRUN",
)

# Lines the decoder writes when a trace does not add up, none of which this
# trace should produce.
DECODED_WITHOUT = ("note:", "may be the wrong one")


def run(
    arguments: list[str], cwd: Path, seconds: float | None = None, text: bool = True
) -> subprocess.CompletedProcess:
    print(f"\n$ cd {cwd} && {' '.join(arguments)}", flush=True)
    return subprocess.run(
        arguments, cwd=cwd, capture_output=True, text=text, check=False, timeout=seconds
    )


def in_order(output: str, wanted: tuple[str, ...], problems: list[str]) -> None:
    """Add a problem for anything missing, or present but out of order."""
    at = -1
    for text in wanted:
        found = output.find(text, at + 1)
        if found < 0:
            problems.append(f"the decoded trace has no {text!r}" if at >= 0 else f"no {text!r}")
        else:
            at = found


def check(target: str, no_build: bool) -> bool:
    """Run the example for one target, decode what it exported, and report."""
    name = f"trace path on {target}"
    if not no_build and not build(EXAMPLE, target):
        print(f"\n{name}: FAIL\n  the build failed")
        return False
    program = binary(EXAMPLE, target)
    if not program.is_file():
        print(f"\n{name}: FAIL\n  {program} is not built")
        return False

    problems: list[str] = []
    with tempfile.TemporaryDirectory() as directory:
        workspace = Path(directory)
        try:
            ran = run(command(EXAMPLE, target, None), workspace, SECONDS, text=False)
        except subprocess.TimeoutExpired:
            print(f"\n{name}: FAIL\n  did not stop within {SECONDS:g} s")
            return False
        # The console is the capture: the packets are in it as bytes, so it is
        # not echoed here — the decoded timeline below is what reads. A run
        # that exported nothing fails in the decoder, which reports that no
        # packet could be read.
        trace = workspace / CONSOLE_FILE
        trace.write_bytes(ran.stdout)
        print(f"{len(ran.stdout)} bytes of console, the packets among them")
        printed = ran.stdout.decode("utf-8", errors="replace")
        if ran.returncode != 0:
            problems.append(f"the example exited with status {ran.returncode}")
        for text in RUN_CONTAINS:
            if text not in printed:
                problems.append(f"the example never printed {text!r}")
        decoded = run(
            [
                sys.executable,
                "-m",
                "zule_trace",
                "decode",
                str(SCHEDULE),
                str(trace),
                "--started-in",
                "startup",
            ],
            TRACE_TOOLS,
        )
        print(decoded.stdout, end="")
        if decoded.returncode != 0:
            problems.append(f"decoding failed: {decoded.stderr.strip()}")
        in_order(decoded.stdout, DECODED_IN_ORDER, problems)
        for text in DECODED_WITHOUT:
            if text in decoded.stdout:
                problems.append(f"the decoded trace reports {text!r}")

    if problems:
        print(f"\n{name}: FAIL")
        for problem in problems:
            print(f"  {problem}")
        return False
    print(f"\n{name}: pass, the example's trace decoded as the run it recorded")
    return True


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--target", action="append", default=[], help="only this target; repeatable")
    parser.add_argument("--no-build", action="store_true", help="run what is already built")
    arguments = parser.parse_args()
    for target in arguments.target:
        if target not in TARGETS:
            parser.error(f"the trace example has no target {target}")
    targets = arguments.target or list(TARGETS)

    passed = True
    for target in targets:
        passed &= check(target, arguments.no_build)
    return 0 if passed else 1


if __name__ == "__main__":
    raise SystemExit(main())
