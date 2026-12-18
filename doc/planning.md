# Planning

Open topics for future work. These are backlog items, not settled implementation
decisions or a committed order of delivery.

## Verification for embedded targets

Zule's main product is the Zule library cross-compiled for embedded ports, so
verification centres on the target compiler and on static analysis rather than
host-specific tools. The sections below depend on each other: the development
environment provides the tools, the [static checks](../TESTING.md#static-checks)
and tests on targets are the main checks, and CI runs everything with the same
tools and configurations.

### Development environment

- Host the development image on GitHub Container Registry. Add a workflow that
  builds and publishes it when the Dockerfile or `requirements-dev.txt`
  changes, tagged so that each commit's CI uses the matching image, and have CI
  jobs pull it instead of building it. Until then, CI builds the image on each
  run, with cached layers, and passes it to its jobs as an artifact.
- Consider pinning the base image by digest as well as tag.

### Static checks

- Consider presets for combinations of features between the defaults and
  everything enabled, such as the tick check without hooks, if code depends on
  how settings combine. The host tests already build each feature in its own
  configuration.
- Later, consider a target where `int` is 16 bits, such as MSP430, built with
  the stub port, to catch assumptions about `int` size.

### Static analysis

- Supply the licensed MISRA rule texts to the addon, so its findings describe
  the rules.
- The free addon covers only part of MISRA C:2012. Consider a tool with full
  coverage if compliance needs to be claimed.
- Consider reporting findings as GitHub annotations, for example as SARIF.
- Generated code: the application is responsible for checking its generated
  schedule, and Zule makes that easy rather than validating the generator.
  - Provide a one-step check that runs Zule's static analysis, with the same
    options as the static checks, on an application's generated
    schedule and build settings.
  - Document the generated code's structure, which parts vary with the input,
    and the application's responsibility for checking the result.

### Examples

- Consider an example for measuring and checking timing on a target, such as
  setting budgets and the tick timing tolerance from the modules' measurements.
- **A watchdog example on the NUCLEO**, exercising
  [`zule_user_watchdog()`](application.md#watchdog) against real peripherals: a
  task overruns, the fault latches, the callback stops servicing, and the part
  resets with nothing else of the application still running. The core side is
  done; what an example adds is the peripherals, the mode they are started in,
  and a console that reads across the reset.

  **Both of the part's watchdogs and the
  [tick check](core.md#tick-timing-check), each its own build setting.** They
  are not alternatives. The independent watchdog is clocked by the internal
  low-speed oscillator, so it survives a failure of the core clock and cannot
  be stopped once started, but that oscillator is specified to tens of
  percent, so its timeout is a band rather than a figure. The window watchdog
  is clocked from the peripheral bus and so is accurate, bounds earliness as
  well as lateness, and interrupts before it resets, which on a board whose
  only output is a console is the difference between a last line that explains
  the reset and a silent reboot; against that it stops with the core clock,
  and its ceiling of about 131 ms on the reset clock bounds the slot period it
  can watch. On this board each mechanism catches a disturbance the others
  cannot, because the Cortex-M port's timebase is SysTick itself, so a check
  derived from it cannot see its own clock change:

  | Disturbance | Tick check | Window watchdog | Independent watchdog |
  | --- | --- | --- | --- |
  | A higher-priority interrupt that spins | A late tick | A reset past its timeout | A reset past its timeout |
  | A tick delivered early, by pending SysTick | An early tick | A window violation | Blind: it bounds only lateness |
  | A slower core clock, from the bus prescaler | Blind: tick and timebase scale together | Blind: its own clock scales with them | A reset |
  | A task that overruns its budget | Not its business | A reset once servicing stops | A reset once servicing stops |

  What the outcomes are worth differs in kind, which is the point such an
  example makes: the check detects and reports, raising
  `ZULE_RESULT_TICK_TIMING` and stopping dispatch while the ticks continue, and
  a watchdog recovers. The
  callback declining to service is what joins the two. With all three off the
  failure simply persists, which is a baseline worth seeing once. CI would build
  a few named configurations that each say something, as
  [`config_all_on`](../zule/tests/static) does for the core, rather than all
  eight combinations.

  **The disturbances injected deliberately**, which is what makes that table a
  demonstration rather than a claim. Pending SysTick is a single register write.
  Slowing the bus prescaler scales the console's baud rate along with everything
  else, so the log turns to noise exactly when it would be read — better to let
  it, since the reset and the next boot's first line are the result. The user
  button can drive a demonstration, but an example that waits for a press cannot
  run unattended, so the sequence would be automatic with the button as an
  alternative trigger.

  **Started and tightened by a schedule switch**, which gives mode switching a
  purpose beyond the illustration the [modes
  example](../examples/modes/README.md) gives it. The independent watchdog's
  prescaler and reload are writable while it runs, so a startup schedule can
  hold a loose timeout through an uneven bring-up and the switch to operational
  can tighten it to a few slots, once the timing it guards applies. The window
  watchdog has no choice in the matter: it cannot be disabled once enabled and
  its ceiling is shorter than a bring-up, so the switch is the only place it can
  start. Two things for the example's text rather than its code: a watchdog
  started after initialization does not protect initialization, whose real
  answer is the option byte that enables one from reset, which an example people
  flash and want to recover should not set; and the tick tolerance is a build
  setting, so it cannot tighten per mode as a watchdog can.

  **Where the line falls.** Proving the mechanisms differ is verification rather
  than illustration, so the table may belong with the program of its own above,
  leaving the example the clean story: the startup mode, the watchdog tightened
  at the switch, a deliberate overrun, the reset, and a boot that explains
  itself.

  Still open: that split; whether this is the first example CI can only build,
  or carries a host stand-in — an interval timer that exits with a known status
  — so that a run can still check that servicing stopped when the fault latched;
  and whether the console tells its story across the reset, which needs the
  reset flags the clock control registers latch and a region the board's
  start-up leaves alone, since it zeroes `.bss` and copies `.data`. An example
  that resets must run clean on the next boot rather than reset for ever.

  Either way the peripherals belong behind the seam the
  [trace example](../examples/trace/README.md) uses for its sink: a start and a
  service function per target, with one application above them. Worth showing
  deliberately, because no example does and the API only notes it: nothing calls
  the callback once `zule_run()` has returned, so an orderly stop looks exactly
  like a hang unless the application says otherwise.

## Hooks and modules

- Add idle start and end events only when a consumer needs them, since they
  fire on every dispatch loop iteration.

## Trace module

The [trace](modules.md#trace) records the events of a run in a ring, frozen by a
fault, which an application reads back and a host decodes. What is left:

- **Streaming.** A setting for what a full ring does: keep the newest events, as
  it does now, or keep the oldest and drop new ones, which never tears a record
  and so can be read while the trace runs. A stream also wants a count of the
  events it lost, which says the consumer fell behind and the trace has holes in
  what is being read; a rolling trace drops events as a matter of course, so it
  reports only that it holds a tail. Reading a rolling trace needs it
  frozen, because the producer would otherwise reclaim slots the reader holds;
  dropping instead removes that, which is what makes a stream drainable from a
  task. The setting defaults to the rolling buffer, so adding it changes nothing
  for a fault trace.
- **A run end event**, carrying the result, so a timeline says why a run
  stopped, which a fault event covers only for faults. It earns its keep once a
  run is watched to its end, which is streaming: a fault trace ends at the
  fault, and a run that stops any other way has stopped recording by then.
- **Capturing from a transport**, so a trace streamed over a serial port is
  read as it arrives. A capture of that port already decodes, since a packet is
  found wherever it sits and an application's printing around it is passed over,
  which is enough for a trace exported once at the end of a run; a stream wants
  following live. That is what keeps the trace tools separate from the schedule
  tools, which every application build runs: a serial dependency has no
  business on the build path.
- **VCD output**, the waveform format that Verilog tools such as GTKWave read,
  as a second renderer beside the Chrome trace event JSON the tools already
  write. A waveform suits comparing a trace against a logic analyser or scope
  capture of the same run, which the GPIO toggles under
  [task profiling](#task-profiling-and-benchmarking) produce: a capture and a
  trace can be opened in one window and lined up, which no span viewer does.
  Each task becomes a signal that is high while it runs, and the schedule a
  signal of its own. It is text, asks nothing of the target, and shares
  everything up to rendering with the existing output.
- Consider sharing a timeline renderer with the
  [schedule editor](../zule/tools/schedule/README.md#editing), showing planned
  and actual timing together.
- **Offloading.** A debugger can read the ring from memory; an application reads
  it through the API. Neither needs anything of the target beyond packing
  records into bytes, since formatting there costs code space and tick time.

## Task profiling and benchmarking

An application reads the [task statistics](modules.md#task-statistics) and
compares them with its own schedule, which is arithmetic its developer can do
by eye: a task's longest execution, plus the dispatch latency that comes out of
the same window, against the budget the schedule gives it. Host tooling for
that would make a reader build a pipeline to export the numbers in order to
save a subtraction, so there is none, and the items below are what is left.

- **Measured timing as a check**, rather than as something to read. Once a
  board runs in CI with a way to get numbers off it, a run can assert what it
  used: no task above a share of its budget, no cycle above a share of its
  length. That is a regression test, which is worth a tool; reporting is not.
  It needs [capturing from a transport](#trace-module) and a reason to run a
  board in CI, so it is not close.
- **Footprint**, which is the measurement that travels: `.text` and `.bss` per
  configuration and target, from the cross builds CI already does. A table
  someone choosing a scheduler can use, and a guard against a change that
  quietly doubles the code. A CI step and a script, not a project.
- Simple modules, such as GPIO toggles per event, support measurement with a
  logic analyser.
- **Benchmarking the scheduler** — tick cost, dispatch latency, jitter — is
  held behind [hardware verification](#additional-ports). Cycle counts and the
  shape of the cost (what the tick's work is proportional to) travel between
  targets; microseconds do not, and QEMU under `-icount` reports an instruction
  per nanosecond, which is not a Cortex-M. Numbers worth publishing come from
  the board, with the target, clock, compiler and settings recorded beside
  them, and measurements distinguished from proven worst-case bounds.

## Documentation

- Review [misc.md](misc.md): move each detail back into the document it came
  from, keep it there, or drop it, then remove the file.
- Slim code comments the same way, keeping what the code cannot state itself.

## Core and port configuration

- Consider opt-in diagnostics for applied defaults, keeping normal builds quiet.
  Check compiler support for `#warning` in the supported C99 toolchains and avoid
  excessive repeated diagnostics across compilation units.
- Consider detecting settings that differ between components, which a build
  outside CMake can cause by not giving every component the same definitions.

## Additional ports

The [Cortex-M port](../zule/ports/cortex_m/README.md) provides critical
sections, the tick, idle, and the timebase, with
[target tests](../TESTING.md#target-tests) in QEMU. Remaining steps:

- Verify on hardware what QEMU cannot show, on a NUCLEO-F411RE (Cortex-M4):
  tick timing and interrupt latency, `WFI` waking while masked, and the
  timebase, including a period starting between its counter and pending-flag
  reads, which QEMU does not reach. Cross-check against the DWT cycle counter
  and a logic analyser. The board is a target of the
  [minimal](../examples/minimal/README.md),
  [showcase](../examples/showcase/README.md) and
  [modes](../examples/modes/README.md) examples, with
  [board support](../examples/common/targets/nucleo-f411re/README.md) that
  starts the part on its reset clock and gives it a console over the ST-LINK's
  virtual serial port. What it still needs: a run on the hardware, since CI can
  only build for the board and nothing here has been seen to print; the
  [trace example](../examples/trace/README.md), which wants a sink that writes
  to the serial port past the console's translation of a newline; and a program
  of its own for the measurements above, which are not what an example is for.
- Consider masking only the tick and lower priorities through BASEPRI on Armv7-M
  and later, so critical sections do not delay higher-priority interrupts.
  Interrupts masked through BASEPRI do not wake `WFI`, so idle would still mask
  with PRIMASK and lift BASEPRI around the `WFI`.
