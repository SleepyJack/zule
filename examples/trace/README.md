# Trace example

A run captured by the [trace module](../../doc/modules.md#trace) and written out
for the [trace tools](../../zule/tools/trace/README.md), end to end: the
application records, exports, and the host decodes.

- [`config/schedule.json`](config/schedule.json): two schedules of 10 ms slots
  sharing three tasks. `startup` is four slots, the last of them
  `mode_manager`. `operational` is ten: `sense` at slot 0, `control` at slot 2,
  and `mode_manager` in the last slot, where it sees each cycle end.
- [`config/zule_user_config.h`](config/zule_user_config.h): the trace module,
  with every kind of event recorded, the ticks included. Those are off by
  default, because they are the bulk of a trace; this example turns them on to
  show the whole picture once.
- [`main.c`](main.c): the run starts in `startup` and switches to
  `operational`. The tasks hold their windows for plausible, uneven times, so
  the timeline has something to show, watching
  [`zule_timebase_get()`](../../doc/application.md#reading-the-timebase) rather
  than sleeping, which a board cannot do. After three operational cycles the
  mode manager arms an overrun, and the next `control` run takes 42 ms of its
  30 ms budget, so the window ends under it. That faults, which freezes the
  trace, and `main()` reads the events and exports them as packets through the
  target's [`trace_sink.h`](trace_sink.h).

The overrun is this example's successful end: `zule_run()` returns
`ZULE_RESULT_EXECUTION_OVERRUN` and the program exits 0 after about four tenths
of a second, having written the trace.

## Sizing the trace

The trace holds the whole run, from its first tick to the fault, which takes
sizing the ring for the run rather than for a window of it. A tick costs two
events and a task's run three, so this run records:

| Part of the run | Events |
| --- | --- |
| 40 slots ticked: 4 of `startup`, 30 of three operational cycles, 6 before the overrun | 79 |
| 12 task runs: released, started, ended | 35 |
| The run start, the schedule switch, and the fault | 3 |
| Total | 117 |

Two of those are a slot and a run cut short: the tick the fault ended has no
`tick_end`, and the `control` that overran has no `task_end`.

`ZULE_CONFIG_TRACE_EVENTS` is 256, so the run fits with room to spare, and the
example reports what it used: `117 of 256 events held`. A trace that had filled
would say so, holding the tail of the run rather than all of it. At eight bytes
an event that ring is 2 KB, which is the trade: a trace that covers a whole run
costs memory in proportion to the run, where a fault trace sized for the last
few windows costs almost nothing. The ticks are most of it — a build that
leaves them off, as the defaults do, records 38 events for this run rather than
117.

## Reading the capture

[`capture/`](capture) holds a run of this example on `qemu-mps2-an385`, so the
output can be read without building anything:

- [`trace.ztrc`](capture/trace.ztrc): the console the run exported over, which
  is what a target with one serial port gives: the packets, among the 313 bytes
  the example printed.
- [`trace.perfetto.json`](capture/trace.perfetto.json): the same run decoded,
  which [Perfetto](https://ui.perfetto.dev)'s UI opens. The `run` group holds
  the run's own events, and a span for each tick's processing; each schedule's
  group holds the tasks that ran in it, with `mode_manager` under both
  schedules it ran in.
- [`trace.txt`](capture/trace.txt): the same run as lines, which starts:

```
117 events over 400.000 ms · slot 10 ms · timebase 25000000 Hz

        ms  event
     0.000  run_start       startup
    10.000  tick_start      slot 0
    10.000  tick_end
    ...
    40.000  release         mode_manager window 0 (slot 3)
    40.000  task_start      mode_manager window 0 (slot 3)
    40.710  task_end        mode_manager window 0 (slot 3)
    50.000  schedule_switch operational
    ...
   400.000  fault           EXECUTION_OVERRUN
```

The capture comes from the target rather than the host because the timebase
there is SysTick at 25 MHz, where the host's is a microsecond: a tick's
processing measures in hundreds of nanoseconds instead of rounding to zero or
one microsecond, and a task holds its window to the count rather than to what
the host's scheduler allowed. Under QEMU's `-icount shift=0`, which is how CI
runs it, the run is also deterministic: the same build writes the same bytes
every time.

That makes it reproducible rather than asserted on. The files are refreshed
deliberately rather than by a build, so they stay a stable thing to link to,
and CI proves the path by running and decoding afresh on both targets instead
of comparing against them — a comparison would fail for every change that
moves a cycle, which is most changes to the core. To record your own:

```sh
cmake --preset posix && cmake --build --preset posix
../../build/examples/trace/posix/zule_trace > my-trace.ztrc
cd ../../zule/tools/trace
python -m zule_trace decode ../../../examples/trace/config/schedule.json \
    ../../../examples/trace/my-trace.ztrc --started-in startup
```

The capture is the console, so a board is recorded the same way, by logging the
serial port it prints to — with the terminal in raw mode, since the packets are
bytes and a terminal that translates them would corrupt one.

The decoder needs `--started-in` only when a trace has no run start to say
which schedule a run began in; this one has, so the option merely agrees with
it. Without it the first schedule by name is assumed, and the trace is believed
and the disagreement reported.

## Targets

| Target | Build and run |
| --- | --- |
| `posix` | `cmake --preset posix`, `cmake --build --preset posix`, then `../../build/examples/trace/posix/zule_trace > my-trace.ztrc`; it stops itself at the overrun. |
| `qemu-mps2-an385` | `cmake --preset qemu-mps2-an385`, `cmake --build --preset qemu-mps2-an385`, then `qemu-system-arm -machine mps2-an385 -nographic -semihosting-config enable=on,target=native -icount shift=0,sleep=off -kernel ../../build/examples/trace/qemu-mps2-an385/zule_trace > my-trace.ztrc`; its console reaches the host through semihosting, and it ends QEMU with its exit status. |

The example needs nothing of a target but the timebase and somewhere to put
bytes. Where that is belongs to the target, so each one implements
[`trace_sink.h`](trace_sink.h): on `posix` and `qemu-mps2-an385` alike that is
`fwrite()` to standard output, four lines either way, and a board writes to its
serial port.

The packets go out as they were packed, which is the one requirement a sink
has. A board's console translates a newline into a carriage return and a
newline for a terminal's sake, which would corrupt a packet, so its sink writes
past that translation rather than through it — the text path's convenience has
no business on the byte path.

The timings a target run reports are QEMU's. With `-icount shift=0` the guest
executes an instruction per nanosecond, which is far faster than the 25 MHz
SysTick those instructions are timed against, so the scheduler's own work — a
tick's processing, the latency before a task — reads as a smaller share of a
slot than hardware would give.

See [examples](../README.md#targets) for how targets work.
