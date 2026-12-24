/* The console: USART2, which the board's ST-LINK bridges to the virtual serial
 * port it presents over USB, so a terminal on the host reads what an
 * application prints. The C library reaches it through _write(), so printf()
 * and friends need nothing of an application.
 *
 * Registers are declared here rather than taken from a vendor header, as the
 * Cortex-M port does for the core's own: this needs four of them, and a
 * dependency on a device pack would reach every build of the examples. */
#include <stdint.h>
#include <stddef.h>
#include <sys/stat.h>
#include <sys/types.h>

/* Reset and clock control: the clocks for port A and USART2. */
#define BOARD_RCC_AHB1ENR (*(volatile uint32_t *)0x40023830U)
#define BOARD_RCC_APB1ENR (*(volatile uint32_t *)0x40023840U)
#define BOARD_RCC_AHB1ENR_GPIOAEN (1U << 0U)
#define BOARD_RCC_APB1ENR_USART2EN (1U << 17U)

/* Port A: the mode of each pin, and the function selected for pins 0 to 7. */
#define BOARD_GPIOA_MODER (*(volatile uint32_t *)0x40020000U)
#define BOARD_GPIOA_AFRL (*(volatile uint32_t *)0x40020020U)

/* USART2. */
#define BOARD_USART2_SR (*(volatile uint32_t *)0x40004400U)
#define BOARD_USART2_DR (*(volatile uint32_t *)0x40004404U)
#define BOARD_USART2_BRR (*(volatile uint32_t *)0x40004408U)
#define BOARD_USART2_CR1 (*(volatile uint32_t *)0x4000440CU)
#define BOARD_USART2_SR_TXE (1U << 7U)
#define BOARD_USART2_CR1_UE (1U << 13U)
#define BOARD_USART2_CR1_TE (1U << 3U)

/* PA2 is USART2's transmit pin, on alternate function 7. */
#define BOARD_CONSOLE_PIN 2U
#define BOARD_CONSOLE_AF 7U
#define BOARD_PIN_MODE_ALTERNATE 2U

/* The divider for 115200 baud from the 16 MHz clock the part resets into,
 * which clocks USART2's bus undivided: 16000000 / (16 * 115200) is 8.68, which
 * the register holds as 8 whole parts and 11 sixteenths, for 115107 baud. */
#define BOARD_CONSOLE_BRR ((8U << 4U) | 11U)

void board_console_start(void);

void board_console_start(void) {
    BOARD_RCC_AHB1ENR |= BOARD_RCC_AHB1ENR_GPIOAEN;
    BOARD_RCC_APB1ENR |= BOARD_RCC_APB1ENR_USART2EN;

    BOARD_GPIOA_MODER &= ~(3U << (BOARD_CONSOLE_PIN * 2U));
    BOARD_GPIOA_MODER |= BOARD_PIN_MODE_ALTERNATE << (BOARD_CONSOLE_PIN * 2U);
    BOARD_GPIOA_AFRL &= ~(15U << (BOARD_CONSOLE_PIN * 4U));
    BOARD_GPIOA_AFRL |= BOARD_CONSOLE_AF << (BOARD_CONSOLE_PIN * 4U);

    /* Eight bits, no parity, one stop bit, which is the reset state. */
    BOARD_USART2_BRR = BOARD_CONSOLE_BRR;
    BOARD_USART2_CR1 = BOARD_USART2_CR1_UE | BOARD_USART2_CR1_TE;
}

static void board_console_put(char character) {
    /* A newline alone leaves a terminal's cursor where it was, so send the
     * carriage return a terminal expects with it. */
    if (character == '\n') {
        board_console_put('\r');
    }
    while ((BOARD_USART2_SR & BOARD_USART2_SR_TXE) == 0U) {
        /* The transmit register still holds the last character. */
    }
    BOARD_USART2_DR = (uint32_t)(unsigned char)character;
}

/* The C library's output, for every stream: there is one console, so what an
 * application prints and what it reports as an error both reach it. Sending a
 * character blocks until the one before it has gone, so output costs an
 * application real time, as it does on any board. */
ssize_t _write(int file, const char *data, size_t length);

ssize_t _write(int file, const char *data, size_t length) {
    (void)file;
    for (size_t index = 0U; index < length; ++index) {
        board_console_put(data[index]);
    }
    return (ssize_t)length;
}

/* The C library's other questions about a stream, which it asks of the console
 * because that is the only one here. Left to nosys they are answered by stubs
 * that always fail, each warning at link time that it does; answering them
 * instead says what is true of this board.
 *
 * _isatty() and _fstat() are the two that matter: the library asks them when it
 * first buffers a stream, and a failure leaves it buffering output as a file's,
 * which holds what an application prints until a buffer fills rather than
 * sending it as it goes. The console is a character device, which is what these
 * say, so the library line-buffers it; an example that wants no buffering at
 * all, as the ones that print do, still asks for that itself.
 *
 * The rest cannot be answered: the console is write-only, so a read is at its
 * end at once, and it is never closed or seeked. */
int _isatty(int file);
int _fstat(int file, struct stat *status);
int _close(int file);
off_t _lseek(int file, off_t offset, int whence);
ssize_t _read(int file, char *data, size_t length);

int _isatty(int file) {
    (void)file;
    return 1;
}

int _fstat(int file, struct stat *status) {
    (void)file;
    status->st_mode = (mode_t)S_IFCHR;
    return 0;
}

int _close(int file) {
    (void)file;
    return -1;
}

off_t _lseek(int file, off_t offset, int whence) {
    (void)file;
    (void)offset;
    (void)whence;
    return 0;
}

ssize_t _read(int file, char *data, size_t length) {
    (void)file;
    (void)data;
    (void)length;
    return 0;
}
