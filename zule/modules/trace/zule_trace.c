#include "zule_trace.h"
#include "zule_port.h"
#include "zule_trace_hooks.h"

#if ZULE_CONFIG_MODULE_TRACE

#include <stdbool.h>

/* The ring is written by the hook handlers, in tick context and in the
 * scheduler's critical section, and read by the API in application context. A
 * push takes no critical section: it is the only writer while the trace records,
 * and the API reads only a frozen trace, which no longer has a writer. Freezing,
 * clearing, and reading what the trace is do take one, because they must not
 * overlap a push: after zule_trace_freeze() returns, no push is in flight.
 *
 * Where to write and where to read are indexes, with the number held beside
 * them, and each index wraps by comparing rather than by a remainder, which no
 * divide instruction would serve on the tick path. The capacity is then any
 * number of events, rather than a power of two. */
static zule_trace_event_t ring[ZULE_CONFIG_TRACE_EVENTS];
static struct {
    /* What the API reports, kept up to date rather than worked out on demand,
     * so reading it is a copy. What does not change while a run traces is set
     * once, when the run starts. */
    zule_trace_info_t info;
    uint32_t write_at;
    uint32_t read_at;
} trace;

#define ZULE_TRACE_CAPACITY ((uint32_t)ZULE_CONFIG_TRACE_EVENTS)

/* Each setting is 0 or 1, so shifting it by its kind sets the bit or nothing. */
#define ZULE_TRACE_KINDS                                                                           \
    (((uint32_t)ZULE_CONFIG_TRACE_TICK_START << (uint32_t)ZULE_TRACE_TICK_START) |                 \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_END << (uint32_t)ZULE_TRACE_TICK_END) |                     \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_TASK_RELEASE << (uint32_t)ZULE_TRACE_TICK_TASK_RELEASE) |   \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH                                             \
      << (uint32_t)ZULE_TRACE_TICK_SCHEDULE_SWITCH) |                                              \
     ((uint32_t)ZULE_CONFIG_TRACE_TASK_START << (uint32_t)ZULE_TRACE_TASK_START) |                 \
     ((uint32_t)ZULE_CONFIG_TRACE_TASK_END << (uint32_t)ZULE_TRACE_TASK_END) |                     \
     ((uint32_t)ZULE_CONFIG_TRACE_FAULT << (uint32_t)ZULE_TRACE_FAULT))

/* What a record's narrow fields can name; init rejects schedules beyond them.
 * One task ID is spent on ZULE_TRACE_NO_TASK, so 255 tasks can be named. */
#define ZULE_TRACE_MAX_TASKS 255U
#define ZULE_TRACE_MAX_DETAIL 65536U

/* Record one event, overwriting the oldest when the ring is full. The caller's
 * task ID and detail are within the fields that hold them, which init checked
 * against the schedules. */
static uint32_t next(uint32_t index) {
    const uint32_t advanced = index + 1U;
    return (advanced == ZULE_TRACE_CAPACITY) ? 0U : advanced;
}

static void push(zule_trace_kind_t kind, uint32_t time_counts, uint32_t task_id, uint32_t detail) {
    if (!trace.info.frozen) {
        const zule_trace_event_t event = {
            .time_counts = time_counts,
            .kind = (uint8_t)kind,
            .task_id = (uint8_t)task_id,
            .detail = (uint16_t)detail,
        };
        ring[trace.write_at] = event;
        trace.write_at = next(trace.write_at);
        if (trace.info.held == ZULE_TRACE_CAPACITY) {
            /* The event overwrote the oldest, which is now lost. */
            trace.read_at = next(trace.read_at);
        } else {
            ++trace.info.held;
        }
    }
}

/* Whether a schedule set fits what a record can name. */
static zule_result_t check_limits(const zule_schedule_definition_t *definition) {
    zule_result_t result = ZULE_RESULT_OK;
    if ((definition->tasks.count > ZULE_TRACE_MAX_TASKS) ||
        (definition->schedules.count > ZULE_TRACE_MAX_DETAIL)) {
        result = ZULE_RESULT_INVALID_CONFIG;
    }
    for (size_t index = 0U; (result == ZULE_RESULT_OK) && (index < definition->schedules.count);
         ++index) {
        const zule_schedule_t *schedule = &definition->schedules.entries[index];
        if ((schedule->cycle_slots > ZULE_TRACE_MAX_DETAIL) ||
            (schedule->window_count > ZULE_TRACE_MAX_DETAIL)) {
            result = ZULE_RESULT_INVALID_CONFIG;
        }
    }
    return result;
}

