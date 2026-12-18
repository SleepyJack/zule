# C coding guidelines

These conventions apply to the Zule scheduler (`zule/core/` and `zule/ports/`) and
to generated scheduler C, wherever that output is used. Example application code
should follow them where practical, but strict adherence is not required.

Apply them to new and changed code; report relevant existing deviations without
expanding the change into an unrelated cleanup. Update this document as decisions evolve.

## Language standard

Zule's code, including generated code, is C99, the baseline of MISRA C:2012.
Zule's targets compile as strict C99 with warnings as errors, so using a later
standard's features fails the build. Public headers must stay C99-compatible.

## MISRA C

Zule follows MISRA C:2012. The [static analysis](../TESTING.md#static-analysis)
enforces the rules that
Cppcheck's free MISRA addon checks, which are a subset of the guidelines, so a
clean build does not by itself establish full compliance. Generated code
follows the same rules; fix the generator, not its output.

## Static analysis findings

Resolve findings by changing the code. Suppress one only when that is not
possible, such as a tool false positive, and then inline, on the line before
it, with a comment giving the reason:

```c
/* Reason: <why the code is correct>. */
/* cppcheck-suppress <finding id> */
```

Intentionally breaking a MISRA rule is a deviation: besides the suppression,
record it with its rationale, following MISRA Compliance:2020. There are none.

## Formatting

[.clang-format](../.clang-format) is authoritative for layout. The style uses
four spaces, no tabs, attached opening braces, a 100-column limit, and pointer
stars next to variable names:

```c
const zule_window_t *window;

if (window != NULL) {
    window->task_function();
}
```

Use braces for every conditional and loop body. Run the standalone formatter
from the repository root with the development environment active:

```sh
python tools/format.py
python tools/format.py --check
```

Generated files are excluded by default. Check them explicitly and fix their
generator rather than editing generated output:

```sh
python tools/format.py --check build/examples/showcase/posix/zule_showcase_schedule/*.[ch]
```

## Naming and files

| Item | Convention | Example |
| --- | --- | --- |
| Project-defined types | `zule_..._t` | `zule_schedule_t` |
| Public functions and global symbols | `zule_...` | `zule_run()` |
| Enum constants and macros | `ZULE_...` | `ZULE_TASK_PENDING` |
| Headers | `zule_....h`; main public header is `zule.h` | `zule_schedule.h` |
| Scheduler source files | `zule_....c`, matching the component; public API implementation is `zule.c` | `zule_scheduler.c`, `zule_schedule.c` |
| Header guards | Uppercase filename with dots replaced by underscores | `ZULE_SCHEDULE_H` |
| Internal functions and objects | Descriptive snake case, with `static` linkage | `advance_window()` |
| Locals, parameters, and members | Descriptive snake case | `active_window` |

## Interfaces and visibility

- Export only intentional API symbols; give implementation-only functions and
  file-scope objects `static` linkage.
- Use `const` for access to immutable data.

## Integers, units, and initialization

- Use fixed-width integer types where the representation or range is part of
  the design contract, such as timing quantities, stored formats, and hardware
  interfaces. Use `size_t` for in-memory object sizes, array counts, and array
  indexes.
- Make units explicit in names, for example `start_slot`, `budget_slots`, and
  `slot_us`. Document any conversions and their overflow assumptions.
- State validation assumptions explicitly, including nonzero divisors, valid
  array indexes, and the lifetime of referenced configuration data.
- Avoid division and remainder (`/` and `%`) in code that runs on every tick or
  dispatch, including hooks and modules. Some targets, such as Cortex-M0 and
  M0+, have no divide instruction and call a library routine instead. Wrap
  counters by incrementing and comparing. Division is fine at initialization.
