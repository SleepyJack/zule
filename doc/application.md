# Application

The application is owned by the user (see [ownership](architecture.md#ownership)).
It implements the tasks, runs the scheduler, responds to faults, and builds Zule
into its executable. The public API is [`zule.h`](../zule/core/api/zule.h);
the [examples](../examples/README.md) are complete applications.

## Tasks

Provide one function for each task declared in the
[schedule](configuration.md#schedule), and include the generated
`zule_tasks.h`, which declares them:

```c
#include "zule_tasks.h"

void zule_task_sense(void) {
    /* ... */
}
```

The scheduler calls each task through `void (*)(void)`. A definition with any
other signature is undefined behaviour, and the declaration is what makes the
compiler reject it, so include the header in the translation unit that defines
the tasks. A task declared by the schedule and never defined fails at link.

All tasks run sequentially in [application context](architecture.md#application-context),
outside critical sections. There is no preemption between tasks, so data shared
only between tasks needs no synchronization. Data shared with tick context does;
see [sharing data with tick context](#sharing-data-with-tick-context).

A task must return within its window's budget. Zule detects an overrun but
cannot terminate the task; see [deadline monitoring](core.md#task-deadline-monitoring).

## Running the scheduler

`zule_run()` validates the schedule, starts periodic ticks through the port, and
dispatches tasks. It blocks until a fault, a port error, or a
[termination request](#stopping-the-scheduler), stops and quiesces tick
delivery, and returns the reason:

| Result | Cause |
| --- | --- |
| `ZULE_RESULT_INVALID_SCHEDULE` | The linked schedules failed validation. |
| `ZULE_RESULT_INVALID_CONFIG` | The configured schedule ID names no schedule, or the timebase cannot represent what enabled [hooks](#hooks) or the [tick timing check](core.md#tick-timing-check) measure for the schedules. |
| `ZULE_RESULT_DISPATCH_MISSED` | A task was not dispatched within its window. |
| `ZULE_RESULT_EXECUTION_OVERRUN` | A task was still running at the end of its window. |
| `ZULE_RESULT_TICK_TIMING` | A tick deviated from its expected time by more than the tolerance; see the [tick timing check](core.md#tick-timing-check). |
| `ZULE_RESULT_PORT_ERROR` | The port failed to start, deliver, or stop ticks. |
| `ZULE_RESULT_ALREADY_RUNNING` | `zule_run()` was called recursively, for example from a task. |
| `ZULE_RESULT_TERMINATED` | A task called `zule_terminate()`; see [stopping the scheduler](#stopping-the-scheduler). |

Call `zule_run()` and `zule_configure()` from a single application context.
After `zule_run()` returns, it can be called again; each call reinitializes the
scheduler and clears the previous fault and any termination request. A task that
never returns prevents `zule_run()` from returning.

## Switching schedules

With [multiple schedules](configuration.md#multiple-schedules), a task can
switch to another while the scheduler runs:

```c
#include "zule_schedule_ids.h"

void zule_task_mode_manager(void) {
    if (startup_complete()) {
        (void)zule_schedule_request(ZULE_SCHEDULE_ID_OPERATIONAL);
    }
}
```

The switch takes effect at the start of the next cycle: the current schedule
finishes its cycle, including its final window, and the new schedule starts at
its slot 0, so its first window can start in the same tick. A later request before then
replaces an earlier one, and a request for the active schedule cancels a
pending switch. No switch takes place while a fault is latched.

## Stopping the scheduler

A task can stop the run, so that the application decides when scheduling ends:

```c
void zule_task_safe_state(void) {
    outputs_safe();
    (void)zule_terminate();
}
```

The requesting task runs to its end as usual, and `zule_run()` then returns
`ZULE_RESULT_TERMINATED` without dispatching another task: a task already
released for a later window is not dispatched, and tick delivery is stopped and
quiesced as on any other exit. A request cannot be withdrawn, and repeating it
changes nothing.

Ticks are delivered until the run returns, since stopping them is the last thing
`zule_run()` does, so a tick in between may still retire a window, release a task
that is then never dispatched, or latch a fault and call the
[fault handler](#fault-handler). A fault latched before the run returns takes
precedence, so `zule_run()` reports the fault rather than the request; one
latched after that does not change what `zule_run()` returns.
`zule_terminate()` returns `ZULE_RESULT_NOT_INITIALIZED` when the scheduler is
not running.

With [multiple schedules](configuration.md#multiple-schedules), a shutdown
schedule whose task puts the outputs in a safe state and then terminates keeps
the stopping sequence in the schedule, where its timing is reserved like any
other work. The [modes example](../examples/modes/README.md) does this.

## Configuration

Configure the scheduler before running: the schedule to start with, and
optionally a fault handler:

```c
#include "zule_schedule_ids.h"

static void handle_fault(const zule_fault_info_t *fault) { /* ... */ }

const zule_config_t config = {
    .on_fault = handle_fault,
    .schedule_id = ZULE_SCHEDULE_ID_MAIN,
};
zule_configure(&config);
```

| Member | Meaning |
| --- | --- |
| `on_fault` | The [fault handler](#fault-handler). Null disables notification; faults still latch. |
| `schedule_id` | The schedule `zule_run()` starts, a `ZULE_SCHEDULE_ID_<NAME>` constant from the generated `zule_schedule_ids.h`; see [multiple schedules](configuration.md#multiple-schedules). |

Set the schedule ID explicitly: ID 0 is the first schedule by name, which may
not be the intended one. Without any configuration, `zule_run()` runs the
schedule with ID 0 and no fault handler.

## Fault handler

The fault handler is installed by the [configuration](#configuration).

The handler is called once, on the first missed-dispatch, overrun, or tick
timing fault.

The handler runs in [tick context](architecture.md#tick-context), possibly
interrupting a task: an ISR on embedded ports, or a timer thread on native ports.
It must be bounded and nonblocking. Do not call Zule or port functions, allocate,
or log synchronously from it. The snapshot pointer is valid only during the
call, so copy what you need. Returning does not clear the fault or stop a running
task; the application supplies any safe-state response.

The showcase example copies the snapshot in the handler and prints it after
`zule_run()` returns, when tick delivery is quiescent.

## Watchdog

With `ZULE_CONFIG_WATCHDOG`, the core calls `zule_user_watchdog(&info)` at the
end of every tick, after the tick's checks, releases and any schedule switch, so
what it reports is that tick's conclusion. The application defines it. Zule
never services a watchdog itself: the peripheral, the timeout and what a reset
means are the application's, and all Zule supplies is what the scheduler knows.

```c
void zule_user_watchdog(const zule_watchdog_info_t *info) {
    if (info->state != ZULE_WATCHDOG_FAULTED) {
        watchdog_kick();
    }
}
```

That is the whole of the rule: **service the watchdog unless a fault is
latched.** `info` also carries the latched `reason`, and the slot and cycle the
tick processed.

| State | Means | Service? |
| --- | --- | --- |
| `ZULE_WATCHDOG_RUNNING` | Slots are being processed and tasks dispatched. | Yes |
| `ZULE_WATCHDOG_TERMINATING` | A task has [stopped the scheduler](#stopping-the-scheduler) and the run is ending. | Yes |
| `ZULE_WATCHDOG_FAULTED` | A fault is latched: nothing more is dispatched. | No |

Calls continue after a fault, which is what makes the callback worth having
over a task that services the watchdog. A task that overruns never returns, so
`zule_run()` never reaches the port's tick stop and the ticks go on: this
callback is then the only code of the application's still running, and
declining to service is what resets the system. Terminating is reported
separately for the opposite reason — a stop requested by a task is orderly, and
the ticks that pass while the run unwinds should not be mistaken for a hang.

Because the callback runs every tick, a watchdog timeout can be a few slots
rather than the whole cycle a servicing task would need, which is most of the
point of it.

The callback runs in [tick context](architecture.md#tick-context) under the same
rules as the fault handler: bounded, nonblocking, no Zule or port calls, and the
pointer is valid only during the call. It is not a [hook](#hooks): it carries no
timestamp and needs no timebase, so a build can have a watchdog and nothing
else.

Nothing calls it once `zule_run()` has returned, however the run ended, so
servicing from that point on is the application's own business.

## Sharing data with tick context

Zule protects its own state. Application data shared between application context
and tick context — with the [fault handler](#fault-handler) or a `tick_`
[hook](#hooks) — is the application's to protect against concurrent access.

Use atomic access appropriate to the target where it is enough, since it costs
the tick nothing. Where it is not, `zule_critical_enter()` and
`zule_critical_exit()` exclude tick context around a few instructions of a task:

```c
void zule_task_report(void) {
    zule_critical_enter();
    const shared_state_t copy = shared;
    zule_critical_exit();
    report(&copy);
}
```

Call them from a task. A `tick_` hook and the fault handler need no section,
since they already exclude tasks and each other, and must not call these; no
Zule API may be called while a section is held. Sections nest, and the outermost
exit ends exclusion.

What a section holds delays the tick, so hold it for a few instructions only: a
section that spans a slot boundary causes the dispatch or
[tick timing](core.md#tick-timing-check) fault it was taken to report.

## Hooks

Hooks report scheduler events to the application, for measurement and
diagnostics. Each is enabled by its own
[build setting](configuration.md#build-settings), and requires the
[timebase](configuration.md#build-settings) (`ZULE_CONFIG_TIMEBASE`). Define a
function for each enabled hook; the declarations are in
[`zule_hooks.h`](../zule/core/api/zule_hooks.h), included by `zule.h`.

| Hook | Context | Called |
| --- | --- | --- |
| `zule_user_hook_tick_start(time_counts, slot, cycle_count)` | Tick | Before each tick processes its slot. |
| `zule_user_hook_tick_task_release(time_counts, task_id, window_index)` | Tick | When a window starts and its task becomes pending. |
| `zule_user_hook_tick_schedule_switch(time_counts, schedule_id)` | Tick | When a [requested schedule](#switching-schedules) takes effect, with the new schedule's ID. Not called for the schedule a run starts with. |
| `zule_user_hook_tick_end(time_counts)` | Tick | After each tick's processing. |
| `zule_user_hook_task_start(time_counts, task_id, window_index)` | Application | Immediately before a task function is called. |
| `zule_user_hook_task_end(time_counts, task_id, window_index)` | Application | Immediately after a task function returns, including after an overrun. |

`time_counts` is a timebase count, read once per event. Convert counts with
`zule_timebase_hz()`, and measure intervals by unsigned subtraction, which
handles the count wrapping. For example, `task_end` minus `task_start` is a
task's execution time, and `task_start` minus `tick_task_release` is its
dispatch latency.

Hooks never run concurrently with each other or with the tick: `tick_` hooks
run in tick context, and the others run in application context inside the
scheduler's critical section. Data that only application-context hooks write
can therefore be read by tasks without synchronization; data written by
`tick_` hooks needs
[protecting](#sharing-data-with-tick-context) like any other data shared with
tick context. Like the fault
handler, hooks must be bounded and nonblocking and must not call Zule or port
functions. Their run time adds to the tick and to the critical section.

The [task statistics module](modules.md#task-statistics) measures execution
time and dispatch latency for every task this way, without any hooks of the
application's own.

## Counting slots

A cyclic application times its own work by counting: a super-loop called every
10 ms counts its executions and multiplies. Zule's tasks cannot count their own
executions that way, because a task can be placed in several windows of a cycle
and at uneven intervals, so its executions are not evenly spaced. The slot is,
and `zule_slot_count_get(&slots)` returns the slots elapsed since
initialization:

```c
#include "zule_schedule_timing.h"

#define TIMEOUT_SLOTS (2000U / ZULE_SLOT_US)  /* 2 ms. */

static uint32_t started;
static bool waiting;

void zule_task_control(void) {
    uint32_t now;
    if (zule_slot_count_get(&now) != ZULE_RESULT_OK) {
        return;
    }
    if (!waiting) {
        started = now;
        waiting = true;
    } else if ((now - started) >= TIMEOUT_SLOTS) {  /* Right across a wrap. */
        waiting = false;
        give_up();
    }
}
```

`ZULE_SLOT_US` comes from the generated `zule_schedule_timing.h`, so the slot
length is the schedule's rather than a constant to keep in step with it by hand.
Every schedule in a schedule file shares it, and the count follows slots alone,
so it converts to time across cycles and
[schedule switches](configuration.md#multiple-schedules) alike: it is the same
number of slots whether the active cycle is four slots long or ten.

Enabled by `ZULE_CONFIG_SLOT_COUNT`; it needs no timebase, which is the point of
counting slots rather than reading a clock. The count wraps modulo 2^32, so
measure by unsigned subtraction. It is for tasks: a call outside a run returns
`ZULE_RESULT_NOT_INITIALIZED` and leaves `slots` alone, and a null pointer
returns `ZULE_RESULT_INVALID_CONFIG`.

It counts the scheduler's slots, not elapsed real time. It advances with the
slot, so it stops while a fault is latched, and it says nothing about whether
the ticks arrived on time: that is the
[tick timing check](core.md#tick-timing-check) and the
[tick timing module](modules.md#tick-timing). For timing finer than a slot, read
the timebase.

## Reading the timebase

`zule_timebase_get(&counts)` reads the timebase a hook timestamp comes from, so
an application can place its own events against them and time its own work in
the same counts. It is for tasks: the timebase runs with the scheduler, so a
call outside a run returns `ZULE_RESULT_NOT_INITIALIZED` and leaves `counts`
alone, and a null pointer returns `ZULE_RESULT_INVALID_CONFIG`.

```c
uint32_t started;
(void)zule_timebase_get(&started);
do_some_work();
uint32_t ended;
(void)zule_timebase_get(&ended);
const uint32_t took_counts = ended - started;  /* Right across a wrap. */
```

The count wraps modulo 2^32, so measure by unsigned subtraction as with hook
timestamps, and convert with `zule_timebase_hz()`. How long a read takes, and
how finely it resolves, are the port's: a count is a tick of whatever hardware
the port uses, which the [POSIX port](../zule/ports/posix/README.md) and the
[Cortex-M port](../zule/ports/cortex_m/README.md) each document.

Hooks must not call Zule functions, so a hook uses the timestamp it is given
rather than this.

## Task names and IDs

`zule_task_name_get(task_id)` returns a task's name, or `NULL` for an unknown ID
or when [task names](configuration.md#task-names) are disabled. It can be called
at any time, including before `zule_run()`.

## Target environment

Zule needs no C library and includes only the headers C99 guarantees in a
freestanding environment. Like any C code built with GCC or Clang, it may still
cause calls to `memcpy`, `memmove`, `memset`, and `memcmp`, for example to copy
or initialise structures, so the target environment must provide them. A
target's C library normally does.

## CMake integration

Add the `zule/` directory to the application's CMake project, select a port,
link `zule::zule`, and generate the schedule.
[examples/minimal/CMakeLists.txt](../examples/minimal/CMakeLists.txt) is the
smallest integration, and the showcase example's adds build settings. In
outline:

```cmake
cmake_minimum_required(VERSION 3.31)
project(app LANGUAGES C)

set(ZULE_PORT posix CACHE STRING "Zule port")
set(ZULE_USER_CONFIG_DIR "${CMAKE_CURRENT_SOURCE_DIR}/config")
add_subdirectory(path/to/zule zule)

add_executable(app main.c)
target_link_libraries(app PRIVATE zule::zule)
zule_add_schedule(app SCHEDULE config/schedule.json)
```

Set these variables before `add_subdirectory()`:

| Variable | Meaning |
| --- | --- |
| `ZULE_PORT` | Required. A directory under `zule/ports/`, or `external` for a [custom port](port.md#creating-a-port). |
| `ZULE_USER_CONFIG_DIR` | Optional absolute path of the directory holding [`zule_user_config.h`](configuration.md#build-settings), [`zule_user_port_config.h`](configuration.md#port-settings), or both. |
| `ZULE_USER_PORT_CONFIG_DIR` | Optional absolute path of a separate directory holding [`zule_user_port_config.h`](configuration.md#port-settings), when the port settings are kept apart from the build settings. Only one of the two directories may hold it. |

Zule provides:

| Name | Use |
| --- | --- |
| `zule::zule` | The Zule library to link: the core and the [modules](modules.md). It carries the public include path and the build settings, so the application, Zule, the port, and the generated schedule share them. |
| `zule_add_schedule(<target> SCHEDULE <json> [OUTPUT_DIR <dir>])` | Generates the schedule at build time, compiles it, and links it into `<target>`, whose sources can then include `zule_tasks.h`, `zule_task_ids.h`, `zule_schedule_ids.h`, and `zule_schedule_timing.h`. Output defaults to `<target>_schedule/` in the calling binary directory. One schedule file per application is supported; it can define [multiple schedules](configuration.md#multiple-schedules). |

`zule_add_schedule()` needs Python 3.10 or later with
[`zule/tools/schedule/requirements.txt`](../zule/tools/schedule/requirements.txt)
installed. CMake uses the active virtual environment's interpreter if there is
one; otherwise pass `-DPython3_EXECUTABLE=<python>`. The choice is cached in the
build directory. Building Zule without `zule_add_schedule()` needs no Python.

## Other build systems

Without CMake, compile and link:

- the core and [module](modules.md) sources listed in
  [`zule/zule_sources.txt`](../zule/zule_sources.txt);
- the selected port's sources, for example `zule/ports/posix/*.c`;
- the generated `zule_schedule_definition.c`;
- the application.

The application's sources need `zule/core/api/` and `zule/modules/api/` on their
include path, and the same [build settings](configuration.md#build-settings) as
every other component. Compile Zule's own components with the include
directories and definitions of their targets in `zule/`'s CMake files, plus any
definitions the port's README requires. Generate the schedule from
`zule/tools/schedule/`:

```sh
python -m zule_schedule generate path/to/schedule.json path/to/output
```

This writes `zule_schedule_definition.c`, `zule_tasks.h`, `zule_task_ids.h`,
`zule_schedule_ids.h`, and `zule_schedule_timing.h`; add the output
directory to the application's include path.
