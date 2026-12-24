# Examples

Complete Zule applications, each a standalone CMake project in the user domain
(see [ownership](../doc/architecture.md#ownership)). Each has a different
purpose, and each lists the targets it runs on.

| Example | Purpose | Targets |
| --- | --- | --- |
| [`minimal`](minimal/README.md) | The smallest complete application: tasks, a fault handler, and `zule_run()`, with no optional features and no output. | `posix`, `qemu-mps2-an385`, `nucleo-f411re` |
| [`showcase`](showcase/README.md) | A tour of Zule's features, with task names, the tick timing check, and the modules' timing reports printed with the C library's `printf`. What [Getting started](../README.md#getting-started) runs. | `posix`, `qemu-mps2-an385`, `nucleo-f411re` |
| [`modes`](modes/README.md) | Operating modes as multiple schedules: a startup schedule, and a mode manager that switches to the operational one. | `posix`, `qemu-mps2-an385`, `nucleo-f411re` |
| [`trace`](trace/README.md) | The [trace module](../doc/modules.md#trace) end to end: a run recorded with every kind of event, a deliberate overrun that freezes it, and the trace written out for the [host tools](../zule/tools/trace/README.md). Carries a [recorded capture](trace/capture) to read without building. | `posix`, `qemu-mps2-an385` |

## Targets

A target is a port and the hardware or host it runs on.

Each example has a CMake preset for each of its targets, named after the target,
and builds to `build/examples/<example>/<target>/`:

```sh
python tools/build.py --preset <target> examples/<example>
```

Each example is an ordinary CMake project, and
[`tools/build.py`](../tools/build.py) runs `cmake --preset <target>` and
`cmake --build --preset <target>` in it, which is what to select in an editor
or a debugger instead.

The example keeps its own build settings, `zule_user_config.h`, and the target
keeps the port settings, `zule_user_port_config.h`, as each belongs to a
different part of an application. When several examples run on the same
hardware, the code they share, such as startup code or a device driver, goes in
`common/targets/<target>/`, which provides building blocks and knows nothing
about the examples.

| Target | Port | Notes |
| --- | --- | --- |
| `posix` | [POSIX](../zule/ports/posix/README.md) | The host, with no real-time guarantees. Runs until the application stops, or until Ctrl-C. |
| `qemu-mps2-an385` | [Cortex-M](../zule/ports/cortex_m/README.md) | QEMU's emulation of Arm's MPS2 board with a Cortex-M3, using the [board support](common/targets/qemu-mps2-an385/README.md) in `common/targets/`. Needs the Arm GNU toolchain and QEMU, which the development image has. An application's exit status becomes QEMU's, so a fault ends QEMU with a failure; an application that does not stop runs until Ctrl-A, then X. |
| `nucleo-f411re` | [Cortex-M](../zule/ports/cortex_m/README.md) | ST's NUCLEO-F411RE board, a Cortex-M4 at the part's reset clock of 16 MHz, using the [board support](common/targets/nucleo-f411re/README.md) in `common/targets/`. Needs the Arm GNU toolchain, which the development image has, and the board itself: building produces a `.bin` to program it with, which happens outside the container. Output goes to the board's virtual serial port over the same USB cable. |

On `qemu-mps2-an385`, output goes to QEMU's standard output through
semihosting.
