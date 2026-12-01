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
  - Analyse a reference schedule that exercises every generator branch in the
    static checks: many tasks, a task in several windows, an unused
    task, the longest names, and values near their limits.
  - Document the generated code's structure, which parts vary with the input,
    and the application's responsibility for checking the result.

### Continuous integration

### Examples

- Consider an example for measuring and checking timing on a target, such as
  setting budgets and the tick timing tolerance from the modules' measurements.

## Watchdog integration

- Consider an application callback from tick context to support watchdog
  integration. Define when it runs relative to timing and deadline checks,
  what scheduler health information it exposes, and its behaviour after faults.
- Keep this callback separate from [hooks](#hooks-and-modules), so watchdog
  support does not require the timebase.
- Keep the callback bounded and nonblocking. Define how application task progress
  contributes to watchdog servicing so continued ticks alone do not conceal a
  stalled task.
- Document the application's responsibility for watchdog configuration and
  servicing policy, including detection of lost ticks or a stalled scheduler.

## Hooks and modules

- Add idle start and end events only when a consumer needs them, since they
  fire on every dispatch loop iteration.
- Add zule_timebase_get(), reading the timebase in the counts and clock that
  hook timestamps use. An application has no way to read that clock: the only
  timestamps it sees are the ones hooks hand it, so it cannot place its own
  logging against them, or time anything itself between hook events. It is also
  what a task needs to spend a given time portably, which the
  [trace example](../examples/trace/README.md) does with `nanosleep()` and so
  cannot do on a board; see
  [the trace example on a target](#trace-module).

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
- **Capturing from a transport**, so a trace streamed over a serial port arrives
  without an application of its own to write it to a file. That is what keeps
  the trace tools separate from the schedule tools, which every application
  build runs: a serial dependency has no business on the build path.
- **The trace example on a target**, as `qemu-mps2-an385` beside the host, and
  the published capture recorded there rather than on the host. The Cortex-M
  port's timebase is the SysTick clock, 25 MHz on that machine, against the
  POSIX port's microsecond: a tick's processing is a few hundred counts there
  and zero or one here, so the timings are an embedded system's rather than a
  host's. The run is deterministic too, since CI runs QEMU with
  `-icount shift=0,sleep=off`, so the published capture could be a fixture a
  check compares against rather than one recorded run to link to. Exporting
  needs nothing new — the board support links rdimon, so the example's
  `fopen()` reaches the host filesystem over semihosting — and what it does
  need is zule_timebase_get() under [hooks and modules](#hooks-and-modules), to
  spend a window's time without `nanosleep()`. The host target stays, since it
  is how the example runs without an Arm toolchain, and both targets keep one
  `slot_us`: shortening it to embedded scale would risk the host's scheduling
  jitter faulting the wrong task, which is a decision to take when the target
  timings can be seen rather than now.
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

- Add host tooling that reads the [task statistics](modules.md#task-statistics)
  with the schedule JSON and reports each task's measured maximum, budget, and
  margin, suggesting `budget_slots`.
- Simple modules, such as GPIO toggles per event, support measurement with a
  logic analyser.
- Benchmark scheduler overhead, dispatch latency, and tick jitter on supported
  targets, accounting for instrumentation overhead and interrupt interference.
- Define reproducible workloads and record target, clock, compiler, and build
  settings. Distinguish measured results from proven worst-case timing bounds.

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
  and a logic analyser, and add the board as a target for the examples.
- Consider masking only the tick and lower priorities through BASEPRI on Armv7-M
  and later, so critical sections do not delay higher-priority interrupts.
  Interrupts masked through BASEPRI do not wake `WFI`, so idle would still mask
  with PRIMASK and lift BASEPRI around the `WFI`.
