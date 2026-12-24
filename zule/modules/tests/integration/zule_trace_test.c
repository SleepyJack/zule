/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>
#include <stddef.h>

#include "zule_schedule_definition.h"
#include "zule_scheduler.h"
#include "zule_test_port.h"
#include "zule_trace.h"

/* The trace module. Built twice: with the default events and a ring of 8, and
 * with every event and a ring of 5, which is small enough to wrap within a
 * cycle and is not a power of two. ZULE_CONFIG_TRACE_EVENTS tells the two
 * apart. */

#define RING ((size_t)ZULE_CONFIG_TRACE_EVENTS)
#define EVERY_EVENT (ZULE_CONFIG_TRACE_TICK_START && ZULE_CONFIG_TRACE_TICK_END)

static uint32_t a_calls;
static uint32_t b_calls;
/* Whether task b overruns, by delivering ticks to the end of its window. */
static bool b_overruns;

static void task_a(void) {
    ++a_calls;
}

static void task_b(void) {
    ++b_calls;
    if (b_overruns) {
        assert(zule_scheduler_tick() == ZULE_RESULT_OK);
        assert(zule_scheduler_tick() == ZULE_RESULT_EXECUTION_OVERRUN);
    }
}

static const zule_task_t tasks[] = {
    {.id = 0U, .function = task_a},
    {.id = 1U, .function = task_b},
};

/* a in slots 0 and 1, b in slots 2 and 3, so a cycle releases both. */
static const zule_window_t windows[] = {{&tasks[0], 0U, 2U}, {&tasks[1], 2U, 2U}};
static const zule_schedule_t schedule = {4U, windows, 2U};
static const zule_schedule_definition_t definition = {
    .slot_us = 100U,
    .tasks = {tasks, 2U},
    .schedules = {&schedule, 1U},
};
static const zule_schedule_definition_t *current = &definition;

const zule_schedule_definition_t *zule_schedule_definition_get(void) {
    return current;
}

/* Run whole slots: a tick, then the dispatch that follows it. */
static void slots(uint32_t count) {
    for (uint32_t slot = 0U; slot < count; ++slot) {
        (void)zule_scheduler_tick();
        (void)zule_scheduler_run();
    }
}

/* Read a packet's word, which is little-endian whatever this host is. */
static uint32_t packet_word(const uint8_t *bytes, size_t offset) {
    return (uint32_t)bytes[offset] | ((uint32_t)bytes[offset + 1U] << 8U) |
           ((uint32_t)bytes[offset + 2U] << 16U) | ((uint32_t)bytes[offset + 3U] << 24U);
}

static zule_trace_info_t info(void) {
    zule_trace_info_t snapshot;
    assert(!zule_test_port_is_critical());
    zule_trace_info_get(&snapshot);
    return snapshot;
}

/* Freeze the trace and read everything it holds. */
static size_t drain(zule_trace_event_t *events, size_t capacity) {
    zule_trace_freeze();
    const size_t count = zule_trace_read(events, capacity);
    assert(!zule_test_port_is_critical());
    return count;
}

static void start_run(void) {
    zule_test_port_reset();
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_OK);
}

