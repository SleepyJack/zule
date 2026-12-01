/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>

#include "zule.h"
#include "zule_schedule_definition.h"
#include "zule_scheduler.h"
#include "zule_test_port.h"

/* What the watchdog callback was told, in the order it was told. */
#define MAX_REPORTS 32U
static zule_watchdog_info_t reports[MAX_REPORTS];
static uint32_t report_count;

void zule_user_watchdog(const zule_watchdog_info_t *info) {
    assert(zule_test_port_is_critical());
    assert(info != NULL);
    if (report_count < MAX_REPORTS) {
        reports[report_count] = *info;
    }
    ++report_count;
}

static uint32_t task_calls;
static bool terminate_in_task;
static bool overrun_in_task;

static void first_task(void) {
    ++task_calls;
    if (terminate_in_task) {
        assert(zule_terminate() == ZULE_RESULT_OK);
        /* Ticks outlive the request, so the watchdog hears about the shutdown
         * before the run ends. */
        zule_test_port_fire_tick();
    }
    if (overrun_in_task) {
        /* Past the window, which faults, and then on, as a task that hangs
         * does: the ticks after the fault still report. */
        zule_test_port_fire_tick(); /* Slot 1, still within the window. */
        zule_test_port_fire_tick(); /* Slot 2: the window ends under the task. */
        zule_test_port_fire_tick();
    }
}

static const zule_task_t tasks[] = {{.id = 0U, .function = first_task}};
/* Two slots of budget, so a tick can pass while the task runs, and four in the
 * cycle, so a tick can pass after its window too. */
static const zule_window_t windows[] = {{&tasks[0], 0U, 2U}};
static const zule_schedule_t schedule = {
    .cycle_slots = 4U,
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

static void start(void) {
    zule_test_port_reset();
    report_count = 0U;
    task_calls = 0U;
    const zule_config_t config = {.on_fault = NULL, .schedule_id = 0U};
    assert(zule_configure(&config) == ZULE_RESULT_OK);
}

int main(void) {
    /* Every tick reports, with the slot and cycle it processed. */
    start();
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_OK);
    assert(zule_port_tick_init(definition.slot_us, zule_scheduler_tick) == ZULE_PORT_RESULT_OK);
    zule_test_port_fire_tick();                     /* Slot 0: release the task. */
    assert(zule_scheduler_run() == ZULE_RESULT_OK); /* Which runs and completes. */
    zule_test_port_fire_tick();                     /* Slot 1. */
    zule_test_port_fire_tick();                     /* Slot 2: its window ends. */
    zule_test_port_fire_tick();                     /* Slot 3. */
    zule_test_port_fire_tick();                     /* Slot 0 of cycle 1. */
    assert(report_count == 5U);
    for (uint32_t index = 0U; index < report_count; ++index) {
        assert(reports[index].state == ZULE_WATCHDOG_RUNNING);
        assert(reports[index].reason == ZULE_RESULT_OK);
    }
    assert((reports[0].slot == 0U) && (reports[0].cycle_count == 0U));
    assert((reports[3].slot == 3U) && (reports[3].cycle_count == 0U));
    /* The slot reported is the one the tick processed, not the one it left. */
    assert((reports[4].slot == 0U) && (reports[4].cycle_count == 1U));
    assert(zule_port_tick_stop() == ZULE_PORT_RESULT_OK);

    /* A dispatch missed faults, and every tick after it says so, since an
     * application that stops servicing is what resets the system. */
    start();
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_OK);
    assert(zule_port_tick_init(definition.slot_us, zule_scheduler_tick) == ZULE_PORT_RESULT_OK);
    zule_test_port_fire_tick(); /* Slot 0: release the task, which is not run. */
    zule_test_port_fire_tick(); /* Slot 1. */
    zule_test_port_fire_tick(); /* Slot 2: the window ends with it still pending. */
    zule_test_port_fire_tick();
    assert(report_count == 4U);
    assert(reports[0].state == ZULE_WATCHDOG_RUNNING);
    assert(reports[1].state == ZULE_WATCHDOG_RUNNING);
    assert(reports[2].state == ZULE_WATCHDOG_FAULTED);
    assert(reports[2].reason == ZULE_RESULT_DISPATCH_MISSED);
    /* And every tick after it, since the ticks outlive the fault. */
    assert(reports[3].state == ZULE_WATCHDOG_FAULTED);
    assert(reports[3].reason == ZULE_RESULT_DISPATCH_MISSED);
    assert(zule_port_tick_stop() == ZULE_PORT_RESULT_OK);

    /* A task that overruns faults and keeps running: the ticks it outlives
     * report the fault, which is the case a watchdog exists for. */
    start();
    overrun_in_task = true;
    assert(zule_run() == ZULE_RESULT_EXECUTION_OVERRUN);
    overrun_in_task = false;
    assert(task_calls == 1U);
    bool faulted_during_task = false;
    for (uint32_t index = 0U; index < report_count; ++index) {
        if (reports[index].state == ZULE_WATCHDOG_FAULTED) {
            assert(reports[index].reason == ZULE_RESULT_EXECUTION_OVERRUN);
            faulted_during_task = true;
        }
    }
    assert(faulted_during_task);

    /* A requested stop is not a failure: the ticks before the run ends say so,
     * and an application keeps servicing through an orderly shutdown. */
    start();
    terminate_in_task = true;
    assert(zule_run() == ZULE_RESULT_TERMINATED);
    terminate_in_task = false;
    bool terminating_seen = false;
    for (uint32_t index = 0U; index < report_count; ++index) {
        assert(reports[index].state != ZULE_WATCHDOG_FAULTED);
        if (reports[index].state == ZULE_WATCHDOG_TERMINATING) {
            assert(reports[index].reason == ZULE_RESULT_OK);
            terminating_seen = true;
        }
    }
    assert(terminating_seen);
    return 0;
}
