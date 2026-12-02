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

## No console

This board support prints nothing: the part's UART, and its route to the
ST-LINK's virtual serial port, are not set up here, and semihosting needs a
debugger attached to answer it. An application is therefore watched with a
debugger rather than read on a terminal.

## Programming the board

The ST-LINK appears as a USB mass storage device, so the simplest way to
program the board is to copy the `.bin` onto it:

```sh
cp ../../build/examples/minimal/nucleo-f411re/zule_minimal.bin /media/$USER/NOD_F411RE/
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

With OpenOCD or pyOCD serving GDB, `arm-none-eabi-gdb` attaches to the running
program, and the scheduler's state is in `scheduler`, a file-scope object of
`zule_scheduler.c`, whose `cycle_count` and `slot` advance while ticks arrive.

A debugger can also show the part's peripherals by name, including SysTick's
registers, given ST's System View Description for the part. The SVD is ST's to
distribute, so it is not kept here: it comes with ST's CMSIS device pack, or
from [cmsis-svd](https://github.com/cmsis-svd/cmsis-svd-data), and a debugger
is pointed at it in its own configuration, such as pyOCD's `--pack` or the
`svd` setting of a Cortex-Debug launch configuration.
