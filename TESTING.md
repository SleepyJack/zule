# Testing

Zule is checked in three ways, each with its own place in the repository:

| Kind | What it shows | Where |
| --- | --- | --- |
| [Host tests](#host-tests) | Behaviour of the core, modules, ports, and schedule tool, run on the build machine. | `zule/core/tests/`, `zule/modules/tests/`, `zule/ports/<port>/tests/`, `zule/tools/schedule/tests/`, and the [examples](examples/README.md) |
| [Target tests](#target-tests) | Behaviour on a target, for now in QEMU. | `zule/ports/<port>/tests/qemu/` and `zule/tests/unit/qemu/`, with board support in `zule/tests/targets/` |
| [Static checks](#static-checks) | That Zule compiles and links cleanly for target cores, and passes static analysis, including MISRA C:2012. Nothing runs. | `zule/tests/static/` |

The commands below assume the development environment from
[CONTRIBUTING.md](CONTRIBUTING.md#setup) is active, or are run in the
development image. Builds use
[CMake presets](https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html):
each project defines its own, in its `CMakePresets.json`, and builds to
`build/` in the repository root.

## Running a check

[`tools/build.py`](tools/build.py) runs one, and is what CI invokes, so a check
runs the same way locally as it does there. Give it a project, and a preset
when you want one of several:

```sh
python tools/build.py zule/tests/unit/host                    # every preset it offers
python tools/build.py --preset sanitize zule/tests/unit/host  # one of them
python tools/build.py --list zule/tests/static                # what it would build
python tools/build.py --clean zule/tests/static               # rebuild what was built
```

It reads the project's presets file, skips the presets marked hidden, which are
the bases the others inherit, and for each one runs what you would run by hand:

```sh
cd zule/tests/unit/host
cmake --preset tests
cmake --build --preset tests
ctest --preset tests
```

Nothing is hidden by that, so a preset works in an editor or a debugger the
same way; `--clean` and `--fresh` are there because the two ways to start over
differ, the first discarding what was built and the second the configuration.
`--debug` adds the line tables and macro definitions an optimized build leaves
out, which are what tell a debugger the source line a halted program is on and
what its configuration macros expanded to; it is cached with the rest of the
configuration and stays until that is discarded, and because the flag is only
appended, the optimization level, `NDEBUG` and the image a target loads do not
change.
The sections below name the project each check lives in.

## Host tests

### Unit tests

```sh
python tools/build.py zule/tests/unit/host
```

[`zule/tests/unit/host/`](zule/tests/unit/host) is a project of its own, like the target
test projects: it adds Zule as a subdirectory the way an application would,
then adds the tests it runs. Nothing in Zule's own directories adds a test, so
an application that adds Zule builds none.

Its tests are the core's, in `zule/core/tests/`, and the modules', in
`zule/modules/tests/`. Each test configuration builds Zule's sources against
the **test port** in `zule/tests/unit/port/`: an implementation of the port
contract a test scripts, delivering a tick on demand and stepping the timebase
by a known amount, so a result never depends on host timing. The port the
library itself links is therefore beside the point, and this project selects
the **stub port**, the do-nothing one that exists so the library links
anywhere, as the target build does.

A test program is one `main()` whose checks are plain `assert`, so a test
passes by exiting zero and fails by aborting; a hang is caught by each test's
timeout. Where a program's checks fall into distinct behaviours, it names them
as **cases** and its entry in `tests.cmake` lists them, as
`zule/core/tests/zule_tick_check_test.c` does. The host build then registers
each case as `<test>.<case>`, so one runs on its own and a failure names the
behaviour rather than a line, and each runs in a process no other case has
touched:

```sh
ctest --preset tests -R zule_tick_check.late_tick
```

Nothing passes a case name to a program in an emulator, so a target build runs
every case of a program as one test. See
[`zule/tests/unit/zule_test_cases.h`](zule/tests/unit/zule_test_cases.h).

The `sanitize` preset builds and runs the unit tests under
UndefinedBehaviorSanitizer and AddressSanitizer, in `build/unit-host-sanitize/`. Any
undefined behaviour or invalid memory access they detect fails the test:

```sh
python tools/build.py --preset sanitize zule/tests/unit/host
```

### A port's tests

Each port keeps its tests in its own `tests/`, and each of those is a project
of its own, built and run the same way:

```sh
python tools/build.py zule/ports/posix/tests
python tools/build.py zule/ports/cortex_m/tests/host
```

| Tests | What they are built from | What they stand on |
| --- | --- | --- |
| [`zule/ports/posix/tests/`](zule/ports/posix/tests) | that port's own sources, with the timebase enabled | the host itself: real threads, timers and mutexes |
| [`zule/ports/cortex_m/tests/host/`](zule/ports/cortex_m/tests/host) | that port's `zule_port.c`, compiled for the host | **fake registers** in place of SysTick and the core's, so the port's logic runs with no Arm in sight |
| [`zule/ports/cortex_m/tests/qemu/`](zule/ports/cortex_m/tests/qemu) | that port, built for the target | QEMU, where the real SysTick runs; see [target tests](#target-tests) |

A port's project selects the port it tests, except the Cortex-M host tests,
which link no port at all and select the stub so that the library configures.

### Schedule tool tests

```sh
cd zule/tools/schedule
python -m unittest discover -s tests -v
```

They cover loading, validation, rendering, and generation; the generation tests
also compile the generated C with the core and run it. See the
[schedule tool](zule/tools/schedule/README.md#development) for their layout.

### Trace tool tests

```sh
cd zule/tools/trace
python -m unittest discover -s tests -v
```

They cover reading the packets a target exports, the schedule a trace is read
against, placing events in time, and the two renderings. The packets are built
from the layout in [`zule_trace.h`](zule/modules/api/zule_trace.h) rather than
by the tool, so the C that writes them and the Python that reads them are each
checked against the format, not against one another. They need no target and no
capture; see the [trace tool](zule/tools/trace/README.md#development).

### Examples

Each [example](examples/README.md) has a preset for each target it supports.
Building one also regenerates its schedule:

```sh
cd examples/showcase
cmake --preset posix
cmake --build --preset posix
../../build/examples/showcase/posix/zule_showcase
```

[`tools/check_examples.py`](tools/check_examples.py) builds an example, runs it,
and checks what it does, which is what CI runs:

```sh
python tools/check_examples.py                             # every example, every target
python tools/check_examples.py --target posix              # one target
python tools/check_examples.py --example modes --no-build  # one example, already built
python tools/check_examples.py --list                      # what it would check
```

A table in the script holds what each example promises, so adding one, or an
expectation, is an edit there. The trace example is not in that table: what it
promises is a trace that decodes, so it has a check of its own,
[`tools/check_trace.py`](tools/check_trace.py), which builds and runs it, then
decodes what it wrote with the [trace tools](zule/tools/trace/README.md) and
checks the timeline that comes back. That is the only check that exercises the
module and the tools against each other rather than each alone. It covers each
of the example's targets, running a target build in QEMU the way
`check_examples.py` does, so the module is held to the same timeline on a board
as on the host.

```sh
python tools/check_trace.py                            # every target
python tools/check_trace.py --target posix             # one target
python tools/check_trace.py --target posix --no-build  # already built
```
 The minimal and showcase examples return only on
a fault, so each must still be running when its time is up; the modes example
stops itself, so it must exit zero of its own accord, within a time that is
there only to catch a hang.

- **On POSIX,** the minimal example is the stable smoke test, since it does not
  depend on host timing. The showcase must also print every task's name, and its
  tick check can fault on a heavily loaded host. The modes example must print
  its way through the three schedules, switching to the operational schedule
  before `sense` first runs.
- **On `qemu-mps2-an385`,** the examples run in QEMU with `-icount` and
  `sleep=off`, so their timing is deterministic, and an example's exit status
  becomes QEMU's. The minimal example prints nothing, so the check also counts
  SysTick exceptions in QEMU's exception log (`-d int`), to tell a running
  scheduler from a stuck program. The showcase prints through semihosting: the
  check looks for every task's name, and for a tick timing report with no
  deviation, which only QEMU's exact timing can promise. The modes example is
  checked as on POSIX.

## Target tests

Target tests run on a target, for now
[`qemu-mps2-an385`](zule/tests/targets/qemu-mps2-an385/README.md): QEMU's
emulation of Arm's MPS2 reference board with a Cortex-M3. Each is a standalone
project, since it builds with the target's toolchain, with a preset per target
and `ctest` running QEMU:

```sh
python tools/build.py zule/ports/cortex_m/tests/qemu
```

The **unit tests** also run on the target, from
[`zule/tests/unit/qemu/`](zule/tests/unit/qemu): the same tests, in the same
configurations, against the same deterministic test port as on the host, listed
once each in [`zule/core/tests/tests.cmake`](zule/core/tests/tests.cmake) and
[`zule/modules/tests/tests.cmake`](zule/modules/tests/tests.cmake), which both
builds reach through
[`zule/tests/unit/unit_tests.cmake`](zule/tests/unit/unit_tests.cmake). They
show that the core behaves the same with the target's compiler, type sizes, and
arithmetic. Each test is its own program, run in QEMU, and a failed `assert()`
prints its condition and fails the test.

The [Cortex-M port](zule/ports/cortex_m/README.md)'s target tests check what its
host tests cannot: that ticks arrive at the programmed rate against an
independent timer, that critical sections hold ticks off, including nested
ones, that idle wakes for each tick and loses none, and that stopping leaves no
tick pending. The last test runs the real scheduler on the port until a task
overruns on purpose. The `qemu-mps2-an385-all` preset also enables every
feature: it checks the timebase against the independent timer and across
millions of reads, and runs the scheduler with every hook, the tick timing
check, and both modules.

QEMU runs with `-icount shift=0,sleep=off`: guest time follows executed
instructions, and jumps to the next timer event while the guest waits in `WFI`,
so every run is the same, whatever the host's load. Without `sleep=off`, waits
follow the host's clock, and tick timing varies between runs. Tests link with
newlib, the Arm GNU toolchain's C library, and its semihosting system calls, so
they use `printf()` and `assert()` as on the host, and their exit status
becomes QEMU's. QEMU shows the logic against its model of the hardware, not
real timing, interrupt latency, or behaviour a model may not capture; those
need hardware.

## Static checks

The static checks build Zule with a target compiler, currently
`arm-none-eabi-gcc`, in a standalone project in
[`zule/tests/static/`](zule/tests/static). Each links the Zule library, a port,
and a generated schedule into a small program that nothing runs: freestanding,
with no C library, and with warnings as errors, including `-Wconversion`,
`-Wshadow`, and `-Wstrict-prototypes`. Use of a C library function, or a warning
with the target's type sizes, fails the build. GCC requires `memcpy`,
`memmove`, `memset`, and `memcmp` even in a freestanding build, so the program
provides them, standing in for the target environment.

```sh
python tools/build.py zule/tests/static
```

Its presets, named `<port>-<core>[-all]`, choose the port, the core, and the
features:

| Preset | Port | Core | Features |
| --- | --- | --- | --- |
| `stub-m3` | [Stub](zule/ports/stub/README.md) | Cortex-M3 (Armv7-M) | Defaults |
| `stub-m3-all` | Stub | Cortex-M3 (Armv7-M) | All enabled |
| `stub-m0plus` | Stub | Cortex-M0+ (Armv6-M) | Defaults |
| `stub-m0plus-all` | Stub | Cortex-M0+ (Armv6-M) | All enabled |
| `cortex-m-m3` | [Cortex-M](zule/ports/cortex_m/README.md) | Cortex-M3 (Armv7-M) | Defaults |
| `cortex-m-m3-all` | Cortex-M | Cortex-M3 (Armv7-M) | All enabled |
| `cortex-m-m0plus` | Cortex-M | Cortex-M0+ (Armv6-M) | Defaults |
| `cortex-m-m0plus-all` | Cortex-M | Cortex-M0+ (Armv6-M) | All enabled |

The stub port checks the Zule library alone; a real port's presets check it with
the library.

Every preset builds the same schedule,
[`zule/tests/static/schedule.json`](zule/tests/static/schedule.json), which is
not a schedule anyone would run: it is there to make the generator emit
everything it can emit. Several schedules, so the schedule table is a
designated-initializer array and the module storage is sized by more than one;
a task placed in several windows of one schedule and in another schedule; a
task placed nowhere, which is declared and linked all the same; the longest
name a task can have, where `zule_task_` and the name together are the 31
characters C99 makes significant in an external name; and a cycle of the most
slots a schedule can hold, with a window ending on its last one. Generated code
is not analysed anywhere else, so what this schedule does not produce is not
checked.

```sh
python tools/build.py --preset stub-m3-all zule/tests/static
```

After compiling, each build runs [Cppcheck](https://cppcheck.sourceforge.io/)
and its MISRA C:2012 addon over the Zule library, the selected port, and the
generated schedule, analysed together as one program from the build's compile
database. It checks for errors, warnings, style, and portability problems,
assuming 32-bit types as on Cortex-M, for functions that are never used, and
for violations of the MISRA rules the addon covers; see
[MISRA C](doc/CODING_GUIDELINES.md#misra-c). A finding fails the build. Fix the
code rather than suppress the finding; see
[static analysis findings](doc/CODING_GUIDELINES.md#static-analysis-findings).

## Adding tests

- **Core behaviour:** a test in `zule/core/tests/`, added with `zule_add_test()`
  in that directory's `tests.cmake`, in a test configuration with the settings
  it needs. It then runs on the host and on the target.
- **A module's behaviour:** the same, in `zule/modules/tests/`. Both lists are
  named by [`zule/tests/unit/unit_tests.cmake`](zule/tests/unit/unit_tests.cmake),
  which the host build and the target build each include, so a test added to
  either list runs in both. The functions they call are supplied by whichever
  build includes them, each from its own `harness.cmake`:
  [`host/`](zule/tests/unit/host/harness.cmake) builds a program that runs on the
  build machine, [`qemu/`](zule/tests/unit/qemu/harness.cmake) one for the target,
  and both build every configuration against the deterministic test port in
  `zule/tests/unit/port/`.
- **A port:** host tests in the port's `tests/`, or `tests/host/` for a port
  that also has target tests, in `tests/qemu/`. Each of those directories is a
  project of its own, with a `CMakeLists.txt` that adds Zule and selects a port
  — the one under test, or the stub where nothing links a port — and a
  `CMakePresets.json` that CI then builds.
  [Testing a port](doc/port.md#testing-a-port) lists what to cover.
- **Support for another emulated board:** a directory in
  `zule/tests/targets/`, like `qemu-mps2-an385/`, with its startup code, linker
  script, and CMake helper.
- **The schedule tool:** a test module in `zule/tools/schedule/tests/`, with JSON
  cases in its `fixtures/`.
- **A static check for a new core, port, or feature set:** a preset in
  `zule/tests/static/CMakePresets.json`, which CI then builds, since it builds
  every preset the file offers.

`zule/tests/` holds the checks that are not a port's: `unit/`, the unit tests,
whose `host/` and `qemu/` are two builds of one set of tests and share the list
and the test port beside them, and `static/`, the static checks. Beside both,
`targets/` holds board support and builds nothing of its own: it is shared, so
the Cortex-M port's target tests include it too.

## Continuous integration

GitHub Actions first builds the [development image](.devcontainer/README.md),
caching its layers between runs, and passes it to the other jobs, which run
every step inside it:

| Job | Runs |
| --- | --- |
| Tests and formatting | Handwritten and generated C formatting, the schedule tool tests, the unit tests, each port's tests, and the examples on POSIX. |
| Tests under sanitizers | The unit tests with the `sanitize` preset. |
| Static checks | Every static check preset. |
| Target tests | The Cortex-M port's target tests, the core tests, and the examples, in QEMU. |

CI runs for pushes and pull requests, and the
[CI workflow](.github/workflows/ci.yml) can also be run manually.
