"""Run the trace example and decode what it wrote, checking the whole path.

The example records a run, faults on purpose, and writes the trace as packets;
the host tools read those packets against the same schedule and say what ran.
Checking the two halves separately would let the format drift between them, so
this runs the one into the other and checks the decoded timeline, which is what
a user of the module ends up reading.

The committed capture under examples/trace/capture/ is not compared against:
it is one recorded run, with that host's timings, kept to link to rather than
to assert on.
"""

import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
EXAMPLE = ROOT / "examples" / "trace"
SCHEDULE = EXAMPLE / "config" / "schedule.json"
TRACE_TOOLS = ROOT / "zule" / "tools" / "trace"
PROGRAM = ROOT / "build" / "examples" / "trace" / "posix" / "zule_trace"

# What the example prints, which says it faulted as intended and exported.
RUN_CONTAINS = (
    "mode_manager: startup complete, switching to operational",
    "Zule trace: control overran",
    "Zule trace: wrote ",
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


def run(command: list[str], cwd: Path) -> subprocess.CompletedProcess:
    print(f"\n$ cd {cwd} && {' '.join(command)}", flush=True)
    return subprocess.run(command, cwd=cwd, capture_output=True, text=True, check=False)


def build() -> bool:
    for command in (["cmake", "--preset", "posix"], ["cmake", "--build", "--preset", "posix"]):
        if run(command, EXAMPLE).returncode != 0:
            return False
    return True


def in_order(output: str, wanted: tuple[str, ...], problems: list[str]) -> None:
    """Add a problem for anything missing, or present but out of order."""
    at = -1
    for text in wanted:
        found = output.find(text, at + 1)
        if found < 0:
            problems.append(f"the decoded trace has no {text!r}" if at >= 0 else f"no {text!r}")
        else:
            at = found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--no-build", action="store_true", help="run what is already built")
    arguments = parser.parse_args()

    if not arguments.no_build and not build():
        print("\ntrace path: FAIL\n  the build failed")
        return 1
    if not PROGRAM.is_file():
        print(f"\ntrace path: FAIL\n  {PROGRAM} is not built")
        return 1

    problems: list[str] = []
    with tempfile.TemporaryDirectory() as directory:
        trace = Path(directory) / "trace.ztrc"
        ran = run([str(PROGRAM), str(trace)], ROOT)
        print(ran.stdout, end="")
        if ran.returncode != 0:
            problems.append(f"the example exited with status {ran.returncode}: {ran.stderr.strip()}")
        for text in RUN_CONTAINS:
            if text not in ran.stdout:
                problems.append(f"the example never printed {text!r}")
        if not trace.is_file() or trace.stat().st_size == 0:
            problems.append("the example wrote no trace")
            decoded = subprocess.CompletedProcess([], 1, "", "")
        else:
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
        print("\ntrace path: FAIL")
        for problem in problems:
            print(f"  {problem}")
        return 1
    print("\ntrace path: pass, the example's trace decoded as the run it recorded")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
