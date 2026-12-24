/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdint.h>

#include "zule.h"
#include "zule_modules_schedule_data.h"
#include "zule_modules_task_data.h"
#include "zule_schedule_definition.h"
#include "zule_task_stats.h"
#include "zule_task_stats_hooks.h"
#include "zule_test_port.h"

/* The task statistics module on its own: the test makes the calls the core
 * would, so what the module does with an event sequence is checked apart from
 * what produces it. The core's part, that enabling the module dispatches to it
 * at all, is what the integration tests beside this one cover. */

/* Two tasks and two schedules, which the module indexes by ID. The tasks never
 * run here: only their IDs reach the module. */
static void task(void) {
}

static const zule_task_t tasks[] = {
    {.id = 0U, .function = task},
    {.id = 1U, .function = task},
};
static const zule_window_t windows[] = {{&tasks[0], 0U, 1U}, {&tasks[1], 1U, 1U}};
static const zule_schedule_t schedules[] = {
    {2U, windows, sizeof(windows) / sizeof(windows[0])},
    {2U, windows, sizeof(windows) / sizeof(windows[0])},
};

static const zule_schedule_definition_t definition = {
    .slot_us = 100U,
    .tasks = {tasks, sizeof(tasks) / sizeof(tasks[0])},
    .schedules = {schedules, sizeof(schedules) / sizeof(schedules[0])},
};

const zule_schedule_definition_t *zule_schedule_definition_get(void) {
    return &definition;
}

/* What the generated schedule defines: one entry per task. */
zule_modules_task_data_t *zule_modules_task_data_get(void) {
    static zule_modules_task_data_t data[sizeof(tasks) / sizeof(tasks[0])];
    return data;
}

/* What the generated schedule defines: one entry per schedule. */
zule_modules_schedule_data_t *zule_modules_schedule_data_get(void) {
    static zule_modules_schedule_data_t data[sizeof(schedules) / sizeof(schedules[0])];
    return data;
}

/* One task's execution, as the core reports it: released, started, ended. */
static void execute(uint32_t task_id, uint32_t release_counts, uint32_t start_counts,
                    uint32_t end_counts) {
    zule_task_stats_tick_task_release(release_counts);
    zule_task_stats_task_start(start_counts, task_id);
    zule_task_stats_task_end(end_counts, task_id);
}

static void check_task(uint32_t task_id, uint64_t executions, uint64_t total_counts,
                       uint32_t min_counts, uint32_t max_counts, uint32_t max_latency_counts) {
    zule_task_stats_t stats;
    assert(zule_task_stats_get(task_id, &stats));
    assert(!zule_test_port_is_critical());
    assert(stats.executions == executions);
    assert(stats.total_execution_counts == total_counts);
    assert(stats.min_execution_counts == min_counts);
    assert(stats.max_execution_counts == max_counts);
    assert(stats.max_dispatch_latency_counts == max_latency_counts);
}

static void check_summary(uint32_t schedule_id, uint64_t cycles, uint64_t busy_counts,
                          uint32_t max_cycle_busy_counts) {
    zule_task_stats_summary_t summary;
    assert(zule_task_stats_summary_get(schedule_id, &summary));
    assert(!zule_test_port_is_critical());
    assert(summary.cycles == cycles);
    assert(summary.busy_counts == busy_counts);
    assert(summary.max_cycle_busy_counts == max_cycle_busy_counts);
}

int main(void) {
    zule_test_port_reset();
    zule_task_stats_reset();
    zule_task_stats_init(0U);

    /* Nothing has run, so every total is zero and no cycle has completed. */
    check_task(0U, 0U, 0U, 0U, 0U, 0U);
    check_summary(0U, 0U, 0U, 0U);

    /* The run's first cycle. A task released at 10 and started at 20 waited 10
     * counts; running from 20 to 50 took 30. */
    zule_task_stats_tick_start(0U);
    execute(0U, 10U, 20U, 50U);
    check_task(0U, 1U, 30U, 30U, 30U, 10U);
    /* Finished executions count toward the schedule at once; the cycle's
     * busiest time is only known once the cycle completes. */
    check_summary(0U, 0U, 30U, 0U);

    /* A second task in the same cycle, released and started with no wait. */
    execute(1U, 100U, 100U, 140U);
    check_task(1U, 1U, 40U, 40U, 40U, 0U);

    /* The next cycle completes the first: two executions, 70 counts busy. */
    zule_task_stats_tick_start(1U);
    check_summary(0U, 1U, 70U, 70U);

    /* A shorter execution lowers the minimum and leaves the maximum; a longer
     * wait raises the latency. */
    execute(0U, 200U, 225U, 235U);
    check_task(0U, 2U, 40U, 10U, 30U, 25U);

    /* An execution that spans a timebase wrap is measured by the difference,
     * not by the counts themselves: 0xFFFFFFF0 to 0x0000000F is 31 counts. */
    execute(1U, 0xFFFFFFF0U, 0xFFFFFFF0U, 0x0000000FU);
    check_task(1U, 2U, 71U, 31U, 40U, 0U);

    /* A switch follows the tick start that completed the previous schedule's
     * last cycle, which is where the core places it, so the cycle after it is
     * the first to count toward the new schedule. The 41 counts of the cycle
     * just completed do not beat the 70 of the first. */
    zule_task_stats_tick_start(2U);
    check_summary(0U, 2U, 111U, 70U);
    zule_task_stats_tick_schedule_switch(1U);
    execute(0U, 0U, 0U, 20U);
    zule_task_stats_tick_start(3U);
    check_summary(1U, 1U, 20U, 20U);
    /* What the first schedule accumulated stays as it was. */
    check_summary(0U, 2U, 111U, 70U);

    /* A schedule or task the definition does not name is refused, and leaves
     * what was passed in untouched. */
    zule_task_stats_t untouched = {.executions = 7U};
    assert(!zule_task_stats_get(2U, &untouched));
    assert(!zule_task_stats_get(UINT32_MAX, &untouched));
    assert(untouched.executions == 7U);
    zule_task_stats_summary_t untouched_summary = {.cycles = 7U};
    assert(!zule_task_stats_summary_get(2U, &untouched_summary));
    assert(!zule_task_stats_summary_get(UINT32_MAX, &untouched_summary));
    assert(untouched_summary.cycles == 7U);

    /* A reset clears every task and every schedule. */
    zule_task_stats_reset();
    check_task(0U, 0U, 0U, 0U, 0U, 0U);
    check_task(1U, 0U, 0U, 0U, 0U, 0U);
    check_summary(0U, 0U, 0U, 0U);
    check_summary(1U, 0U, 0U, 0U);

    assert(!zule_test_port_is_critical());
    return 0;
}
