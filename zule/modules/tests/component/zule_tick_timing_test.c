/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>

#include "zule.h"
#include "zule_test_port.h"
#include "zule_tick_timing.h"
#include "zule_tick_timing_hooks.h"

/* The tick timing module on its own: the test makes the calls the core would,
 * at times it chooses, so what the module measures is checked apart from what
 * produces the ticks. The core's part, that enabling the module dispatches to
 * it at all, is what the integration tests beside this one cover. At the test
 * port's 1 MHz timebase, the 100 us slot this uses is 100 counts. */

#define COUNTS_PER_SLOT 100U

static void check(uint64_t ticks, uint32_t max_late_counts, uint32_t max_early_counts,
                  uint32_t max_tick_counts) {
    zule_tick_timing_t timing;
    zule_tick_timing_get(&timing);
    assert(!zule_test_port_is_critical());
    assert(timing.ticks == ticks);
    assert(timing.max_late_counts == max_late_counts);
    assert(timing.max_early_counts == max_early_counts);
    assert(timing.max_tick_counts == max_tick_counts);
}

/* A tick that starts at start_counts and ends at end_counts. */
static void tick(uint32_t start_counts, uint32_t end_counts) {
    zule_tick_timing_tick_start(start_counts);
    zule_tick_timing_tick_end(end_counts);
}

int main(void) {
    zule_test_port_reset();
    zule_tick_timing_reset();
    assert(zule_tick_timing_init(100U) == ZULE_RESULT_OK);
    check(0U, 0U, 0U, 0U);

    /* The first tick is the reference the rest are measured against, so it
     * reports no deviation and is not counted. Its duration is measured all the
     * same: 1000 to 1030 is 30 counts. */
    tick(1000U, 1030U);
    check(0U, 0U, 0U, 30U);

    /* A tick exactly one slot later is on time, and counts. */
    tick(1000U + COUNTS_PER_SLOT, 1000U + COUNTS_PER_SLOT + 10U);
    check(1U, 0U, 0U, 30U);

    /* Fifteen counts late, with a longer handler: both are new maxima. */
    tick(1000U + (2U * COUNTS_PER_SLOT) + 15U, 1000U + (2U * COUNTS_PER_SLOT) + 55U);
    check(2U, 15U, 0U, 40U);

    /* The expected time follows the slot rather than the tick that was late, so
     * a tick five counts before the next slot is due reads as early. */
    tick(1000U + (3U * COUNTS_PER_SLOT) - 5U, 1000U + (3U * COUNTS_PER_SLOT));
    check(3U, 15U, 5U, 40U);

    /* Smaller deviations and a shorter handler leave the maxima where they are:
     * what the module keeps is the worst of the run. */
    tick(1000U + (4U * COUNTS_PER_SLOT) + 1U, 1000U + (4U * COUNTS_PER_SLOT) + 2U);
    check(4U, 15U, 5U, 40U);

    /* A reset clears the run. */
    zule_tick_timing_reset();
    check(0U, 0U, 0U, 0U);

    /* Initializing again takes the next tick as a fresh reference, so what
     * follows measures duration alone. A tick whose duration spans a timebase
     * wrap is measured by the difference: 0xFFFFFFF0 to 0x0000002F is 63
     * counts. */
    assert(zule_tick_timing_init(100U) == ZULE_RESULT_OK);
    tick(0xFFFFFFF0U, 0x0000002FU);
    check(0U, 0U, 0U, 63U);

    /* A timebase that cannot measure the slot in whole counts is refused, as is
     * one that reports no frequency at all. */
    zule_test_port_control.time_hz = 3U;
    assert(zule_tick_timing_init(100U) == ZULE_RESULT_INVALID_CONFIG);
    zule_test_port_control.time_hz = 0U;
    assert(zule_tick_timing_init(100U) == ZULE_RESULT_INVALID_CONFIG);

    assert(!zule_test_port_is_critical());
    return 0;
}
