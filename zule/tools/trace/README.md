# Zule trace tools (draft)

Host tools for the [trace module](../../../doc/modules.md#trace): they read the
packets an application exports from a target and say what ran when.

The module and these tools are optional, and separate from the
[schedule tools](../schedule/README.md), which every application build runs to
generate its tables. Nothing here is needed to build an application, and
nothing here is imported by anything that is. The Python standard library is
all it needs.

## Usage

Run from this directory:

```sh
python -m zule_trace decode <schedule.json> <trace>
python -m zule_trace decode <schedule.json> <trace> --format perfetto > trace.json
```

The schedule is the one the trace ran, which gives the task and schedule names
and the windows that the IDs in a trace stand for. The trace is what the
application exported, as written by
[`zule_trace_pack()`](../../modules/api/zule_trace.h): either those packet
bytes, or a log of a console the application exported over, holding them as
base64 on lines marked `ZTRC64:`. Which one it is costs nothing to say — a
capture holding no marked line is read as bytes — so a target that writes a
file and one that has only a serial port decode the same way.

The CLI returns 0 when every packet read soundly, 1 when any did not or the
files could not be read, and 2 for command usage errors. What could not be read
goes to stderr, so a decoded trace on stdout is only ever the part that read.

## Decoding

`decode` reads a stream of packets, checking each one's CRC, and renders what
they hold:

```
12 events over 40.102 ms · slot 10 ms · timebase 1000000 Hz

        ms  event
     0.000  run_start       operational
     0.001  release         sense window 0 (slot 0)
     0.012  task_start      sense window 0 (slot 0)
     1.983  task_end        sense window 0 (slot 0)
    20.000  release         control window 1 (slot 2)
    20.011  task_start      control window 1 (slot 2)
    40.102  fault           EXECUTION_OVERRUN

task             runs  longest ms  worst wait ms
control             1           -          0.011
sense               1       1.971          0.012
control was still running where the trace ends
```

Each line is an event as the scheduler reported it, timed from the trace's
first. Timestamps wrap every 2^32 counts, so time is measured by the difference
between each event and the one before it, which is why a trace says how long it
covers but not when it began.

`--format perfetto` writes Chrome's trace event JSON instead, which
[Perfetto](https://ui.perfetto.dev)'s UI opens: each schedule becomes a group,
each task a track within the schedules it ran in, and each execution a span on
that track with its window and the wait before it. A run that switches schedules
therefore shows a task under each schedule it ran in.

Marks go where what they are about is. A release is on the track of the task it
released, before the span it precedes. What belongs to the run rather than to
one schedule is in a group named `run`, which leads the schedules: the start,
the schedule switches and a fault on its `schedule` track, and the ticks, which
a build records only if it is configured to, on its `ticks` track. A tick is a
span there, from its start to the end of its processing, the way an execution
is: drawn as two marks they land on top of each other, a tick's processing
being shorter than most timebases can tell.

A cycle is a span too, on a `cycles` track above the ticks, from one slot 0 to
the next, named for the schedule it ran under and carrying its number. It frames a turn
of the schedule for reading, and the spread of those spans is how steadily the
run kept time. Only a tick start says where a cycle begins, so a trace without
tick events has no cycles rather than guessed ones, and the cycles are numbered
within the trace: the scheduler's own count is not recorded, and a trace that
joined a run late never saw the cycles before it.

Spans are named for what a viewer should count together, since Perfetto's
statistics group them by name: an execution by its task, and every tick simply
`tick`, so one selection covers the ticks of a run rather than the ticks of one
slot. A cycle is named for its schedule rather than simply `cycle`, since two
schedules have two cycle lengths and counting those together would average a
distribution with no single shape. What each span was about — the window, the wait before it, the slot a
tick processed — is in its arguments, which a selected span shows.

A span's duration is what the target's timebase measured, so a task shorter than
one count reads as zero, and Perfetto draws it as a mark rather than a bar. That
is a resolution to raise on the target, not a missing event.

A trace names windows by index into whichever schedule was active, and says
which: a run records the schedule it started in, and a switch records each
change after that. A trace whose build does not record run starts, or whose ring
has overwritten it, is read against the first schedule by name — the one
`zule_run()` starts without configuration — and `--started-in <name>` says
otherwise. A run start that disagrees with what was assumed is reported, and the
trace is believed.

## What a trace cannot say

IDs belong to a build: adding, removing or renaming a task may change them, as
[task names and IDs](../../../doc/configuration.md#task-names-and-ids)
describes. Decoding a trace against a different schedule than it ran gives wrong
names rather than an error, though a window whose task disagrees with the trace,
or an index the schedule has not got, is reported.

A packet that fails its CRC, ends short, or carries an unknown version is
reported and skipped: the rest of the stream still decodes, since each packet
stands alone. Bytes that are not a packet are passed over a byte at a time,
looking for the next `ZTRC`, so a capture that began mid-stream still yields
what followed.

## Development

The tests need no target and no capture: they build packets from the layout in
[`zule_trace.h`](../../modules/api/zule_trace.h), so the two implementations of
the format are checked against the format rather than against each other.

```sh
python -m unittest discover -s tests -v
```
