# Minimal example

The smallest complete Zule application, and the one in the README's
[Writing an application](../../README.md#writing-an-application):

- [`main.c`](main.c): two tasks, `read_sensors` and `update_control`, a fault
  handler that keeps the fault report where a debugger can read it, and
  `zule_run()`.
- [`config/schedule.json`](config/schedule.json): a 100 ms cycle of ten 10 ms
  slots.
- [`CMakeLists.txt`](CMakeLists.txt): the integration, with no build settings,
  so Zule uses its defaults.

It uses no optional features and produces no output, so it can run on every
target. It runs until a fault or port error, when `zule_run()` returns and the
program exits nonzero; while it keeps running, its tasks meet their windows.

## Targets

| Target | Build and run |
| --- | --- |
| `posix` | `cmake --preset posix`, `cmake --build --preset posix`, then `../../build/examples/minimal/posix/zule_minimal`; stop it with Ctrl-C. |
| `qemu-mps2-an385` | `cmake --preset qemu-mps2-an385`, `cmake --build --preset qemu-mps2-an385`, then `qemu-system-arm -machine mps2-an385 -nographic -semihosting-config enable=on,target=native -kernel ../../build/examples/minimal/qemu-mps2-an385/zule_minimal`; stop it with Ctrl-A, then X. Its port settings give the board's 25 MHz clock. |
| `nucleo-f411re` | `cmake --preset nucleo-f411re`, `cmake --build --preset nucleo-f411re`, then copy `../../build/examples/minimal/nucleo-f411re/zule_minimal.bin` onto the board; it runs until reset. It produces no output on this target: the [board support](../common/targets/nucleo-f411re/README.md) sets up no console, so a debugger is how the run is watched. |

See [examples](../README.md#targets) for how targets work.