zule_result_t zule_trace_init(const zule_schedule_definition_t *definition) {
    const zule_result_t result = check_limits(definition);
    if (result == ZULE_RESULT_OK) {
        /* Constant for the build, and for the run in the frequency's case, so
         * read once here rather than whenever the API is asked. */
        const uint32_t timebase_hz = zule_port_time_hz();
        const zule_port_critical_state_t state = zule_port_critical_enter();
        trace.info.capacity = ZULE_TRACE_CAPACITY;
        trace.info.kinds = ZULE_TRACE_KINDS;
        trace.info.timebase_hz = timebase_hz;
        /* A frozen trace is the previous run's, kept with the slot length it was
         * recorded at until it is read or reset. */
        if (!trace.info.frozen) {
            trace.write_at = 0U;
            trace.read_at = 0U;
            trace.info.held = 0U;
            trace.info.slot_us = definition->slot_us;
        }
        zule_port_critical_exit(state);
    }
    return result;
}

#if ZULE_CONFIG_TRACE_TICK_START
void zule_trace_tick_start(uint32_t time_counts, uint32_t slot) {
    push(ZULE_TRACE_TICK_START, time_counts, ZULE_TRACE_NO_TASK, slot);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_END
void zule_trace_tick_end(uint32_t time_counts) {
    /* The tick end event reports no slot: the tick start before it does, and the
     * hook does not carry one. */
    push(ZULE_TRACE_TICK_END, time_counts, ZULE_TRACE_NO_TASK, 0U);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_TASK_RELEASE
void zule_trace_tick_task_release(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    push(ZULE_TRACE_TICK_TASK_RELEASE, time_counts, task_id, (uint32_t)window_index);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH
void zule_trace_tick_schedule_switch(uint32_t time_counts, uint32_t schedule_id) {
    push(ZULE_TRACE_TICK_SCHEDULE_SWITCH, time_counts, ZULE_TRACE_NO_TASK, schedule_id);
}
#endif

#if ZULE_CONFIG_TRACE_TASK_START
void zule_trace_task_start(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    push(ZULE_TRACE_TASK_START, time_counts, task_id, (uint32_t)window_index);
}
#endif

#if ZULE_CONFIG_TRACE_TASK_END
void zule_trace_task_end(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    push(ZULE_TRACE_TASK_END, time_counts, task_id, (uint32_t)window_index);
}
#endif

#if ZULE_CONFIG_TRACE_FAULT || ZULE_CONFIG_TRACE_FREEZE_ON_FAULT
void zule_trace_fault(uint32_t time_counts, const zule_fault_info_t *fault) {
#if ZULE_CONFIG_TRACE_FAULT
    /* The reason is what this event is for; the faulting task is the one the
     * release or start before it names, and the fault handler reports it in
     * full. Spending the field on the reason alone keeps a task in a record
     * meaning its window, in every kind that has one. */
    push(ZULE_TRACE_FAULT, time_counts, ZULE_TRACE_NO_TASK, (uint32_t)fault->reason);
#else
    (void)time_counts;
    (void)fault;
#endif
#if ZULE_CONFIG_TRACE_FREEZE_ON_FAULT
    /* In tick context, where no push can overlap this, so the flag is set
     * directly: the ticks after a fault would otherwise overwrite the lead-up. */
    trace.info.frozen = true;
#endif
}
#endif

size_t zule_trace_read(zule_trace_event_t *events, size_t capacity) {
    size_t copied = 0U;
    /* Only a frozen trace is read, so this needs no critical section: nothing
     * pushes, and the count of events read is this function's own. */
    if (trace.info.frozen) {
        while ((copied < capacity) && (trace.info.held != 0U)) {
            events[copied] = ring[trace.read_at];
            trace.read_at = next(trace.read_at);
            --trace.info.held;
            ++copied;
        }
        if (trace.info.held == 0U) {
            /* Nothing is left to overwrite, so recording goes on from here. */
            trace.info.frozen = false;
        }
    }
    return copied;
}

void zule_trace_info_get(zule_trace_info_t *info) {
    const zule_port_critical_state_t state = zule_port_critical_enter();
    *info = trace.info;
    zule_port_critical_exit(state);
}

void zule_trace_freeze(void) {
    /* The critical section is not for the flag, which is one word, but for the
     * push that may be in flight: after this returns, none is. */
    const zule_port_critical_state_t state = zule_port_critical_enter();
    trace.info.frozen = true;
    zule_port_critical_exit(state);
}

void zule_trace_reset(void) {
    const zule_port_critical_state_t state = zule_port_critical_enter();
    trace.write_at = 0U;
    trace.read_at = 0U;
    trace.info.held = 0U;
    trace.info.frozen = false;
    zule_port_critical_exit(state);
}

#endif
