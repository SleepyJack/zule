/* Program for the static checks; see CMakeLists.txt. Provides the tasks the
 * schedule names, the user hooks when enabled, and an entry point that reaches
 * the public API, so every enabled part of Zule is linked.
 *
 * Only zule_task_check() does anything: the others are there because the
 * schedule names them, which is what makes the generated table refer to them.
 * See schedule.json for what that table is meant to cover. */
#include "zule.h"
#include "zule_schedule_ids.h"
#include "zule_task_ids.h"
#include "zule_tasks.h"

#if ZULE_CONFIG_MODULE_TICK_TIMING
#include "zule_tick_timing.h"
#endif
#if ZULE_CONFIG_MODULE_TASK_STATS
#include "zule_task_stats.h"
#endif
#if ZULE_CONFIG_MODULE_TRACE
#include "zule_trace.h"
#endif

#include <stddef.h>
#include <stdint.h>

/* Written by the task and hooks, so their bodies are not optimised away. */
static volatile uint32_t sink;

void zule_task_check(void) {
#if ZULE_CONFIG_MODULE_TICK_TIMING
    zule_tick_timing_t timing;
    zule_tick_timing_get(&timing);
    sink = timing.ticks;
    zule_tick_timing_reset();
#endif
#if ZULE_CONFIG_MODULE_TASK_STATS
    zule_task_stats_t stats;
    if (zule_task_stats_get(0U, &stats)) {
        sink = stats.max_execution_counts;
    }
    zule_task_stats_summary_t summary;
    if (zule_task_stats_summary_get(ZULE_SCHEDULE_ID_MAIN, &summary)) {
        sink = summary.max_cycle_busy_counts;
    }
    zule_task_stats_reset();
#endif
#if ZULE_CONFIG_MODULE_TRACE
    zule_trace_info_t trace;
    zule_trace_info_get(&trace);
    sink = trace.held + trace.capacity;
    zule_trace_freeze();
    zule_trace_event_t event;
    if (zule_trace_read(&event, 1U) != 0U) {
        sink = event.time_counts + event.task_id;
    }
    uint8_t packet[ZULE_TRACE_PACKET_HEADER_BYTES + ZULE_TRACE_PACKET_EVENT_BYTES];
    sink = (uint32_t)zule_trace_pack(packet, sizeof(packet), &event, 1U);
    zule_trace_reset();
#endif
    zule_critical_enter();
    ++sink;
    zule_critical_exit();
    sink = (uint32_t)zule_schedule_request(ZULE_SCHEDULE_ID_MAIN);
    /* Every generated schedule ID, so the enum's constants are all used. */
    sink = (uint32_t)zule_schedule_request(ZULE_SCHEDULE_ID_STARTUP);
    sink = (uint32_t)zule_schedule_request(ZULE_SCHEDULE_ID_EXTREMES);
    sink = (uint32_t)zule_terminate();
    ++sink;
}

/* The rest of the schedule's tasks, which the generated table points at. */
void zule_task_limits(void) {
    ++sink;
}

void zule_task_repeated(void) {
    ++sink;
}

void zule_task_sensor_data_collector(void) {
    /* The longest name a task can have, through the one API that reports it. */
    sink = (zule_task_name_get(ZULE_TASK_ID_SENSOR_DATA_COLLECTOR) != NULL) ? 1U : 0U;
}

void zule_task_unused(void) {
    /* Never dispatched: no window names this task. */
    ++sink;
}

#if ZULE_CONFIG_USER_HOOK_TICK_START
void zule_user_hook_tick_start(uint32_t time_counts, uint32_t slot, uint32_t cycle_count) {
    sink = time_counts + slot + cycle_count;
}
#endif

#if ZULE_CONFIG_USER_HOOK_TICK_END
void zule_user_hook_tick_end(uint32_t time_counts) {
    sink = time_counts;
}
#endif

#if ZULE_CONFIG_WATCHDOG
void zule_user_watchdog(const zule_watchdog_info_t *info) {
    /* An application services its watchdog unless a fault is latched. */
    if (info->state != ZULE_WATCHDOG_FAULTED) {
        sink = info->slot + info->cycle_count;
    }
}
#endif

#if ZULE_CONFIG_USER_HOOK_TICK_TASK_RELEASE
void zule_user_hook_tick_task_release(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    sink = time_counts + task_id + (uint32_t)window_index;
}
#endif

#if ZULE_CONFIG_USER_HOOK_TICK_SCHEDULE_SWITCH
void zule_user_hook_tick_schedule_switch(uint32_t time_counts, uint32_t schedule_id) {
    sink = time_counts + schedule_id;
}
#endif

#if ZULE_CONFIG_USER_HOOK_TASK_START
void zule_user_hook_task_start(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    sink = time_counts + task_id + (uint32_t)window_index;
}
#endif

#if ZULE_CONFIG_USER_HOOK_TASK_END
void zule_user_hook_task_end(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    sink = time_counts + task_id + (uint32_t)window_index;
}
#endif

static void handle_fault(const zule_fault_info_t *fault) {
    sink = (uint32_t)fault->reason + fault->schedule_id;
}

/* The linker's default entry point; there is no C runtime to call main(). */
void _start(void);

void _start(void) {
    const zule_config_t config = {
        .on_fault = handle_fault,
        .schedule_id = ZULE_SCHEDULE_ID_MAIN,
    };
    (void)zule_configure(&config);
    sink = (zule_task_name_get(0U) != NULL) ? 1U : 0U;
#if ZULE_CONFIG_SLOT_COUNT
    uint32_t slots = 0U;
    if (zule_slot_count_get(&slots) == ZULE_RESULT_OK) {
        sink = slots;
    }
#endif
#if ZULE_CONFIG_TIMEBASE
    sink = zule_timebase_hz();
    uint32_t counts = 0U;
    if (zule_timebase_get(&counts) == ZULE_RESULT_OK) {
        sink = counts;
    }
#endif
    (void)zule_run();
    for (;;) {
    }
}
