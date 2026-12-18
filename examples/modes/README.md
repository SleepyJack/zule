# Modes example

Operating modes as [multiple schedules](../../doc/configuration.md#multiple-schedules),
a [switch](../../doc/application.md#switching-schedules) between them, and a
[stop](../../doc/application.md#stopping-the-scheduler) from a task:

- [`config/schedule.json`](config/schedule.json): three schedules of 10 ms slots
  sharing four tasks. `startup` is four slots: three idle, which absorb
  startup latency, then `mode_manager`. `operational` runs `sense` and
  `control`, with `mode_manager` in its last slot. `shutdown` is two slots, all of
  them `safe_state`: stopping is reserved time like any other work, and the
  cycle is no longer than the window, since the task ends the run rather than
  waiting for the next cycle.
- [`main.c`](main.c): the run starts with `startup`. The mode manager stands in
  for startup checks, then requests `operational`, which starts at slot 0 of the
  next cycle. The tasks print their names. After three operational cycles the
  mode manager requests `shutdown`, and `safe_state` puts the outputs in a safe
  state and calls `zule_terminate()`.

It uses no build settings. Unlike the [minimal](../minimal/README.md) and
[showcase](../showcase/README.md) examples, which run until a fault or port
error, it ends by itself: `zule_run()` returns `ZULE_RESULT_TERMINATED` and the
program exits 0 after about a third of a second.

## Targets

| Target | Build and run |
| --- | --- |
| `posix` | `cmake --preset posix`, `cmake --build --preset posix`, then `../../build/examples/modes/posix/zule_modes`; it stops itself. |
| `qemu-mps2-an385` | `cmake --preset qemu-mps2-an385`, `cmake --build --preset qemu-mps2-an385`, then `qemu-system-arm -machine mps2-an385 -nographic -semihosting-config enable=on,target=native -kernel ../../build/examples/modes/qemu-mps2-an385/zule_modes`; it stops itself, ending QEMU with its exit status. |
| `nucleo-f411re` | `cmake --preset nucleo-f411re`, `cmake --build --preset nucleo-f411re`, then copy `../../build/examples/modes/nucleo-f411re/zule_modes.bin` onto the board. Its output appears on the board's virtual serial port, at 115200 baud; see the [board support](../common/targets/nucleo-f411re/README.md). The board then sits idle, there being no host to exit to: the last line is how it reports a clean stop. |

See [examples](../README.md#targets) for how targets work.
