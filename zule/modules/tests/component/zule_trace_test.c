/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stddef.h>
#include <stdint.h>

#include "zule.h"
#include "zule_schedule_definition.h"
#include "zule_test_port.h"
#include "zule_trace.h"
#include "zule_trace_hooks.h"

/* The trace module on its own: the test makes the calls the core would, so what
 * the module records is checked apart from what produces the events. The core's
 * part, that enabling the module dispatches to it at all, is what the
 * integration tests beside this one cover.
 *
 * Built with a ring of four events, which the default event set fills in one
 * cycle, so what a full ring does is checked here rather than inferred. */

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

static void check_event(const zule_trace_event_t *event, zule_trace_kind_t kind,
                        uint32_t time_counts, uint8_t task_id, uint16_t detail) {
    assert(event->kind == (uint8_t)kind);
    assert(event->time_counts == time_counts);
    assert(event->task_id == task_id);
    assert(event->detail == detail);
}

int main(void) {
    zule_test_port_reset();
    zule_trace_reset();

    /* Initialization records the run and the schedule it starts in, at the time
     * the port reads, since no event carries that otherwise. */
    zule_test_port_control.time_counts = 1000U;
    assert(zule_trace_init(&definition, 0U) == ZULE_RESULT_OK);

    zule_trace_info_t info;
    zule_trace_info_get(&info);
    assert(!zule_test_port_is_critical());
    assert(info.capacity == 4U);
    assert(info.held == 1U);
    assert(info.slot_us == definition.slot_us);
    assert(info.timebase_hz == zule_test_port_control.time_hz);
    assert(!info.frozen);
    /* The kinds this build records, and only those. */
    assert((info.kinds & (1U << ZULE_TRACE_RUN_START)) != 0U);
    assert((info.kinds & (1U << ZULE_TRACE_TASK_START)) != 0U);
    assert((info.kinds & (1U << ZULE_TRACE_TICK_START)) == 0U);

    /* One task released, run, and ended: three events, filling the ring. */
    zule_trace_tick_task_release(1100U, 0U, 0U);
    zule_trace_task_start(1110U, 0U, 0U);
    zule_trace_task_end(1150U, 0U, 0U);
    zule_trace_info_get(&info);
    assert(info.held == 4U);

    /* Reading needs a frozen trace: until then the events are the producer's. */
    zule_trace_event_t events[8];
    assert(zule_trace_read(events, 8U) == 0U);
    zule_trace_freeze();
    zule_trace_info_get(&info);
    assert(info.frozen);
    assert(zule_trace_read(events, 8U) == 4U);
    check_event(&events[0], ZULE_TRACE_RUN_START, 1000U, ZULE_TRACE_NO_TASK, 0U);
    check_event(&events[1], ZULE_TRACE_TICK_TASK_RELEASE, 1100U, 0U, 0U);
    check_event(&events[2], ZULE_TRACE_TASK_START, 1110U, 0U, 0U);
    check_event(&events[3], ZULE_TRACE_TASK_END, 1150U, 0U, 0U);

    /* Reading everything held frees the ring and recording goes on. */
    zule_trace_info_get(&info);
    assert(!info.frozen);
    assert(info.held == 0U);

    /* A full ring overwrites its oldest event rather than dropping the newest,
     * so what is held is the tail of the run: five events into a ring of four
     * leave the last four, in order. */
    zule_trace_tick_task_release(2000U, 1U, 1U);
    zule_trace_task_start(2010U, 1U, 1U);
    zule_trace_task_end(2020U, 1U, 1U);
    zule_trace_tick_schedule_switch(2030U, 1U);
    zule_trace_tick_task_release(2100U, 0U, 0U);
    zule_trace_freeze();
    zule_trace_info_get(&info);
    assert(info.held == 4U);
    assert(zule_trace_read(events, 8U) == 4U);
    check_event(&events[0], ZULE_TRACE_TASK_START, 2010U, 1U, 1U);
    check_event(&events[1], ZULE_TRACE_TASK_END, 2020U, 1U, 1U);
    check_event(&events[2], ZULE_TRACE_TICK_SCHEDULE_SWITCH, 2030U, ZULE_TRACE_NO_TASK, 1U);
    check_event(&events[3], ZULE_TRACE_TICK_TASK_RELEASE, 2100U, 0U, 0U);

    /* A fault records the reason, which no other event carries. */
    const zule_fault_info_t fault = {.reason = ZULE_RESULT_EXECUTION_OVERRUN};
    zule_trace_fault(3000U, &fault);
    zule_trace_freeze();
    assert(zule_trace_read(events, 8U) == 1U);
    check_event(&events[0], ZULE_TRACE_FAULT, 3000U, ZULE_TRACE_NO_TASK,
                (uint16_t)ZULE_RESULT_EXECUTION_OVERRUN);

    /* An array smaller than what is held copies what fits and leaves the rest
     * for the next call, which keeps the trace frozen until it is drained. */
    zule_trace_tick_task_release(4000U, 0U, 0U);
    zule_trace_task_start(4010U, 0U, 0U);
    zule_trace_freeze();
    assert(zule_trace_read(events, 1U) == 1U);
    check_event(&events[0], ZULE_TRACE_TICK_TASK_RELEASE, 4000U, 0U, 0U);
    zule_trace_info_get(&info);
    assert(info.frozen);
    assert(info.held == 1U);
    assert(zule_trace_read(events, 1U) == 1U);
    check_event(&events[0], ZULE_TRACE_TASK_START, 4010U, 0U, 0U);
    zule_trace_info_get(&info);
    assert(!info.frozen);

    /* A reset empties the ring and clears the freeze. */
    zule_trace_tick_task_release(5000U, 0U, 0U);
    zule_trace_freeze();
    zule_trace_reset();
    zule_trace_info_get(&info);
    assert(!info.frozen);
    assert(info.held == 0U);

    assert(!zule_test_port_is_critical());
    return 0;
}
