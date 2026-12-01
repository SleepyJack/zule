#include "zule_trace.h"
#include "zule_port.h"
#include "zule_trace_hooks.h"

#if ZULE_CONFIG_MODULE_TRACE

#include <stdbool.h>

/* The module has one producer and one consumer. The producer is push(), reached
 * from the hook handlers: four of them run in tick context and two inside the
 * scheduler's critical section, so pushes never overlap each other and there is
 * only ever one writer of the state below. The consumer is this file's API,
 * called from a task, which a tick can interrupt at any instruction.
 *
 * They hand over through frozen. Freezing takes a critical section, which the
 * port guarantees excludes the tick callback, so when zule_trace_freeze()
 * returns no push is in flight and none will start: the producer has stopped.
 * That is what lets zule_trace_read() work on the ring, the read index, and the
 * count with no critical section of its own, which matters because the copy it
 * makes is as long as the caller's array. The producer touches that state only
 * while the trace is not frozen, and the consumer only while it is.
 *
 * So a push needs no critical section, and the tick pays nothing for the trace
 * beyond the push itself. The two API functions that are not covered by frozen
 * take one on their own account, because they run while the trace records: a
 * reset, whose four fields must change together, and a read of what the trace
 * is, whose two shared fields must agree.
 *
 * Handing the state back takes a section too, though nothing is excluded by
 * then: each handover point has to be ordered against the state it hands over,
 * and a section is where this port contract puts that ordering. Testing frozen
 * needs none, being a read of one flag, which the contract has a port's
 * architecture read and write indivisibly; see zule_port.h.
 *
 * Where to write and where to read are indexes, with the number held beside
 * them, and each index wraps by comparing rather than by a remainder, which no
 * divide instruction would serve on the tick path. The capacity is then any
 * number of events, rather than a power of two. */

/* Shared between the producer and the consumer, under the discipline above; the
 * ring, declared with them, is governed the same way. */
static zule_trace_event_t ring[ZULE_CONFIG_TRACE_EVENTS];
static struct {
    uint32_t write_at;
    uint32_t read_at;
    uint32_t held;
    bool frozen;
} shared;

/* What the trace is, which no producer touches: set when a run starts, before
 * ticks, and when the trace empties, so it is read without excluding anything.
 *
 * The slot length reported is the one the events held were recorded at, which
 * is this run's unless a frozen trace is carrying an earlier run's events. The
 * run's own length is kept beside it, to report once those events are gone. */
static struct {
    uint32_t capacity;
    uint32_t slot_us;
    uint32_t run_slot_us;
    uint32_t timebase_hz;
    uint32_t kinds;
} fixed;

#define ZULE_TRACE_CAPACITY ((uint32_t)ZULE_CONFIG_TRACE_EVENTS)

/* The packet layout this build writes; see zule_trace_pack(). */
#define ZULE_TRACE_PACKET_VERSION 1U

