"""Command-line entry point for the trace tools."""

import argparse
import sys
from pathlib import Path

from . import packets, rendering, schedule, timeline


def _decode(args: argparse.Namespace) -> int:
    """Read the packets a target exported and render what they say."""
    try:
        unwrapped = packets.unwrap(Path(args.trace).read_bytes())
        read = packets.read(unwrapped.data)
        ran = schedule.load(Path(args.schedule))
    except (OSError, ValueError, KeyError) as error:
        print(f"{error}", file=sys.stderr)
        return 1

    for problem in unwrapped.problems + read.problems:
        print(f"{args.trace}: {problem}", file=sys.stderr)
    if read.skipped != 0:
        print(
            f"{args.trace}: {read.skipped} bytes were not part of a packet",
            file=sys.stderr,
        )
    if not read.packets:
        print(f"{args.trace}: no packet could be read", file=sys.stderr)
        return 1

    started_in = 0
    if args.started_in is not None:
        names = [cycle.name for cycle in ran.cycles]
        if args.started_in not in names:
            print(
                f"{args.schedule} has no schedule named {args.started_in}:"
                f" it has {', '.join(names)}",
                file=sys.stderr,
            )
            return 1
        started_in = names.index(args.started_in)

    decoded = timeline.build(read.packets, ran, started_in)
    if args.format == "perfetto":
        print(rendering.perfetto(decoded))
    else:
        print("\n".join(rendering.lines(decoded)))
    # Packets that could not be read leave holes in what is shown, so a caller
    # that checks the status hears about them.
    return 1 if (unwrapped.problems or read.problems) else 0


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    decode = commands.add_parser(
        "decode", help="decode a trace exported from a target against its schedule"
    )
    decode.add_argument("schedule", help="path to the JSON schedule the trace ran")
    decode.add_argument(
        "trace",
        help="path to what the application exported: the packets, or a console log"
        " holding them as marked base64 lines",
    )
    decode.add_argument(
        "--format",
        choices=("lines", "perfetto"),
        default="lines",
        help="lines to read, or Chrome trace event JSON for Perfetto's UI",
    )
    decode.add_argument(
        "--started-in",
        metavar="SCHEDULE",
        help="the schedule the run started in, by name; default the first by name,"
        " which is the one zule_run() starts without configuration",
    )
    args = parser.parse_args(argv)

    if args.command == "decode":
        return _decode(args)
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
