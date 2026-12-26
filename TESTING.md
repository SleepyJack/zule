# Testing

Zule is checked at four levels, from one interface inside a component to a
whole application:

| Level | What it checks | Where |
| --- | --- | --- |
| [Unit tests](#unit-tests) | A unit inside a component, white-box: the test includes an internal header and drives that interface directly. | `tests/unit/` |
| [Component tests](#component-tests) | One component, black-box: the test uses only the interface the component offers others, with everything behind it standing. | `tests/component/` |
| [Integration tests](#integration-tests) | A component with the one it works against, each doing its own work rather than a test's. | `tests/integration/` |
| [System tests](#system-tests) | A whole application: an example's JSON becomes C, builds, runs, and does what it promises. | the [examples](examples/README.md), through `tools/check_examples.py` |

Two further checks run nothing at all, so what they establish is a property of
the source and of the build rather than of behaviour:

| Check | What it establishes | Where |
| --- | --- | --- |
| [Build checks](#build-checks) | That the components compile and link together for target cores, in each feature set, with a generated schedule. | `zule/tests/static/` |
| [Static analysis](#static-analysis) | That the source, generated code included, satisfies Cppcheck and its MISRA C:2012 addon. | `zule/tests/static/`, from the same builds |

The architecture separates Zule into
[components](doc/architecture.md#components), and a component is what a
component test takes as its subject, as a black box.

A **unit** is an interface inside a component. Zule keeps those apart from the
interfaces others use, by convention in `inc/` and `api/` respectively, in the
core and the modules alike, so a unit test is one that includes the former.

Each component keeps its tests in its own `tests/`, in a directory named for the
level: `zule/core/tests/unit/`, `zule/modules/tests/component/`, and so on. The
level a test sits at is therefore a property of where it is, and which tests
exist is a property of the `tests.cmake` beside them, or of a port's own
`CMakeLists.txt`. This document describes the levels and how each is built and
run; it does not list the tests, which would go stale the first time one was
added.

## What covers each component

| Level | [Core](doc/core.md) | [Modules](doc/modules.md) | [Ports](doc/port.md) |
| --- | --- | --- | --- |
| Unit | yes | — | — |
| Component | yes | yes | yes |
| Integration | — | with the core | with the core |
| System | yes | yes | yes |

The core owns no integration directory: it is the component every pairing
includes, so each pairing is filed with the other one. A module's or a port's
integration tests exercise the core as much as they do the module or the port.

The following tests are omitted, with the reasoning:

- **A module has no unit level.** Each is a few hundred lines behind one
  interface, with nothing inside it a test could reach that its own entry points
  do not.
- **A port has no unit level.** Its contract is nearly its whole surface, so a
  test of an interface inside it would check almost what a component test does.

That last is the general case: unit and component tests complement each other,
but where a component's outward interface is a thin wrapper over its internal
ones, a unit test would nearly duplicate the component test, and one level is
enough. The core has both because they divide the work rather than repeat it:
its API is a thin layer, so the component tests cover what that layer itself
adds, and the unit tests the scheduling behind it, where the behaviour is.

Some tests run under more than one condition: on the build machine or on a
target, or with extra instrumentation. A condition is orthogonal to the level,
so the same test serves at the same level under each; see [modes](#modes).

The commands below assume the development environment from
[CONTRIBUTING.md](CONTRIBUTING.md#setup) is active, or are run in the
development image. Builds use
[CMake presets](https://cmake.org/cmake/help/latest/manual/cmake-presets.7.html):
each project defines its own, in its `CMakePresets.json`, and builds to
`build/` in the repository root.

## Test builds and runs

[`tools/build.py`](tools/build.py) builds the test programs and runs them. For
each preset a project offers it configures, builds, and then runs the tests with
`ctest`, which is what starts each program and decides whether it passed. It is
what CI invokes, so a check runs the same way locally as it does there. Give it
a project, and a preset when you want one of several:

```sh
python tools/build.py zule/tests/c/host                    # every preset it offers
python tools/build.py --preset sanitize zule/tests/c/host  # one of them
python tools/build.py --list zule/tests/static             # what it would build
python tools/build.py --clean zule/tests/static            # rebuild what was built
```

A project's presets name what varies within that project, since what does not
vary is the project itself. An example builds for several targets, so its
presets are target names; the [build checks](#build-checks) are a matrix, so
theirs name the port, the core and the feature set. A test project is fixed to
one port and one machine, so its plain build is `tests` and a variant is named
for what it changes: `sanitize` on the host, `tests-all-features` for the
Cortex-M port's target tests.

It reads the project's presets file, skips the presets marked hidden, which are
the bases the others inherit, and for each one runs what you would run by hand:

```sh
cd zule/tests/c/host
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

A test is a command to `ctest`, which is how a program on a target runs too: the
command is the emulator, with the program as its kernel. For the one target
Zule's own tests use, `zule_target_qemu_mps2_an385_add_test()` in
[`zule/tests/targets/qemu-mps2-an385/target.cmake`](zule/tests/targets/qemu-mps2-an385/target.cmake)
registers

```sh
qemu-system-arm -machine mps2-an385 -nographic -monitor none \
    -semihosting-config enable=on,target=native -icount shift=0,sleep=off \
    -kernel <program>
```

and the program's exit status becomes QEMU's, through the semihosting calls its
C library makes, so `ctest` sees a pass or a failure exactly as it does on the
build machine. Nothing in CI is therefore QEMU-specific: it invokes
`tools/build.py` on the project, and the emulator follows from the preset.

Each section below names the project its checks live in.

## How a test program works

A test program is one `main()` whose checks are plain `assert()`: it passes by
exiting zero, fails by aborting, and a hang is caught by the timeout on its
test. Nothing is linked beyond the C library, so one source runs on the build
machine and on a target alike.

Where a program's checks fall into distinct behaviours, it names them as
**cases** and its entry in `tests.cmake` lists them, as
[`zule/core/tests/unit/zule_tick_check_test.c`](zule/core/tests/unit/zule_tick_check_test.c)
does. A build that can pass a case name then registers each case as
`<test>.<case>`, so one runs on its own, a failure names the behaviour rather
than a line, and each case runs in a process no other case has touched:

```sh
ctest --preset tests -R zule_tick_check.late_tick
```

That isolation is the host build's, and only there. Nothing passes a command
line to a program in an emulator, so a target build registers each program as
one test and its `main()` runs every case in order, in one process: a case can
leave state for the next, and a failing one aborts before the rest run. A
failure still names the case, since each prints its name as it starts, but
localizing it is the host build's job. See
[`zule/tests/c/zule_test_cases.h`](zule/tests/c/zule_test_cases.h).

## What a build holds

Tests are gathered into as few builds as possible: a build holds every test it
can, whatever level each sits at and whichever of the core and the modules each
is about, so one configure and one compile serve them all.

What stops them being one build is linking. `zule/ports/CMakeLists.txt` resolves
one `zule::port` for a project, so a build links one port and no more, and a
test needs the port its subject needs: the core and the modules want a port a
test can script, and a port's own tests want that port. Hence two cases, and a
build per toolchain within them:

| Under test | The port it links | The project |
| --- | --- | --- |
| the core, the modules | the scripted test port | [`zule/tests/c/host`](zule/tests/c/host), and [`zule/tests/c/qemu`](zule/tests/c/qemu) for a target |
| a port | that port, or its own sources against fake registers | that port's `tests/`, a project per toolchain |

A project whose tests link something other than the selected port still has to
select one, so it names the **stub port**, the do-nothing one that exists so the
library configures anywhere. The test port's builds do that, and so do the
Cortex-M port's host tests, which compile that port's own sources against fake
registers.

The level a test sits at decides nothing about its build, and neither does the
toolchain or the instrumentation: the level is a directory inside the build, and
those two are presets of it.

### The test port

[`zule/tests/c/port/`](zule/tests/c/port) implements the port contract for a
test to script: it delivers a tick on demand and steps the timebase by a known
amount, so a result never depends on host timing. The core and the modules are
built against it at every level, which is what lets a unit test drive an
interface at a chosen moment and a component test choose the times an event
carries.

It also checks how it is used: it counts critical-section depth and aborts on a
mismatched exit, and refuses to reset while a test has left it active or inside
a critical section. A test that leaves state behind fails rather than passing it
on.

### The projects built against it

```sh
python tools/build.py zule/tests/c/host
```

[`zule/tests/c/host/`](zule/tests/c/host) is a project of its own, like every
other test build: it adds Zule as a subdirectory the way an application would,
then adds the tests it runs. Nothing in Zule's own directories adds a test, so
an application that adds Zule builds none. Its tests are the core's, in
`zule/core/tests/`, and the modules', in `zule/modules/tests/`, at whatever
levels each has.

Both it and the target build reach the same lists,
[`zule/core/tests/tests.cmake`](zule/core/tests/tests.cmake) and
[`zule/modules/tests/tests.cmake`](zule/modules/tests/tests.cmake), through
[`zule/tests/c/tests.cmake`](zule/tests/c/tests.cmake), so neither can run a
different set from the other.

A port's tests are not built here. Each port's are a project of their own, in
that port's `tests/`, for the reason the table gives.

### Modes

A test build runs under more than one condition. None of these is a different
test, and none of them is a level: each is the same behaviour checked in a
different environment.

#### On the build machine

From `zule/tests/c/host/`, which is the quickest and the only place a case can
be selected by name.

#### On a target

Also called the **target tests**, as a port's own tests on a target are. From
[`zule/tests/c/qemu/`](zule/tests/c/qemu): the same tests, in the same
configurations, built with the target's toolchain, so they show that the core
behaves the same with its compiler, type sizes, and arithmetic. The target is
for now
[`qemu-mps2-an385`](zule/tests/targets/qemu-mps2-an385/README.md): QEMU's
emulation of Arm's MPS2 reference board with a Cortex-M3.

```sh
python tools/build.py zule/tests/c/qemu
```

QEMU runs with `-icount shift=0,sleep=off`: guest time follows executed
instructions, and jumps to the next timer event while the guest waits in `WFI`,
so every run is the same, whatever the host's load. Without `sleep=off`, waits
follow the host's clock, and tick timing varies between runs. Tests link with
newlib, the Arm GNU toolchain's C library, and its semihosting system calls, so
they use `printf()` and `assert()` as on the host. QEMU shows the logic against
its model of the hardware, not
real timing, interrupt latency, or behaviour a model may not capture; those
need hardware.

#### Under sanitizers

The `sanitize` preset builds and runs the same tests under
UndefinedBehaviorSanitizer and AddressSanitizer in `build/tests-host-sanitize/`.
Any undefined behaviour or invalid memory access they detect fails the test:

```sh
python tools/build.py --preset sanitize zule/tests/c/host
```

## Unit tests

A unit test reaches inside a component: it includes an internal header, which
the `zule_internal` target puts on a test's include path, and drives that
interface directly rather than through the component's outward one.

Only the core has interfaces inside it worth driving that way, so
[`zule/core/tests/unit/`](zule/core/tests/unit) is the only directory at this
level. They are the scheduler behind the public API and the tick entry a port
calls, the generated schedule's lookup, and the tick tracker behind the timing
check. A test that drives the scheduler reaches past `zule.c`, the thin layer an
application sees, which is the point of the level: a behaviour is checked where
it is implemented.

Every test here runs against the test port, as the component and integration
tests beside them do; see [what a build holds](#what-a-build-holds).

## Component tests

### The core

[`zule/core/tests/component/`](zule/core/tests/component) drives the core the
way an application does, through [`zule.h`](zule/core/api/zule.h) alone:
configuring a run, running it, stopping it, the guards on each, and what the API
reports. Nothing internal is included, so a test here holds for any arrangement
behind that header.

### A module

[`zule/modules/tests/component/`](zule/modules/tests/component) drives a module
through the calls the core makes to it, declared in the module's own
`zule_<module>_hooks.h`, and reads the results through the module's API. The
test makes those calls itself, at times it chooses, so no scheduler runs and no
schedule exists: what is checked is what the module makes of an event sequence.
Each is built with its module alone, in whatever settings the behaviour needs.

The test is still linked against the test port, which the modules use for
critical sections and for the timebase frequency; what it excludes is the core.

### A port

Each port keeps its tests in its own `tests/`, and each of those is a project
of its own, built and run the same way:

```sh
python tools/build.py zule/ports/posix/tests
python tools/build.py zule/ports/cortex_m/tests/host
```

| Tests | What they are built from | What they stand on |
| --- | --- | --- |
| [`zule/ports/posix/tests/component/`](zule/ports/posix/tests/component) | that port's own sources, with the timebase enabled | the host itself: real threads, timers and mutexes |
| [`zule/ports/cortex_m/tests/host/`](zule/ports/cortex_m/tests/host) | that port's `zule_port.c`, compiled for the host | **fake registers** in place of SysTick and the core's, so the port's logic runs with no Arm in sight |
| [`zule/ports/cortex_m/tests/qemu/`](zule/ports/cortex_m/tests/qemu) | that port, built for the target | QEMU, where the real SysTick runs |

These drive the port through the port contract, `zule_port.h`, and include no
core header. A port's project selects the port it tests, except the Cortex-M
host tests, which link no port at all and select the stub so that the library
configures.

The [Cortex-M port](zule/ports/cortex_m/README.md)'s target tests check what
its host tests cannot: that ticks arrive at the programmed rate against an
independent timer, that critical sections hold ticks off, including nested
ones, that idle wakes for each tick and loses none, and that stopping leaves no
tick pending.

## Integration tests

### A module with the core

[`zule/modules/tests/integration/`](zule/modules/tests/integration) runs the
real scheduler and checks what a module made of its events. Each test
configuration enables the module it tests, so the test exercises the core, the
compile-time dispatch to that module, and the module itself. Where two modules
share an entry point, a configuration enables both, since what each records has
to survive the other being enabled.

What this level cannot replace, and what it is not asked to, is the component
test beside it: see [what covers each component](#what-covers-each-component)
for why a module is tested at both.

### A port with the core

[`zule/ports/posix/tests/integration/`](zule/ports/posix/tests/integration) runs
the core on the real POSIX port, with a schedule generated from JSON and linked
as an application's is: ticks come from the port's timer thread, on the host's
clock. It checks what only the pair can show — that real ticks dispatch the
right task in the right slot, cycle after cycle, that a task can stop the run,
and that the run reports the stop rather than a fault. Its margins are wide,
since the host schedules that thread alongside everything else it is running.

```sh
python tools/build.py zule/ports/posix/tests
```

The last of the [Cortex-M port](zule/ports/cortex_m/README.md)'s target tests is
the same pairing on a target: it runs the real scheduler on the port until a
task overruns on purpose. The `tests-all-features` preset also enables every
feature: it checks the timebase against the independent timer and across
millions of reads, and runs the scheduler with every hook, the tick timing
check, and both modules.

```sh
python tools/build.py zule/ports/cortex_m/tests/qemu
```

Below the [system tests](#system-tests), these two are the only places the core
runs on a real port.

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

## Build checks

The build checks build Zule as a whole with a target compiler, currently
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

Nothing here runs, so this is not a level above the tests: what it adds is
every component compiled and linked together, in combinations no test builds —
every feature enabled at once, on cores the tests never reach, with the
generator's output beside hand-written code. Each build then feeds
[static analysis](#static-analysis).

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

After compiling, each build check runs
[Cppcheck](https://cppcheck.sourceforge.io/) and its MISRA C:2012 addon over
the Zule library, the selected port, and the generated schedule, analysed
together as one program from the build's compile database. It checks for
errors, warnings, style, and portability problems, assuming 32-bit types as on
Cortex-M, for functions that are never used, and for violations of the MISRA
rules the addon covers; see [MISRA C](doc/CODING_GUIDELINES.md#misra-c). A
finding fails the build. Fix the code rather than suppress the finding; see
[static analysis findings](doc/CODING_GUIDELINES.md#static-analysis-findings).

This is not a test: nothing runs, and what it establishes is a property of the
source rather than of its behaviour. It shares the build checks' builds
because it needs what they produce — every feature combination, for each core,
with generated code in place.

## Checks that are not Zule's

Two checks sit outside the levels, because what they check is not the library:
the host tools, and the path a trace takes through them. They are described here
rather than beside the levels so that what a level means stays about Zule.

### Host tool tests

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

### The trace path check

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
  it needs. Put it under `unit/` if it drives an interface from
  `zule/core/inc/`, and under `component/` if `zule.h` is enough; the source
  named in `tests.cmake` carries that directory. It then runs on the host and on
  the target. Where its checks fall into distinct behaviours, name them as cases
  and list them after `CASES`.
- **A module's behaviour:** the same, in `zule/modules/tests/`: under
  `component/` for a test that makes the core's calls itself, which needs
  `INCLUDES "${ZULE_TEST_SOURCE_DIR}/../<module>"` for the module's own hooks
  header, and under `integration/` for one that runs the core to produce the
  events. Both lists are named by [`zule/tests/c/tests.cmake`](zule/tests/c/tests.cmake),
  which the host build and the target build each include, so a test added to
  either list runs in both. The functions they call are supplied by whichever
  build includes them, each from its own `harness.cmake`:
  [`host/`](zule/tests/c/host/harness.cmake) builds a program that runs on the
  build machine, [`qemu/`](zule/tests/c/qemu/harness.cmake) one for the target,
  and both build every configuration against the deterministic test port in
  `zule/tests/c/port/`.
- **A port:** host tests in the port's `tests/`, or `tests/host/` for a port
  that also has target tests, in `tests/qemu/`. Each of those directories is a
  project of its own, with a `CMakeLists.txt` that adds Zule and selects a port
  — the one under test, or the stub where nothing links a port — and a
  `CMakePresets.json` that CI then builds. Within such a project, a test that
  drives the port contract belongs in `component/` and one that runs the core on
  the port in `integration/`, as the POSIX port's does.
  [Testing a port](doc/port.md#testing-a-port) lists what to cover.
- **Support for another emulated board:** a directory in
  `zule/tests/targets/`, like `qemu-mps2-an385/`, with its startup code, linker
  script, and CMake helper.
- **The schedule tool:** a test module in `zule/tools/schedule/tests/`, with JSON
  cases in its `fixtures/`.
- **A build check for a new core, port, or feature set:** a preset in
  `zule/tests/static/CMakePresets.json`, which CI then builds, since it builds
  every preset the file offers.

`zule/tests/` holds the checks that are not a port's: `c/`, where the C tests
are built, whose `host/` and `qemu/` are two builds of one set of tests and
share the list, the test port, and the case support beside them, and `static/`,
the build checks. The tests themselves live with the code they test, under the
level they belong to, so `c/` is named for what it is — a build — rather than
for a level. Beside both, `targets/` holds board support and builds nothing of
its own: it is shared, so the Cortex-M port's target tests include it too.

## Continuous integration

GitHub Actions first builds the [development image](.devcontainer/README.md),
caching its layers between runs, and passes it to the other jobs, which run
every step inside it:

| Job | Runs |
| --- | --- |
| Tests and formatting | Handwritten and generated C formatting, the schedule tool tests, the core's and the modules' tests, each port's tests, and the examples on POSIX. |
| Tests under sanitizers | The core's and the modules' tests with the `sanitize` preset. |
| Static checks | Every build check preset, and the static analysis each runs. |
| Target tests | The Cortex-M port's target tests, the core tests, and the examples, in QEMU, and a build of the examples for the NUCLEO-F411RE, which has no board here to run on. |

The jobs group work by how it is run rather than by the levels above, since
what they are for is parallelism and a shared image. A job therefore spans
levels, and a level spans jobs.

CI runs for pushes and pull requests, and the
[CI workflow](.github/workflows/ci.yml) can also be run manually.