int main(void) {
    zule_trace_event_t events[64];

    /* What the trace is, which a decoder reads rather than assumes. A run
     * records that it started, so the trace holds that one event already. */
    start_run();
    zule_trace_info_t state = info();
    assert(state.capacity == (uint32_t)RING);
    assert(state.held == 1U && !state.frozen);
    assert(state.slot_us == definition.slot_us);
    assert(state.timebase_hz == zule_test_port_control.time_hz);
    assert((state.kinds & (1U << ZULE_TRACE_TASK_START)) != 0U);
    assert((state.kinds & (1U << ZULE_TRACE_FAULT)) != 0U);
    assert((state.kinds & (1U << ZULE_TRACE_RUN_START)) != 0U);
#if EVERY_EVENT
    assert((state.kinds & (1U << ZULE_TRACE_TICK_START)) != 0U);
#else
    assert((state.kinds & (1U << ZULE_TRACE_TICK_START)) == 0U);
#endif

    /* A trace that records cannot be read: the ring may overwrite it. */
    slots(1U);
    assert(info().held > 0U);
    assert(zule_trace_read(events, 1U) == 0U);

    /* Freezing stops recording, and what is held can then be read. */
    zule_trace_freeze();
    const uint32_t held = info().held;
    assert(info().frozen);
    slots(1U);
    assert(info().held == held);
    assert(zule_trace_read(events, 64U) == (size_t)held);
    /* Reading the last event lets recording resume. */
    assert(!info().frozen && info().held == 0U);

    /* One cycle of events, in the order the scheduler reports them, from the
     * start of a run so the first slot is slot zero. The small ring wraps within
     * a cycle, so only the larger one holds the whole order. */
    start_run();
    slots(4U);
    size_t count = drain(events, 64U);
    assert(count > 0U);
#if ZULE_CONFIG_TRACE_EVENTS >= 8
    /* The run start comes first, naming the schedule the run began in. */
    size_t at = 0U;
    assert(events[at].kind == ZULE_TRACE_RUN_START);
    assert(events[at].task_id == ZULE_TRACE_NO_TASK && events[at].detail == 0U);
    ++at;
#if EVERY_EVENT
    assert(events[at].kind == ZULE_TRACE_TICK_START && events[at].detail == 0U);
    ++at;
#endif
    assert(events[at].kind == ZULE_TRACE_TICK_TASK_RELEASE);
    assert(events[at].task_id == 0U && events[at].detail == 0U);
    ++at;
#if EVERY_EVENT
    assert(events[at].kind == ZULE_TRACE_TICK_END);
    ++at;
#endif
    assert(events[at].kind == ZULE_TRACE_TASK_START && events[at].task_id == 0U);
    ++at;
    assert(events[at].kind == ZULE_TRACE_TASK_END && events[at].task_id == 0U);
#endif
    /* A task in a record always means the window it ran in; the kinds without
     * one say so, rather than looking like task zero. */
    for (size_t index = 0U; index < count; ++index) {
        const bool has_task = (events[index].kind == ZULE_TRACE_TICK_TASK_RELEASE) ||
                              (events[index].kind == ZULE_TRACE_TASK_START) ||
                              (events[index].kind == ZULE_TRACE_TASK_END);
        if (has_task) {
            assert(events[index].task_id < 2U);
            assert(events[index].detail < 2U);
        } else {
            assert(events[index].task_id == ZULE_TRACE_NO_TASK);
        }
    }
    /* Timestamps are the hooks' own, so they do not go backwards. */
    for (size_t index = 1U; index < count; ++index) {
        assert((events[index].time_counts - events[0].time_counts) >=
               (events[index - 1U].time_counts - events[0].time_counts));
    }

    /* Reading in chunks drains the ring, and only the last chunk releases it. */
    start_run();
    slots(4U);
    zule_trace_freeze();
    const uint32_t waiting = info().held;
    assert(waiting >= 2U);
    size_t drained = 0U;
    while (drained < (size_t)waiting) {
        const size_t chunk = zule_trace_read(events, 1U);
        assert(chunk == 1U);
        drained += chunk;
        assert(info().frozen == (drained < (size_t)waiting));
    }
    assert(zule_trace_read(events, 1U) == 0U);
    assert(!info().frozen);

    /* A full ring keeps the newest events and loses the oldest, so it holds the
     * end of the run rather than its start. */
    start_run();
    slots(4U);
    slots(4U);
    state = info();
    assert(state.held == (uint32_t)RING);
    count = drain(events, 64U);
    assert(count == RING);
    /* The run began by recording that it started; what is held does not, so the
     * beginning was overwritten rather than kept. */
    assert(events[0].kind != ZULE_TRACE_RUN_START);
    /* The newest event is what a cycle finishes with: its last task returning,
     * or the tick that retired the window when ticks are traced too. */
    assert((events[count - 1U].kind == ZULE_TRACE_TASK_END) ||
           (events[count - 1U].kind == ZULE_TRACE_TICK_END));

    /* A fault is recorded and stops recording, so the lead-up is kept. */
    start_run();
    b_overruns = true;
    slots(4U);
    b_overruns = false;
    state = info();
    assert(state.frozen);
    assert(state.held > 0U);
    count = zule_trace_read(events, 64U);
    assert(count == (size_t)state.held);
    assert(events[count - 1U].kind == ZULE_TRACE_FAULT);
    assert(events[count - 1U].detail == (uint16_t)ZULE_RESULT_EXECUTION_OVERRUN);
    assert(events[count - 1U].task_id == ZULE_TRACE_NO_TASK);
#if ZULE_CONFIG_TRACE_EVENTS >= 8
    /* A fault names no task, and does not need to: the last event that names
     * one is the task that was running when the tick found the fault. The small
     * ring may have overwritten that event, so this is checked on the larger. */
    size_t named = count - 1U;
    while ((named > 0U) && (events[named].task_id == ZULE_TRACE_NO_TASK)) {
        --named;
    }
    assert(events[named].task_id == 1U);
#endif

    /* A run keeps a frozen trace, and clears one that is still recording. A
     * run that keeps one records nothing, its own start included. */
    start_run();
    slots(2U);
    zule_trace_freeze();
    const uint32_t kept = info().held;
    assert(kept > 0U);
    start_run();
    state = info();
    assert(state.frozen && state.held == kept);
    /* It records nothing until it is read or reset. */
    slots(2U);
    assert(info().held == kept);
    assert(zule_trace_read(events, 64U) == (size_t)kept);
    slots(2U);
    assert(info().held > 0U);
    start_run();
    /* Cleared, then its own start recorded. */
    assert(info().held == 1U);
    assert(zule_trace_read(events, 1U) == 0U);

    /* A frozen trace carried into another run keeps the slot length its events
     * were recorded at, and reports the new run's once they have been read.
     * Schedules share one slot length, so this needs a second definition. */
    static const zule_schedule_definition_t slower = {
        .slot_us = 200U,
        .tasks = {tasks, 2U},
        .schedules = {&schedule, 1U},
    };
    start_run();
    slots(2U);
    zule_trace_freeze();
    current = &slower;
    start_run();
    assert(info().slot_us == definition.slot_us);
    assert(zule_trace_read(events, 64U) > 0U);
    assert(info().slot_us == slower.slot_us);
    /* A reset reports the run's own length too, however it was frozen. */
    slots(2U);
    zule_trace_freeze();
    current = &definition;
    start_run();
    assert(info().slot_us == slower.slot_us);
    zule_trace_reset();
    assert(info().slot_us == definition.slot_us);

    /* A packet is what a transport sends: the header, then each event's fields
     * in their own places, then a CRC. The events and the trace's context are
     * fixed here, so the CRC is a constant, computed with zlib on the host:
     * the decoder uses zlib, so this checks the two agree. */
    start_run();
    const zule_trace_event_t fixed_events[] = {
        {0x11223344U, (uint8_t)ZULE_TRACE_TASK_START, 7U, 0x0102U},
        {0x55667788U, (uint8_t)ZULE_TRACE_FAULT, ZULE_TRACE_NO_TASK, 3U},
    };
    uint8_t packet[ZULE_TRACE_PACKET_HEADER_BYTES + (2U * ZULE_TRACE_PACKET_EVENT_BYTES)];
    assert(zule_trace_pack(packet, sizeof(packet), fixed_events, 2U) == sizeof(packet));
    assert((packet[0] == (uint8_t)'Z') && (packet[1] == (uint8_t)'T'));
    assert((packet[2] == (uint8_t)'R') && (packet[3] == (uint8_t)'C'));
    assert(packet_word(packet, 4U) == 1U);
    assert(packet_word(packet, 8U) == 0U);
    assert(packet_word(packet, 12U) == 2U);
    assert(packet_word(packet, 16U) == definition.slot_us);
    assert(packet_word(packet, 20U) == zule_test_port_control.time_hz);
    assert(packet_word(packet, 24U) == info().kinds);
    assert(packet_word(packet, 32U) == 0x11223344U);
    assert(packet[36] == (uint8_t)ZULE_TRACE_TASK_START);
    assert(packet[37] == 7U);
    assert((packet[38] == 0x02U) && (packet[39] == 0x01U));
    assert(packet_word(packet, 40U) == 0x55667788U);
    assert(packet[44] == (uint8_t)ZULE_TRACE_FAULT);
    assert(packet[45] == ZULE_TRACE_NO_TASK);
    assert((packet[46] == 0x03U) && (packet[47] == 0x00U));
#if EVERY_EVENT
    assert(packet_word(packet, 28U) == 0xE4B55E4FU);
#else
    assert(packet_word(packet, 28U) == 0xBCABF767U);
#endif

    /* The CRC covers the events, so one changed byte changes it. */
    zule_trace_event_t altered[] = {fixed_events[0], fixed_events[1]};
    altered[1].detail = 4U;
    uint8_t other[sizeof(packet)];
    assert(zule_trace_pack(other, sizeof(other), altered, 2U) == sizeof(other));
    assert(packet_word(other, 28U) != packet_word(packet, 28U));

    /* A packet of no events is its header, and still carries a CRC. */
    uint8_t empty[ZULE_TRACE_PACKET_HEADER_BYTES];
    assert(zule_trace_pack(empty, sizeof(empty), fixed_events, 0U) == sizeof(empty));
    assert(packet_word(empty, 12U) == 0U);
#if EVERY_EVENT
    assert(packet_word(empty, 28U) == 0x3689807FU);
#else
    assert(packet_word(empty, 28U) == 0xB806879CU);
#endif

    /* A buffer one byte short writes nothing at all. */
    uint8_t narrow[sizeof(packet) - 1U];
    narrow[0] = 0U;
    assert(zule_trace_pack(narrow, sizeof(narrow), fixed_events, 2U) == 0U);
    assert(narrow[0] == 0U);

    /* What a drained trace holds packs the same way. */
    start_run();
    slots(4U);
    count = drain(events, 64U);
    assert(count > 0U);
    uint8_t stream[ZULE_TRACE_PACKET_HEADER_BYTES + (64U * ZULE_TRACE_PACKET_EVENT_BYTES)];
    const size_t packed = zule_trace_pack(stream, sizeof(stream), events, count);
    assert(packed == (ZULE_TRACE_PACKET_HEADER_BYTES + (count * ZULE_TRACE_PACKET_EVENT_BYTES)));
    assert(packet_word(stream, 12U) == (uint32_t)count);

    /* A record names a task in one byte and a window, slot, or schedule in two,
     * so init refuses schedules that hold more. */
    static zule_task_t many_tasks[257];
    for (size_t index = 0U; index < (sizeof(many_tasks) / sizeof(many_tasks[0])); ++index) {
        many_tasks[index].id = (uint32_t)index;
        many_tasks[index].function = task_a;
    }
    static const zule_window_t one_window[] = {{&many_tasks[0], 0U, 1U}};
    static const zule_schedule_t small = {2U, one_window, 1U};
    const zule_schedule_definition_t too_many_tasks = {
        .slot_us = 100U,
        .tasks = {many_tasks, sizeof(many_tasks) / sizeof(many_tasks[0])},
        .schedules = {&small, 1U},
    };
    current = &too_many_tasks;
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_INVALID_CONFIG);

    static const zule_window_t long_window[] = {{&tasks[0], 0U, 2U}};
    static const zule_schedule_t long_cycle = {65537U, long_window, 1U};
    const zule_schedule_definition_t too_many_slots = {
        .slot_us = 100U,
        .tasks = {tasks, 2U},
        .schedules = {&long_cycle, 1U},
    };
    current = &too_many_slots;
    assert(zule_scheduler_init(NULL, 0U) == ZULE_RESULT_INVALID_CONFIG);
    current = &definition;

    assert(a_calls > 0U && b_calls > 0U);
    return 0;
}
