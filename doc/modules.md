# Modules

Modules are optional, on-target consumers of the core's [hooks](application.md#hooks),
shipped with Zule. They observe the schedule, for example to measure tick
timing, and cannot change scheduling. Modules are owned by Zule (see
[ownership](architecture.md#ownership)) and live in `zule/modules/`, outside the
core.

| Module | Setting | Reports |
| --- | --- | --- |
| [Tick timing](#tick-timing) | `ZULE_CONFIG_MODULE_TICK_TIMING` | Worst tick deviations and the longest tick handler. |
| [Task statistics](#task-statistics) | `ZULE_CONFIG_MODULE_TASK_STATS` | Execution times and dispatch latency for each task, and totals for each schedule. |
| [Trace](#trace) | `ZULE_CONFIG_MODULE_TRACE` | The events of the run up to a fault, to read back and decode on the host. |

## Using modules

Enable a module with its `ZULE_CONFIG_MODULE_<NAME>` [build setting](configuration.md#build-settings).
The module then receives the hook events it needs automatically; the
application does not call it from its own hooks. Like hooks, modules require
`ZULE_CONFIG_TIMEBASE`, and a module also fails compilation if another feature
it needs is disabled.

Each module has a public header in `zule/modules/api/`, which is on the
application's include path, with its API for reading results. The API is
declared only when the module is enabled. It can be called from application
context, including tasks, but not from hooks or the fault handler. Results are
copied or cleared inside a critical section, so reads are consistent while ticks
run.

Modules receive each event before the application's hooks, in a fixed order,
with the same contexts and guarantees as the [hooks](application.md#hooks).
User hooks and modules are independent: an application can use either, both, or
neither.

Modules also receive an event when the first [fault](core.md#fault-handling) of
a run is latched, in tick context, before the application's
[fault handler](application.md#fault-handler). There is no user hook for it: an
application receives faults through its handler.

## Tick timing

Measures how far ticks deviate from their expected times, and how long the tick
handler takes, so the [tick timing tolerance](configuration.md#tick-timing-tolerance)
and budget margins can be chosen from measurements. It works with or without the
[tick timing check](core.md#tick-timing-check), and measures the same deviations
from the same time reads.

```c
#include "zule_tick_timing.h"

zule_tick_timing_t timing;
zule_tick_timing_get(&timing);
```

Values are timebase counts; convert them with `zule_timebase_hz()`.
`zule_tick_timing_reset()` clears the results.

The showcase example enables the module and prints its results every ten cycles.

## Task statistics

Measures how long each task runs and how long it waits to start, and totals
for each schedule, so [budgets](configuration.md#schedule) can be chosen and
checked from measurements.

```c
#include "zule_task_stats.h"

zule_task_stats_t stats;
if (zule_task_stats_get(ZULE_TASK_ID_CONTROL, &stats)) {
    /* stats holds the control task's statistics. */
}

zule_task_stats_summary_t summary;
if (zule_task_stats_summary_get(ZULE_SCHEDULE_ID_MAIN, &summary)) {
    /* summary holds the totals while the main schedule was active. */
}
```

`zule_task_stats_get()` copies one task's statistics, and returns `false`,
leaving its output unchanged, for an ID that is not one of the schedule's. Since
task IDs run from zero, an application can read every task by counting up until
it returns `false`.

`zule_task_stats_summary_get()` likewise copies one schedule's totals, over all
tasks while that schedule was active, and returns `false` for an ID that is not
one of the application's schedules. Each schedule has its own totals, since
schedules can differ widely in how busy they are. Task statistics cover every
schedule.

An execution runs from the `task_start` hook event to the `task_end` event: the
task function's elapsed time, including any interrupts and ticks that preempt
it. Values are timebase counts; convert them with `zule_timebase_hz()`.

`zule_task_stats_reset()` clears every task's statistics and every schedule's
totals together, so they always cover the same interval; the cycle in progress is still
measured in full. Results accumulate across runs, but a run that stops
mid-cycle does not complete that cycle.

Each task's statistics and each schedule's totals are kept in
[per-task and per-schedule storage](#per-task-and-per-schedule-storage) that the
generated schedule defines, so the module needs no setting for the number of
tasks or schedules.

The showcase example enables the module and prints each task's mean and longest execution
time and worst dispatch latency, and the busiest cycle, every ten cycles.

## Trace

Records the events the scheduler reports in a ring, so the run up to a fault can
be read back: what ran, when, in which window, and why it stopped.

```c
#include "zule_trace.h"

/* After zule_run() returns, the fault having frozen the trace. */
zule_trace_info_t info;
zule_trace_info_get(&info);

zule_trace_event_t events[32];
for (size_t count = zule_trace_read(events, 32U); count != 0U;
     count = zule_trace_read(events, 32U)) {
    offload(events, count);
}
```

The ring keeps the newest events: once full, each event overwrites the oldest,
so `info.held` equal to `info.capacity` says the trace is the tail of its run
rather than the whole of it. `ZULE_CONFIG_TRACE_EVENTS` sets how many events it
holds, each eight bytes of static storage, so the ring can be sized to the
memory there is rather than to the next power of two. How many events a trace
needs depends on the schedule: the default of 256 is a few dozen cycles of a
handful of windows, or about a tenth of that with the ticks recorded.

The [trace example](../examples/trace/README.md) is the module end to end: a run
with every kind of event recorded, a deliberate overrun that faults and freezes
the trace, the events written out as packets, and a
[worked example of sizing the ring](../examples/trace/README.md#sizing-the-trace)
for a run. It carries a recorded run, so what a trace delivers can be seen
without building anything:
[`trace.perfetto.json`](../examples/trace/capture/trace.perfetto.json) opens in
[Perfetto](https://ui.perfetto.dev)'s UI as a timeline of it.

### Freezing

Recording stops when the trace is frozen, which is what makes it readable:
nothing can overwrite the events while they are read. The first fault of a run
freezes it, unless `ZULE_CONFIG_TRACE_FREEZE_ON_FAULT` is 0, and that is what
keeps the lead-up — the ticks after a fault still report events, which would
otherwise overwrite it. `zule_trace_freeze()` freezes it anywhere else.

`zule_trace_read()` therefore returns 0 while the trace is not frozen, and a
call that copies the last event lets recording resume. So a trace is read in a
loop until a call returns less than the array holds, and recording goes on from
there. `zule_trace_reset()` discards the events instead, and records again.

A trace covers one run: starting a run discards what an unfrozen trace holds, so
an earlier run's events are never mixed with this one's. A frozen trace is left
as it is, so what a fault left behind outlives a restart, and the run that
starts records nothing until the trace is read or reset.

Frozen is also how the module hands the ring between its contexts, and it is
the one piece of Zule that does so without a critical section: recording an
event tests the flag, and paying for a section there would put the cost of the
trace on every tick. That assumes a port's architecture accesses one flag
indivisibly — a load never sees half a store, and a store never reads, modifies
and writes what sits beside it — which holds for an aligned object of the word
size or smaller on the machines Zule targets, and would not on, say, an 8-bit
core asked for a 32-bit one. Ordering is not assumed of the architecture: each
side writes what it hands over, then publishes the flag from inside a critical
section, or from a tick, whose return orders it.

### Exporting

Zule neither writes nor frames a trace: an application reads the events and
sends them, however it sends anything else. `zule_trace_pack()` packages a
batch of them into a packet of bytes to hand to that transport:

```c
uint8_t packet[ZULE_TRACE_PACKET_HEADER_BYTES + (32U * ZULE_TRACE_PACKET_EVENT_BYTES)];
zule_trace_event_t events[32];

zule_trace_freeze();
for (size_t count = zule_trace_read(events, 32U); count != 0U;
     count = zule_trace_read(events, 32U)) {
    send(packet, zule_trace_pack(packet, sizeof(packet), events, count));
}
```

The application chooses the batch, so a packet is sized to the transport rather
than to the ring. **Each packet stands alone**: besides the events it carries
the slot length they were recorded at, the timebase frequency, and the kinds
this build records, so a transport that loses or corrupts one costs that packet
rather than the trace, and a receiver that joins a stream late decodes from the
next packet it sees. That context comes from the trace itself, so a packet
cannot disagree with what recorded it.

A packet is little-endian throughout, its first four bytes are `ZTRC`, which a
receiver can scan for, and it ends the header with a CRC-32 — the usual
reflected one, which `zlib.crc32()` computes — over the whole packet with the
CRC's own bytes zero. So a mangled count or slot length is caught along with the
events, and a packet cut short by a transport fails to match.
`zule_trace.h` gives the layout byte by byte, and the
[trace tools](../zule/tools/trace/README.md) decode what a target exports,
against the schedule it ran.

### Events

One `ZULE_CONFIG_TRACE_...` setting per event decides what the ring holds, so an
event nothing records costs the tick nothing: the hook has no consumer and the
core does not call it.

| Setting | Default | Event |
| --- | --- | --- |
| `ZULE_CONFIG_TRACE_RUN_START` | 1 | A run started, with the schedule it started in. |
| `ZULE_CONFIG_TRACE_TICK_TASK_RELEASE` | 1 | A window started and released its task, at its start slot. |
| `ZULE_CONFIG_TRACE_TASK_START` | 1 | A task was dispatched. |
| `ZULE_CONFIG_TRACE_TASK_END` | 1 | A task returned. |
| `ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH` | 1 | A requested schedule took effect. |
| `ZULE_CONFIG_TRACE_FAULT` | 1 | The first fault of the run, with its reason. |
| `ZULE_CONFIG_TRACE_TICK_START` | 0 | Every tick, with its slot. |
| `ZULE_CONFIG_TRACE_TICK_END` | 0 | Every tick, once its processing is done. |

The defaults say what ran and when, in which window, and in which schedule,
which is what a timeline needs. A run start is what tells a decoder which
schedule the windows before the first switch belong to, and nothing else
carries it. A release is reported in tick context at its
window's start slot, which is what places the events after it. Tick start and
end report twice a tick, so they are off unless the ticks themselves are what
is being traced.

An event is eight bytes: a timestamp, the kind, the task, and one `detail`
field. The task is the task the event is about, or `ZULE_TRACE_NO_TASK` for a
kind that has none, and `detail` is **the window index whenever the event has a
task**; otherwise it is what that event is about — the slot for a tick start,
the schedule ID for a switch, the `zule_result_t` reason for a fault, and
nothing for a tick end.

A fault therefore names no task, though the scheduler knows which one faulted:
the release or start before it names the task, and the
[fault handler](application.md#fault-handler) reports it in full, so the field
says what only the trace can.

Those fields are narrow, so initialization returns
`ZULE_RESULT_INVALID_CONFIG` for a schedule set with more than 255 tasks — one
ID is spent on `ZULE_TRACE_NO_TASK` — or with a window index, slot, or schedule
ID above 65535.

Timestamps are timebase counts, as the hooks report them, and wrap every 2^32
counts, so a decoder works in differences. The cycle and slot of an event are
not recorded: `info` carries the slot length and the timebase frequency, and the
schedule JSON gives the window boundaries, which is what a host decoder needs to
place events in a cycle. The slot length reported is the one the events held
were recorded at, so a frozen trace carried into another run keeps its own.

## Structure

Modules consume the core's hook interface the same way the application's hooks
do: the core defines the interface, and modules implement it.

Adding a module changes only the modules layer and its
settings, never the core.

Module sources live in `zule/modules/` but are compiled into the Zule library
with the core, so modules can call the core API, such as `zule_timebase_hz()`,
and the core's internal helpers without a circular dependency between libraries.

### Per-task and per-schedule storage

A module that keeps data for each task or each schedule, such as task
statistics, does not size its own storage. Instead, the generated schedule
defines it, with one entry per task or per schedule, so their numbers are set
only by the schedule JSON.

This is the same arrangement as the schedule itself: Zule declares the
interface, and the generated schedule implements it. The generated code only
reserves the storage; the modules own and update its contents.

## Adding a module

A module consists of:

- a subdirectory, `zule/modules/<name>/`, with its sources and an internal
  header declaring the handlers that `zule_modules.c` calls;
- a public header in `zule/modules/api/` for its read API, declared only when the
  module is enabled;
- a `ZULE_CONFIG_MODULE_<NAME>` setting, defaulting to `0` in
  `zule_modules_config_defaults.h`, checked in `zule_modules_config_apply.h`,
  and added there to `ZULE_MODULES_ANY` and to the `ZULE_MODULES_HOOK_<HOOK>`
  condition of each hook it consumes;
- calls from `zule_modules_init()` and from each consumed hook's entry point in
  `zule_modules.c`;
- its sources listed in [`zule/zule_sources.txt`](../zule/zule_sources.txt), the
  single list of Zule's sources;
- for data kept for each task or schedule, a member in
  `zule_modules_task_data_t` or `zule_modules_schedule_data_t`, and its setting
  added to `ZULE_MODULES_TASK_DATA` or `ZULE_MODULES_SCHEDULE_DATA`; see
  [per-task and per-schedule storage](#per-task-and-per-schedule-storage);
- compile-time checks for any further features it requires;
- tests in `zule/modules/tests/`, listed in its `tests.cmake`, using the test
  port's scripted timebase.

Module handlers follow the hook rules: bounded and nonblocking, no calls to
Zule or port functions, and safe in the context of each hook they consume. Its
init may validate and prepare, but keeps accumulated results unless the module
documents otherwise. Per-task data is indexed by task ID, which equals the
task's index in the task table, and per-schedule data by schedule ID.