/* Each setting is 0 or 1, so shifting it by its kind sets the bit or nothing. */
#define ZULE_TRACE_KINDS                                                                           \
    (((uint32_t)ZULE_CONFIG_TRACE_TICK_START << (uint32_t)ZULE_TRACE_TICK_START) |                 \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_END << (uint32_t)ZULE_TRACE_TICK_END) |                     \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_TASK_RELEASE << (uint32_t)ZULE_TRACE_TICK_TASK_RELEASE) |   \
     ((uint32_t)ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH                                             \
      << (uint32_t)ZULE_TRACE_TICK_SCHEDULE_SWITCH) |                                              \
     ((uint32_t)ZULE_CONFIG_TRACE_TASK_START << (uint32_t)ZULE_TRACE_TASK_START) |                 \
     ((uint32_t)ZULE_CONFIG_TRACE_TASK_END << (uint32_t)ZULE_TRACE_TASK_END) |                     \
     ((uint32_t)ZULE_CONFIG_TRACE_FAULT << (uint32_t)ZULE_TRACE_FAULT) |                           \
     ((uint32_t)ZULE_CONFIG_TRACE_RUN_START << (uint32_t)ZULE_TRACE_RUN_START))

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
    if (!shared.frozen) {
        const zule_trace_event_t event = {
            .time_counts = time_counts,
            .kind = (uint8_t)kind,
            .task_id = (uint8_t)task_id,
            .detail = (uint16_t)detail,
        };
        ring[shared.write_at] = event;
        shared.write_at = next(shared.write_at);
        if (shared.held == ZULE_TRACE_CAPACITY) {
            /* The event overwrote the oldest, which is now lost. */
            shared.read_at = next(shared.read_at);
        } else {
            ++shared.held;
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

zule_result_t zule_trace_init(const zule_schedule_definition_t *definition, uint32_t schedule_id) {
    const zule_result_t result = check_limits(definition);
    if (result == ZULE_RESULT_OK) {
        /* Ticks start after the modules are initialized, so there is no producer
         * yet and nothing here needs a critical section. The frequency is read
         * once, being constant for the run, rather than whenever it is asked
         * for. */
        fixed.capacity = ZULE_TRACE_CAPACITY;
        fixed.kinds = ZULE_TRACE_KINDS;
        fixed.timebase_hz = zule_port_time_hz();
        fixed.run_slot_us = definition->slot_us;
        /* A frozen trace holds an earlier run's events, which keep the slot
         * length they were recorded at; this run's applies once they are gone. */
        if (!shared.frozen) {
            shared.write_at = 0U;
            shared.read_at = 0U;
            shared.held = 0U;
            fixed.slot_us = definition->slot_us;
#if ZULE_CONFIG_TRACE_RUN_START
            /* The run says which schedule it starts in, which a window index
             * means nothing without and which no later event repeats. */
            push(ZULE_TRACE_RUN_START, zule_port_time_get(), ZULE_TRACE_NO_TASK, schedule_id);
#endif
        }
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
     * directly: the ticks after a fault would otherwise overwrite the lead-up.
     * The consumer cannot run until this tick returns, which is what orders
     * the pushes it is handing over before the flag that hands them over. */
    shared.frozen = true;
#endif
}
#endif

size_t zule_trace_read(zule_trace_event_t *events, size_t capacity) {
    size_t copied = 0U;
    /* Only a frozen trace is read, so this needs no critical section: nothing
     * pushes, and the count of events read is this function's own. */
    if (shared.frozen) {
        while ((copied < capacity) && (shared.held != 0U)) {
            events[copied] = ring[shared.read_at];
            shared.read_at = next(shared.read_at);
            --shared.held;
            ++copied;
        }
        if (shared.held == 0U) {
            /* Nothing is left to overwrite, so recording goes on from here, and
             * what is recorded belongs to the run that is running now.
             *
             * The section is not for exclusion, which clearing the flag is what
             * ends: it is the ordering. Without it nothing stops the compiler
             * moving this store above the writes to the ring state, and a tick
             * landing in between would push into state the read had not
             * finished with. */
            const zule_port_critical_state_t state = zule_port_critical_enter();
            fixed.slot_us = fixed.run_slot_us;
            shared.frozen = false;
            zule_port_critical_exit(state);
        }
    }
    return copied;
}

/* The CRC-32 of a packet: the reflected one, polynomial 0xEDB88320, begun and
 * ended with 0xFFFFFFFF, which is what zlib computes and so what a decoder
 * checks against. A bit at a time, since a table would be a kilobyte of a
 * module whose ring is two, and a packet is built once, in application
 * context. */
static uint32_t crc32(const uint8_t *bytes, size_t count) {
    uint32_t value = 0xFFFFFFFFU;
    for (size_t index = 0U; index < count; ++index) {
        value ^= (uint32_t)bytes[index];
        for (uint32_t bit = 0U; bit < 8U; ++bit) {
            if ((value & 1U) != 0U) {
                value = (value >> 1U) ^ 0xEDB88320U;
            } else {
                value >>= 1U;
            }
        }
    }
    return value ^ 0xFFFFFFFFU;
}

/* Lay a value down least significant byte first, which is the packet's order
 * whatever the target's own is. */
static void put_half_word(uint8_t *bytes, uint16_t value) {
    bytes[0] = (uint8_t)(value & 0xFFU);
    bytes[1] = (uint8_t)((value >> 8U) & 0xFFU);
}

static void put_word(uint8_t *bytes, uint32_t value) {
    put_half_word(&bytes[0], (uint16_t)(value & 0xFFFFU));
    put_half_word(&bytes[2], (uint16_t)((value >> 16U) & 0xFFFFU));
}

size_t zule_trace_pack(uint8_t *bytes, size_t capacity, const zule_trace_event_t *events,
                       size_t count) {
    const size_t needed =
        (size_t)ZULE_TRACE_PACKET_HEADER_BYTES + (count * (size_t)ZULE_TRACE_PACKET_EVENT_BYTES);
    size_t written = 0U;
    if (capacity >= needed) {
        bytes[0] = (uint8_t)'Z';
        bytes[1] = (uint8_t)'T';
        bytes[2] = (uint8_t)'R';
        bytes[3] = (uint8_t)'C';
        put_word(&bytes[4], ZULE_TRACE_PACKET_VERSION);
        /* Reserved, so a later version has a word to use without moving the
         * fields after it. */
        put_word(&bytes[8], 0U);
        put_word(&bytes[12], (uint32_t)count);
        /* The trace's own context, so a packet cannot disagree with it. */
        put_word(&bytes[16], fixed.slot_us);
        put_word(&bytes[20], fixed.timebase_hz);
        put_word(&bytes[24], fixed.kinds);
        /* Zero while the CRC is computed over the packet, then the CRC itself. */
        put_word(&bytes[28], 0U);
        written = (size_t)ZULE_TRACE_PACKET_HEADER_BYTES;
        for (size_t index = 0U; index < count; ++index) {
            put_word(&bytes[written], events[index].time_counts);
            bytes[written + 4U] = events[index].kind;
            bytes[written + 5U] = events[index].task_id;
            put_half_word(&bytes[written + 6U], events[index].detail);
            written += (size_t)ZULE_TRACE_PACKET_EVENT_BYTES;
        }
        put_word(&bytes[28], crc32(bytes, written));
    }
    return written;
}

void zule_trace_info_get(zule_trace_info_t *info) {
    info->capacity = fixed.capacity;
    info->slot_us = fixed.slot_us;
    info->timebase_hz = fixed.timebase_hz;
    info->kinds = fixed.kinds;
    /* Only these two are shared with a producer, and they must agree: what a
     * caller does next depends on whether the trace is frozen. */
    const zule_port_critical_state_t state = zule_port_critical_enter();
    info->held = shared.held;
    info->frozen = shared.frozen;
    zule_port_critical_exit(state);
}

void zule_trace_freeze(void) {
    /* The critical section is not for the flag, which is one word, but for the
     * push that may be in flight: after this returns, none is. */
    const zule_port_critical_state_t state = zule_port_critical_enter();
    shared.frozen = true;
    zule_port_critical_exit(state);
}

void zule_trace_reset(void) {
    fixed.slot_us = fixed.run_slot_us;
    const zule_port_critical_state_t state = zule_port_critical_enter();
    shared.write_at = 0U;
    shared.read_at = 0U;
    shared.held = 0U;
    shared.frozen = false;
    zule_port_critical_exit(state);
}

#endif
