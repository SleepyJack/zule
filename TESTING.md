# Testing

Zule is checked at three levels, from one component's behaviour to a whole
application, with static analysis beside them rather than among them:

| Level | What it checks | Where |
| --- | --- | --- |
| [Unit tests](#unit-tests) | One component against a scripted environment: the core, each module, and each port. | `zule/core/tests/`, `zule/modules/tests/`, `zule/ports/<port>/tests/` |
| [Component checks](#component-checks) | The library as a whole: that it compiles and links for target cores, in each feature set, with a generated schedule. Nothing runs. | `zule/tests/static/` |
| [System tests](#system-tests) | A whole application: an example's JSON becomes C, builds, runs, and does what it promises. | the [examples](examples/README.md), through `tools/check_examples.py` |
| [Static analysis](#static-analysis) | The source itself, generated code included: Cppcheck and its MISRA C:2012 addon. Nothing runs. | `zule/tests/static/`, from the same builds |

Where a test runs — the build machine, an emulated target, or under sanitizers
— is a property of running it rather than a level of its own. The unit tests
are one set of tests built several ways; see [modes](#modes).

Two sections sit apart from the levels, because what they check is not Zule:
[host tool tests](#host-tool-tests), which cover the Python tools' own
internals, and [the trace path check](#the-trace-path-check), which runs the
trace module into the trace tools and so spans both.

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
Each section below names the project its checks live in.

## Unit tests

A test program is one `main()` whose checks are plain `assert()`: it passes by
exiting zero, fails by aborting, and a hang is caught by the timeout on its
test. Nothing is linked beyond the C library, so one source runs on the build
machine and on a target alike.

Where a program's checks fall into distinct behaviours, it names them as
**cases** and its entry in `tests.cmake` lists them, as
[`zule/core/tests/zule_tick_check_test.c`](zule/core/tests/zule_tick_check_test.c)
does. A build that can pass a case name then registers each case as
`<test>.<case>`, so one runs on its own, a failure names the behaviour rather
than a line, and each case runs in a process no other case has touched:

```sh
ctest --preset tests -R zule_tick_check.late_tick
```

Nothing passes a command line to a program in an emulator, so a target build
runs every case of a program as one test. See
[`zule/tests/unit/zule_test_cases.h`](zule/tests/unit/zule_test_cases.h).

### The core and the modules

```sh
python tools/build.py zule/tests/unit/host
```

[`zule/tests/unit/host/`](zule/tests/unit/host) is a project of its own, like
the target test projects: it adds Zule as a subdirectory the way an application
would, then adds the tests it runs. Nothing in Zule's own directories adds a
test, so an application that adds Zule builds none.

Its tests are the core's, in `zule/core/tests/`, and the modules', in
`zule/modules/tests/`. Each test configuration builds Zule's sources against
the **test port** in `zule/tests/unit/port/`: an implementation of the port
contract a test scripts, delivering a tick on demand and stepping the timebase
by a known amount, so a result never depends on host timing. The port the
library itself links is therefore beside the point, and this project selects
the **stub port**, the do-nothing one that exists so the library links
anywhere, as the target build does.

The test port also checks how it is used: it counts critical-section depth and
aborts on a mismatched exit, and refuses to reset while a test has left it
active or inside a critical section. A test that leaves state behind fails
rather than passing it on.

### A port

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
| [`zule/ports/cortex_m/tests/qemu/`](zule/ports/cortex_m/tests/qemu) | that port, built for the target | QEMU, where the real SysTick runs |

A port's project selects the port it tests, except the Cortex-M host tests,
which link no port at all and select the stub so that the library configures.

The [Cortex-M port](zule/ports/cortex_m/README.md)'s target tests check what
its host tests cannot: that ticks arrive at the programmed rate against an
independent timer, that critical sections hold ticks off, including nested
ones, that idle wakes for each tick and loses none, and that stopping leaves no
tick pending. The last test runs the real scheduler on the port until a task
overruns on purpose. The `qemu-mps2-an385-all` preset also enables every
feature: it checks the timebase against the independent timer and across
millions of reads, and runs the scheduler with every hook, the tick timing
check, and both modules.

```sh
python tools/build.py zule/ports/cortex_m/tests/qemu
```

### Modes

The same unit tests are built and run several ways. None of these is a
different test: each is the same behaviour checked in a different environment.

#### On the build machine

From `zule/tests/unit/host/`, which is the quickest and the only place a case
can be selected by name.

#### On a target

Also called the **target tests**, as a port's own tests on a target are. From
[`zule/tests/unit/qemu/`](zule/tests/unit/qemu): the same
tests, in the same configurations, against the same deterministic test port,
listed once each in
[`zule/core/tests/tests.cmake`](zule/core/tests/tests.cmake) and
[`zule/modules/tests/tests.cmake`](zule/modules/tests/tests.cmake), which both
builds reach through
[`zule/tests/unit/unit_tests.cmake`](zule/tests/unit/unit_tests.cmake) so
neither can run a different set. They show that the core behaves the same with
the target's compiler, type sizes, and arithmetic. The target is for now
[`qemu-mps2-an385`](zule/tests/targets/qemu-mps2-an385/README.md): QEMU's
emulation of Arm's MPS2 reference board with a Cortex-M3.

```sh
python tools/build.py zule/tests/unit/qemu
```

QEMU runs with `-icount shift=0,sleep=off`: guest time follows executed
instructions, and jumps to the next timer event while the guest waits in `WFI`,
so every run is the same, whatever the host's load. Without `sleep=off`, waits
follow the host's clock, and tick timing varies between runs. Tests link with
newlib, the Arm GNU toolchain's C library, and its semihosting system calls, so
they use `printf()` and `assert()` as on the host, and their exit status
becomes QEMU's. QEMU shows the logic against its model of the hardware, not
real timing, interrupt latency, or behaviour a model may not capture; those
need hardware.

#### Under sanitizers

The `sanitize` preset builds and runs the
and runs the unit tests under UndefinedBehaviorSanitizer and AddressSanitizer
in `build/unit-host-sanitize/`. Any undefined behaviour or invalid memory
access they detect fails the test:

```sh
python tools/build.py --preset sanitize zule/tests/unit/host
```

## Component checks

The component checks build Zule as a whole with a target compiler, currently
`arm-none-eabi-gcc`, in a standalone project in
[`zule/tests/static/`](zule/tests/static), which is also where their older name,
the **static checks**, comes from: the directory, the CI job, and comments in
the code still use it for these builds and the analysis they run. Each links
the Zule library, a port, and a generated schedule into a small program that
nothing runs: freestanding, with no C library, and with warnings as errors,
including `-Wconversion`, `-Wshadow`, and `-Wstrict-prototypes`. Use of a C
library function, or a warning with the target's type sizes, fails the build.
GCC requires `memcpy`, `memmove`, `memset`, and `memcmp` even in a freestanding
build, so the program provides them, standing in for the target environment.

What this level adds over the unit tests is the whole library at once, in
combinations a unit test does not build: every feature enabled together, on
cores a unit test never reaches, with the generator's output linked in beside
hand-written code. Each build then feeds [static analysis](#static-analysis).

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

## Static analysis

After compiling, each component check runs
[Cppcheck](https://cppcheck.sourceforge.io/) and its MISRA C:2012 addon over
the Zule library, the selected port, and the generated schedule, analysed
together as one program from the build's compile database. It checks for
errors, warnings, style, and portability problems, assuming 32-bit types as on
Cortex-M, for functions that are never used, and for violations of the MISRA
rules the addon covers; see [MISRA C](doc/CODING_GUIDELINES.md#misra-c). A
finding fails the build. Fix the code rather than suppress the finding; see
[static analysis findings](doc/CODING_GUIDELINES.md#static-analysis-findings).

This is not a test: nothing runs, and what it establishes is a property of the
source rather than of its behaviour. It shares the component checks' builds
because it needs what they produce — every feature combination, for each core,
with generated code in place.

## System tests

Each [example](examples/README.md) has a preset for each target it supports.
Building one also regenerates its schedule:

```sh
python tools/build.py --preset posix examples/showcase
build/examples/showcase/posix/zule_showcase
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
expectation, is an edit there. An expectation is a set of whole lines that must
appear in the order given. The minimal and showcase examples return only on a
fault, so each must still be running when its time is up; the modes example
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

The trace example is not in that table: what it promises is a trace that
decodes, which no set of expected lines can state. It has
[a check of its own](#the-trace-path-check).

## Host tool tests

The Python tools have tests of their own. They are not tests of Zule, and they
carry no weight in what the levels above establish: each tool's output is
checked by something there. The generator's is compiled for two cores with
warnings as errors, analysed with the MISRA addon, and run in every example;
the decoder's is checked by [the trace path check](#the-trace-path-check).
These tests exist so that a tool's regression is caught while the tool is being
worked on, which is worth having and is a lesser thing.

```sh
cd zule/tools/schedule
python -m unittest discover -s tests -v
```

They cover loading, validation, rendering, and generation; the generation tests
also compile the generated C with the core and run it. See the
[schedule tool](zule/tools/schedule/README.md#development) for their layout.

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

## The trace path check

[`tools/check_trace.py`](tools/check_trace.py) builds and runs the trace
example, then decodes what it wrote with the
[trace tools](zule/tools/trace/README.md) and checks the timeline that comes
back. It covers each of the example's targets, running a target build in QEMU
the way `check_examples.py` does — whose `build` and `command` it imports — so
the module is held to the same timeline on a board as on the host.

```sh
python tools/check_trace.py                            # every target
python tools/check_trace.py --target posix             # one target
python tools/check_trace.py --target posix --no-build  # already built
```

It has a section of its own because it does not sit on one level. It runs a
whole application, as a system test does, but what it establishes is one
module's path rather than the scheduler's behaviour; and it is the only check
that exercises the module and the host tools against each other rather than
each alone, so half of what it covers is not Zule. Checking those halves
separately would let the format drift between them.

Folding it into the system tests would mean giving them a second kind of
expectation. Theirs is a table of whole lines to find in a console; this one
decodes a byte capture and compares a timeline, which that table cannot
express. The run half is already shared.

## Adding tests

- **Core behaviour:** a test in `zule/core/tests/`, added with `zule_add_test()`
  in that directory's `tests.cmake`, in a test configuration with the settings
  it needs. It then runs on the host and on the target. Where its checks fall
  into distinct behaviours, name them as cases and list them after `CASES`.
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
- **A component check for a new core, port, or feature set:** a preset in
  `zule/tests/static/CMakePresets.json`, which CI then builds, since it builds
  every preset the file offers.

`zule/tests/` holds the checks that are not a port's: `unit/`, the unit tests,
whose `host/` and `qemu/` are two builds of one set of tests and share the list,
the test port, and the case support beside them, and `static/`, the component
checks. Beside both, `targets/` holds board support and builds nothing of its
own: it is shared, so the Cortex-M port's target tests include it too.

## Continuous integration

GitHub Actions first builds the [development image](.devcontainer/README.md),
caching its layers between runs, and passes it to the other jobs, which run
every step inside it:

| Job | Runs |
| --- | --- |
| Tests and formatting | Handwritten and generated C formatting, the schedule tool tests, the unit tests, each port's tests, and the examples on POSIX. |
| Tests under sanitizers | The unit tests with the `sanitize` preset. |
| Static checks | Every component check preset, and the static analysis each runs. |
| Target tests | The Cortex-M port's target tests, the core tests, and the examples, in QEMU, and a build of the examples for the NUCLEO-F411RE, which has no board here to run on. |

The jobs group work by how it is run rather than by the levels above, since
what they are for is parallelism and a shared image. A job therefore spans
levels, and a level spans jobs.

CI runs for pushes and pull requests, and the
[CI workflow](.github/workflows/ci.yml) can also be run manually.
