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
 * Pushed and read are counts of events, not indexes, so the number held is their
 * difference and the ring needs no spare entry. They wrap every 2^32 events,
 * together, so the difference stays right. */
static zule_trace_event_t ring[ZULE_CONFIG_TRACE_EVENTS];
static uint32_t pushed;
static uint32_t read_out;
static uint32_t dropped;
static bool frozen;
/* The slot length of the run the events belong to. */
static uint32_t traced_slot_us;

#define ZULE_TRACE_CAPACITY ((uint32_t)ZULE_CONFIG_TRACE_EVENTS)
/* The capacity is a power of two, checked where the settings are applied, so a
 * count wraps to an index by masking rather than by division. */
#define ZULE_TRACE_MASK (ZULE_TRACE_CAPACITY - 1U)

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

/* What a record's narrow fields can name; init rejects schedules beyond them. */
#define ZULE_TRACE_MAX_TASKS 256U
#define ZULE_TRACE_MAX_DETAIL 65536U

/* Record one event, overwriting the oldest when the ring is full and counting it
 * as dropped. The caller's task ID and detail are within the fields that hold
 * them, which init checked against the schedules. */
static void push(zule_trace_kind_t kind, uint32_t time_counts, uint32_t task_id, uint32_t detail) {
    if (!frozen) {
        if ((pushed - read_out) == ZULE_TRACE_CAPACITY) {
            ++read_out;
            ++dropped;
        }
        const zule_trace_event_t event = {
            .time_counts = time_counts,
            .kind = (uint8_t)kind,
            .task_id = (uint8_t)task_id,
            .detail = (uint16_t)detail,
        };
        ring[pushed & ZULE_TRACE_MASK] = event;
        ++pushed;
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
        const zule_port_critical_state_t state = zule_port_critical_enter();
        /* A frozen trace is the previous run's, kept with the slot length it was
         * recorded at until it is read or reset. */
        if (!frozen) {
            pushed = 0U;
            read_out = 0U;
            dropped = 0U;
            traced_slot_us = definition->slot_us;
        }
        zule_port_critical_exit(state);
    }
    return result;
}

#if ZULE_CONFIG_TRACE_TICK_START
void zule_trace_tick_start(uint32_t time_counts, uint32_t slot) {
    push(ZULE_TRACE_TICK_START, time_counts, 0U, slot);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_END
void zule_trace_tick_end(uint32_t time_counts) {
    /* The tick end event reports no slot: the tick start before it does, and the
     * hook does not carry one. */
    push(ZULE_TRACE_TICK_END, time_counts, 0U, 0U);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_TASK_RELEASE
void zule_trace_tick_task_release(uint32_t time_counts, uint32_t task_id, size_t window_index) {
    push(ZULE_TRACE_TICK_TASK_RELEASE, time_counts, task_id, (uint32_t)window_index);
}
#endif

#if ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH
void zule_trace_tick_schedule_switch(uint32_t time_counts, uint32_t schedule_id) {
    push(ZULE_TRACE_TICK_SCHEDULE_SWITCH, time_counts, 0U, schedule_id);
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
    push(ZULE_TRACE_FAULT, time_counts, fault->task_id, (uint32_t)fault->reason);
#else
    (void)time_counts;
    (void)fault;
#endif
#if ZULE_CONFIG_TRACE_FREEZE_ON_FAULT
    /* In tick context, where no push can overlap this, so the flag is set
     * directly: the ticks after a fault would otherwise overwrite the lead-up. */
    frozen = true;
#endif
}
#endif

size_t zule_trace_read(zule_trace_event_t *events, size_t capacity) {
    size_t copied = 0U;
    /* Only a frozen trace is read, so this needs no critical section: nothing
     * pushes, and the count of events read is this function's own. */
    if (frozen) {
        while ((copied < capacity) && (pushed != read_out)) {
            events[copied] = ring[read_out & ZULE_TRACE_MASK];
            ++read_out;
            ++copied;
        }
        if (pushed == read_out) {
            /* Nothing is left to overwrite, so recording goes on from here. */
            frozen = false;
        }
    }
    return copied;
}

void zule_trace_info_get(zule_trace_info_t *info) {
    const uint32_t timebase_hz = zule_port_time_hz();
    const zule_port_critical_state_t state = zule_port_critical_enter();
    info->capacity = ZULE_TRACE_CAPACITY;
    info->held = pushed - read_out;
    info->dropped = dropped;
    info->slot_us = traced_slot_us;
    info->timebase_hz = timebase_hz;
    info->kinds = ZULE_TRACE_KINDS;
    info->frozen = frozen;
    zule_port_critical_exit(state);
}

void zule_trace_freeze(void) {
    /* The critical section is not for the flag, which is one word, but for the
     * push that may be in flight: after this returns, none is. */
    const zule_port_critical_state_t state = zule_port_critical_enter();
    frozen = true;
    zule_port_critical_exit(state);
}

void zule_trace_reset(void) {
    const zule_port_critical_state_t state = zule_port_critical_enter();
    pushed = 0U;
    read_out = 0U;
    dropped = 0U;
    frozen = false;
    zule_port_critical_exit(state);
}

#endif
