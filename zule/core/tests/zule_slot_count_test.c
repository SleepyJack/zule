/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include "zule.h"
#include "zule_schedule_definition.h"
#include "zule_scheduler.h"
#include "zule_test_port.h"

/* The slot count: slots elapsed since initialization, which an application uses
 * to time its own work in units of the schedule. The point of the count is that
 * it follows slots alone, so it is unaffected by cycle length and by schedule
 * switches, and a task placed at uneven intervals can still measure time with
 * it. */

/* What each task read, in the order the tasks ran. */
static uint32_t readings[16];
static size_t reading_count;

/* Set for the run that goes through the public API, where zule_run() is in
 * progress, so the public getter is readable and the task can stop the run. */
static bool public_run;
/* Set for the run where the task overruns its window, which faults. */
static bool overrun_in_task;
/* Set for the run where the task requests the other schedule, which takes
 * effect at the next cycle start rather than at once. */
static bool request_in_task;
/* The count while the fault was latched, and after further ticks. */
static uint32_t count_at_fault;
static uint32_t count_after_fault;

static void record(void) {
    assert(!zule_test_port_is_critical());
    uint32_t slots = 0xA5A5A5A5U;
    assert(zule_scheduler_slot_count_get(&slots) == ZULE_RESULT_OK);
    if (public_run) {
        /* The public getter reads the same count during a run. */
        uint32_t public_slots = 0U;
        assert(zule_slot_count_get(&public_slots) == ZULE_RESULT_OK);
        assert(public_slots == slots);
    }
    assert(reading_count < (sizeof(readings) / sizeof(readings[0])));
    readings[reading_count] = slots;
    ++reading_count;
}

static void task_a(void) {
    record();
    if (public_run) {
        assert(zule_terminate() == ZULE_RESULT_OK);
    }
    if (request_in_task) {
        request_in_task = false;
        assert(zule_scheduler_schedule_request(1U) == ZULE_RESULT_OK);
    }
    if (overrun_in_task) {
        /* The tick that ends the window finds the task still running, which
         * faults. A faulted tick retires work without advancing time, so the
         * count stops with the rest of the scheduler's clock. */
        assert(zule_scheduler_tick() == ZULE_RESULT_EXECUTION_OVERRUN);
        assert(zule_scheduler_slot_count_get(&count_at_fault) == ZULE_RESULT_OK);
        (void)zule_scheduler_tick();
        (void)zule_scheduler_tick();
        assert(zule_scheduler_slot_count_get(&count_after_fault) == ZULE_RESULT_OK);
    }
}

static void task_b(void) {
    record();
}

static const zule_task_t tasks[] = {
    {.id = 0U, .function = task_a},
    {.id = 1U, .function = task_b},
};

/* Two schedules of different cycle lengths, each releasing its task at slot 0,
 * so a switch changes how far apart the releases are while the count keeps
 * following slots. */
static const zule_window_t windows_0[] = {{&tasks[0], 0U, 1U}};
static const zule_window_t windows_1[] = {{&tasks[1], 0U, 1U}};
static const zule_schedule_t schedules[] = {
    {4U, windows_0, sizeof(windows_0) / sizeof(windows_0[0])},
    {3U, windows_1, sizeof(windows_1) / sizeof(windows_1[0])},
};
static const zule_schedule_definition_t definition = {
    .slot_us = 100U,
    .tasks = {tasks, sizeof(tasks) / sizeof(tasks[0])},
    .schedules = {schedules, sizeof(schedules) / sizeof(schedules[0])},
};

const zule_schedule_definition_t *zule_schedule_definition_get(void) {
    return &definition;
}

/* Deliver a tick, then dispatch any pending task. */
static void step(void) {
    (void)zule_scheduler_tick();
    (void)zule_scheduler_run();
}

static void steps(uint32_t count) {
    for (uint32_t index = 0U; index < count; ++index) {
        step();
    }
}

int main(void) {
    /* The count belongs to a run, so there is nothing to read before one, and
     * the caller's value is left alone. */
    uint32_t slots = 0xA5A5A5A5U;
    assert(zule_slot_count_get(&slots) == ZULE_RESULT_NOT_INITIALIZED);
    assert(slots == 0xA5A5A5A5U);
    assert(zule_slot_count_get(NULL) == ZULE_RESULT_INVALID_CONFIG);
    assert(zule_scheduler_slot_count_get(&slots) == ZULE_RESULT_NOT_INITIALIZED);
    assert(slots == 0xA5A5A5A5U);

    /* Through the public API: the task runs in the first slot, so one tick has
     * completed and the count is 1. */
    zule_test_port_reset();
    reading_count = 0U;
    public_run = true;
    const zule_config_t config = {.on_fault = NULL, .schedule_id = 0U};
    assert(zule_configure(&config) == ZULE_RESULT_OK);
    assert(zule_run() == ZULE_RESULT_TERMINATED);
    public_run = false;
    assert(reading_count == 1U);
    assert(readings[0] == 1U);

    /* And unreadable again once the run has stopped. */
    slots = 0xA5A5A5A5U;
    assert(zule_slot_count_get(&slots) == ZULE_RESULT_NOT_INITIALIZED);
    assert(slots == 0xA5A5A5A5U);
    assert(zule_slot_count_get(NULL) == ZULE_RESULT_INVALID_CONFIG);

    /* A new run starts the count again, before any tick. */
    zule_test_port_reset();
    reading_count = 0U;
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_OK);
    assert(zule_scheduler_slot_count_get(&slots) == ZULE_RESULT_OK);
    assert(slots == 0U);

    /* A cycle of schedule 0, four slots, then a switch to schedule 1, whose
     * cycle is three. Each schedule releases its task once per cycle, so the
     * releases are four slots apart and then three, and the count follows the
     * slots through the switch: no multiple of either cycle length describes
     * both gaps. The request comes from the task, so it takes effect at the
     * next cycle start rather than at the first tick. */
    request_in_task = true;
    steps(8U);
    const uint32_t expected[] = {1U, 5U, 8U};
    assert(reading_count == (sizeof(expected) / sizeof(expected[0])));
    for (size_t index = 0U; index < reading_count; ++index) {
        assert(readings[index] == expected[index]);
    }
    /* Eight ticks, eight slots, whatever the cycles they fell in. */
    assert(zule_scheduler_slot_count_get(&slots) == ZULE_RESULT_OK);
    assert(slots == 8U);

    /* A fault stops the count, and the ticks that continue after it leave the
     * count where the fault found it. */
    zule_test_port_reset();
    reading_count = 0U;
    overrun_in_task = true;
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_OK);
    step();
    overrun_in_task = false;
    assert(reading_count == 1U);
    assert(readings[0] == 1U);
    assert(count_at_fault == 1U);
    assert(count_after_fault == count_at_fault);
    assert(zule_scheduler_slot_count_get(&slots) == ZULE_RESULT_OK);
    assert(slots == count_at_fault);
    return 0;
}
