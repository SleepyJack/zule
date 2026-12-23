# nucleo-f411re board support

Code shared by the examples' `nucleo-f411re` targets: ST's NUCLEO-F411RE, whose
STM32F411RE is a Cortex-M4 with 512 KiB of flash and 128 KiB of SRAM, and whose
on-board ST-LINK debugger both programs and debugs it over one USB cable.

It provides building blocks and knows nothing about the examples:

- [`startup.S`](startup.S): the vector table and reset entry, with weak
  exception handlers. Zule's Cortex-M port defines `SysTick_Handler`.
- [`board.c`](board.c): start-up, which initialises memory and runs `main()`.
- [`nucleo-f411re.ld`](nucleo-f411re.ld): the linker script, placing code in
  flash at `0x08000000` and data, heap and stack in SRAM.
- [`uart.c`](uart.c): the console, USART2, and the C library's calls on it, so
  `printf()` and friends reach it.
- [`board.cmake`](board.cmake): `example_nucleo_f411re_board()` adds all of the
  above to an example's executable, links newlib-nano with stub system calls,
  and writes a `.bin` beside the ELF file.

## The clock

The part resets into its internal 16 MHz oscillator, driving the core and the
buses undivided, so nothing here writes to the clock tree and the flash needs no
wait states. That is the frequency a target gives Zule as
`ZULE_PORT_CORTEX_M_SYSTICK_HZ`, and one SysTick count is 62.5 ns.

The internal oscillator is accurate to about a percent. Jitter is measured
against the same oscillator, so it is reported faithfully; an absolute frequency
is not, and the board's external oscillator and the PLL would be set up here
when that matters.

## The console

What an application prints goes to USART2 at 115200 baud, 8 bits, no parity,
one stop bit. The ST-LINK bridges that to the virtual serial port it presents
over the same USB cable, so a terminal on the host reads it:

```sh
screen /dev/ttyACM0 115200
```

Transmitting blocks until the character before it has gone, so output costs an
application real time, as it does on any board: at 115200 baud a character is
87 us, and a line of forty is 3.5 ms. A task that prints is spending its window
on it.

Output and errors share the one console, since the board has one. Semihosting
is not used: it answers only with a debugger attached, where this works from a
USB cable alone.

The C library reaches the console through `_write()`, and `uart.c` answers its
other calls on a stream rather than leaving them to the stub library, whose
answers always fail and say so at link time. Two of them decide how output is
buffered: told that the console is a character device, the library line-buffers
it, where a failed answer would have it buffer output as a file's and hold what
an application prints until a buffer fills. An example that wants no buffering
at all asks for that itself, as the ones that print do.

## Programming the board

The ST-LINK appears as a USB mass storage device, so the simplest way to
program the board is to copy the `.bin` onto it:

```sh
cp build/examples/minimal/nucleo-f411re/zule_minimal.bin /media/$USER/NOD_F411RE/
```

The board reprograms itself and starts running. [OpenOCD](https://openocd.org),
[pyOCD](https://pyocd.io) and `st-flash` program it over SWD instead, which is
also how a debugger attaches:

```sh
openocd -f board/st_nucleo_f4.cfg -c "program zule_minimal.elf verify reset exit"
```

None of these run in Zule's development container, which has no access to the
USB device; they run on the machine the board is plugged into.

## Watching it run

Most examples say what they are doing on the console. For one that does not,
such as [minimal](../../../minimal/README.md), OpenOCD or pyOCD serving GDB lets
`arm-none-eabi-gdb` attach to the running program, where the scheduler's state
is in `scheduler`, a file-scope object of `zule_scheduler.c`, whose
`cycle_count` and `slot` advance while ticks arrive.

The examples build optimized and without debug information, so a debugger can
name the functions on the stack but not the line a halted program is on. Build
with debug information to get the line tables:

```sh
python tools/build.py --debug --preset nucleo-f411re examples/minimal
```

The image that produces is the same one, byte for byte, because the debug
information goes in sections the board never receives, so what is already
flashed need not be flashed again: it is the `.elf` beside the `.bin` that
gains the lines, and that is what a debugger reads. Optimized code still steps
unevenly and reports variables the compiler kept nowhere, which is a reason to
read the assembly alongside the source rather than a sign that the build is
wrong.
