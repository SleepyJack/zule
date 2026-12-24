/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>

#include "zule.h"
#include "zule_schedule_definition.h"
#include "zule_test_port.h"

/* What the task read, to check against the run that produced it. */
static uint32_t first_read;
static uint32_t second_read;
static bool read_in_task;

static void sample(void) {
    /* A task reads the timebase the hooks are timestamped from. The test
     * port's count advances by one for each read, so two reads differ by one
     * and the difference measures the interval between them. */
    assert(zule_timebase_get(&first_read) == ZULE_RESULT_OK);
    assert(zule_timebase_get(&second_read) == ZULE_RESULT_OK);
    read_in_task = true;
    assert(zule_terminate() == ZULE_RESULT_OK);
}

static const zule_task_t tasks[] = {{.id = 0U, .function = sample}};
static const zule_window_t windows[] = {{&tasks[0], 0U, 1U}};
static const zule_schedule_t schedule = {
    .cycle_slots = 2U,
    .windows = windows,
    .window_count = sizeof(windows) / sizeof(windows[0]),
};
static const zule_schedule_definition_t definition = {
    .slot_us = 250U,
    .tasks = {tasks, sizeof(tasks) / sizeof(tasks[0])},
    .schedules = {&schedule, 1U},
};

const zule_schedule_definition_t *zule_schedule_definition_get(void) {
    return &definition;
}

int main(void) {
    zule_test_port_reset();
    assert(zule_timebase_hz() == 1000000U);

    /* The timebase runs with the scheduler, so there is nothing to read before
     * a run, and the caller's value is left alone. */
    uint32_t counts = 0xA5A5A5A5U;
    assert(zule_timebase_get(&counts) == ZULE_RESULT_NOT_INITIALIZED);
    assert(counts == 0xA5A5A5A5U);
    assert(zule_timebase_get(NULL) == ZULE_RESULT_INVALID_CONFIG);

    const zule_config_t config = {.on_fault = NULL, .schedule_id = 0U};
    assert(zule_configure(&config) == ZULE_RESULT_OK);
    assert(zule_run() == ZULE_RESULT_TERMINATED);

    assert(read_in_task);
    assert((second_read - first_read) == 1U);
    /* The reads came from the run, so they are behind the count it ended on. */
    assert((zule_test_port_control.time_counts - second_read) >= 1U);

    /* A null pointer is rejected whether or not a run is in progress, and the
     * timebase is unreadable again once the run has stopped. */
    assert(zule_timebase_get(NULL) == ZULE_RESULT_INVALID_CONFIG);
    counts = 0xA5A5A5A5U;
    assert(zule_timebase_get(&counts) == ZULE_RESULT_NOT_INITIALIZED);
    assert(counts == 0xA5A5A5A5U);
    return 0;
}
