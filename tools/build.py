"""Configure, build, and test CMake presets of a project, from its presets file.

Each project's CMakePresets.json already lists what there is to build, so this
reads it rather than repeating the names: a preset added there is built wherever
this runs, including in CI. Presets marked hidden are the building blocks of the
others and are skipped, and a preset is tested when a test preset names it.

With --preset it builds the one preset, which is the way to work on a single
project; with none it builds every preset each project offers, which is the way
CI uses it.
"""

import argparse
import json
import subprocess
from pathlib import Path

DEBUG_INFO = Path(__file__).resolve().parent / "debug_info.cmake"


def presets(directory: Path) -> tuple[list[str], set[str]]:
    """Return a project's buildable preset names, and which of them have tests.

    A test preset says which configure preset it tests, and that is what pairs
    the two, rather than their sharing a name: a test preset named otherwise
    would be passed over, and the preset would report a pass having run no
    tests. One that leaves the name to a preset it inherits is refused, since
    following that means reading CMake's inheritance, where stating it is a
    line.
    """
    document = json.loads((directory / "CMakePresets.json").read_text(encoding="utf-8"))
    configure = [
        preset["name"]
        for preset in document.get("configurePresets", [])
        if not preset.get("hidden", False)
    ]
    tested = set()
    for preset in document.get("testPresets", []):
        if preset.get("hidden", False):
            continue
        if "configurePreset" not in preset:
            raise ValueError(f"{directory}: test preset {preset['name']} names no configure preset")
        tested.add(preset["configurePreset"])
    return configure, tested


def run(command: list[str], directory: Path) -> bool:
    """Run one step in a project directory, showing it as a shell line would."""
    print(f"\n$ cd {directory} && {' '.join(command)}", flush=True)
    return subprocess.run(command, cwd=directory, check=False).returncode == 0


def build(
    directory: Path, preset: str, *, clean: bool, fresh: bool, debug: bool, test: bool
) -> bool:
    """Configure and build one preset, then test it when it has tests to run.

    The two ways to start over are not the same thing, and neither is the other
    by halves: configuring fresh discards the configuration and keeps what was
    built, where the clean target discards what was built and keeps the
    configuration. Both together is a build from nothing without this having to
    find the build directory, which would mean resolving the inherited presets
    and the macros that name it.

    Cleaning comes after configuring because the clean target is the
    generator's, and a build directory holds no rules until it is configured.

    Debug information is a configuration, so it is cached with the rest and
    stays until the configuration is discarded, whatever configures the
    directory next, an editor included. Keeping it is what makes that
    harmless: the flag is appended, so the image a target loads does not
    change, and a build directory that has it builds what one without it does.
    """
    configure = ["cmake", "--preset", preset]
    if fresh:
        configure.append("--fresh")
    if debug:
        configure.append(f"-DCMAKE_PROJECT_TOP_LEVEL_INCLUDES={DEBUG_INFO}")
    steps = [configure]
    if clean:
        steps.append(["cmake", "--build", "--preset", preset, "--target", "clean"])
    steps.append(["cmake", "--build", "--preset", preset])
    if test:
        steps.append(["ctest", "--preset", preset])
    return all(run(command, directory) for command in steps)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "directories", nargs="+", type=Path, help="projects, each holding a CMakePresets.json"
    )
    parser.add_argument(
        "--preset", action="append", default=[], help="build only this preset; repeatable"
    )
    parser.add_argument("--no-test", action="store_true", help="configure and build only")
    parser.add_argument(
        "--clean",
        action="store_true",
        help="build the clean target first: discards what was built, keeps the configuration",
    )
    parser.add_argument(
        "--fresh",
        action="store_true",
        help="configure from scratch: discards the configuration, keeps what was built",
    )
    parser.add_argument(
        "--debug",
        action="store_true",
        help="configure with debug information, which an optimized build leaves out",
    )
    parser.add_argument(
        "--keep-going", action="store_true", help="try every preset, rather than stopping at a failure"
    )
    parser.add_argument("--list", action="store_true", help="list what would be built, and stop")
    args = parser.parse_args()

    results: list[tuple[str, bool]] = []
    for directory in args.directories:
        if not (directory / "CMakePresets.json").is_file():
            parser.error(f"no CMakePresets.json in {directory}")
        try:
            names, testable = presets(directory)
        except ValueError as error:
            parser.error(str(error))
        wanted = [name for name in names if not args.preset or name in args.preset]
        missing = sorted(set(args.preset) - set(names)) if args.preset else []
        if missing and len(args.directories) == 1:
            parser.error(f"{directory} has no preset named {', '.join(missing)}")
        for preset in wanted:
            tested = preset in testable and not args.no_test
            if args.list:
                print(f"{directory}: {preset}{' with tests' if tested else ''}")
                continue
            passed = build(
                directory,
                preset,
                clean=args.clean,
                fresh=args.fresh,
                debug=args.debug,
                test=tested,
            )
            results.append((f"{directory}: {preset}", passed))
            if not passed and not args.keep_going:
                break
        if results and not results[-1][1] and not args.keep_going:
            break

    if args.list:
        return 0
    if not results:
        parser.error("no presets selected")
    print("\nPresets:")
    for name, passed in results:
        print(f"  {'pass' if passed else 'FAIL'}  {name}")
    return 0 if all(passed for _, passed in results) else 1


if __name__ == "__main__":
    raise SystemExit(main())
