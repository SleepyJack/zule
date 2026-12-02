/* Board support for the NUCLEO-F411RE: start-up, and the clock the scheduler's
 * timebase is counted in.
 *
 * The clock is the one the part resets into: the internal 16 MHz oscillator,
 * driving the core and the buses undivided, so nothing here writes to the clock
 * tree and the flash needs no wait states. That is the frequency a target gives
 * Zule as ZULE_PORT_CORTEX_M_SYSTICK_HZ. The internal oscillator is accurate to
 * about a percent, which measures jitter faithfully, being measured against
 * itself, but is not a reference for an absolute frequency; the board's external
 * oscillator and the PLL would be configured here when that matters.
 *
 * The console is USART2, which the board's ST-LINK presents to the host as a
 * virtual serial port; see uart.c. */
#include <stdint.h>

/* From the linker script. */
extern uint32_t board_data_start[];
extern uint32_t board_data_end[];
extern uint32_t board_data_load[];
extern uint32_t board_bss_start[];
extern uint32_t board_bss_end[];

/* From uart.c. */
void board_console_start(void);

int main(void);
void board_start(void);
void board_unexpected_exception(void);

/* Called from Reset_Handler: initialise data and bss and the console, then run
 * the application. A bare-metal application does not return; if one does, there
 * is nothing to return to, so this waits for the debugger or the reset
 * button. */
void board_start(void) {
    const uint32_t *source = board_data_load;
    for (uint32_t *word = board_data_start; word < board_data_end; ++word) {
        *word = *source;
        ++source;
    }
    for (uint32_t *word = board_bss_start; word < board_bss_end; ++word) {
        *word = 0U;
    }
    board_console_start();
    (void)main();
    for (;;) {
    }
}

/* An exception nothing handles, such as a hard fault. This stops here for a
 * debugger to find, rather than resetting and losing the state that explains
 * it: an exception is not the console's to report, since the fault may be what
 * broke it. */
void board_unexpected_exception(void) {
    for (;;) {
    }
}
