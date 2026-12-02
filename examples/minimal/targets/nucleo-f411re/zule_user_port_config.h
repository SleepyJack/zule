#ifndef ZULE_USER_PORT_CONFIG_H
#define ZULE_USER_PORT_CONFIG_H

/* The STM32F411RE resets into its internal 16 MHz oscillator, undivided, which
 * clocks the core and so SysTick; see the board support. */
#define ZULE_PORT_CORTEX_M_SYSTICK_HZ 16000000U

#endif
