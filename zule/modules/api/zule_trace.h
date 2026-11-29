#ifndef ZULE_TRACE_H
#define ZULE_TRACE_H

/* Trace module: a ring of the events the scheduler reports, so the run up to a
 * fault can be read back and decoded on the host. Enabled by
 * ZULE_CONFIG_MODULE_TRACE; declared only when enabled.
 *
 * The ring keeps the newest events: once it is full, each event overwrites the
 * oldest, and the events lost that way are counted. Recording stops when the
 * trace is frozen, by the first fault of a run, if
 * ZULE_CONFIG_TRACE_FREEZE_ON_FAULT, or by zule_trace_freeze(). A frozen trace
 * is what zule_trace_read() reads, so the events cannot be overwritten while
 * they are read; reading them all lets recording resume.
 *
 * ZULE_CONFIG_TRACE_... settings choose which events are recorded; see
 * zule_modules_config_defaults.h. Events nothing records cost nothing.
 *
 * A trace covers one run: zule_run() discards what an unfrozen trace holds, so
 * events from an earlier run are never mixed with this one's. A frozen trace is
 * left as it is, so what a fault left behind outlives a restart, and the run
 * that starts records nothing until the trace is read or reset. */
#include "zule.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#if ZULE_CONFIG_MODULE_TRACE

/* What an event is. The values are what zule_trace_event_t stores, so a decoder
 * reads them: a new kind is added at the end. */
typedef enum {
    ZULE_TRACE_TICK_START,
    ZULE_TRACE_TICK_END,
    ZULE_TRACE_TICK_TASK_RELEASE,
    ZULE_TRACE_TICK_SCHEDULE_SWITCH,
    ZULE_TRACE_TASK_START,
    ZULE_TRACE_TASK_END,
    ZULE_TRACE_FAULT,
} zule_trace_kind_t;

/* One event, eight bytes. Timestamps are timebase counts, as the hooks report
 * them: they wrap every 2^32 counts, so a decoder works in differences. */
typedef struct {
    uint32_t time_counts;
    /* A zule_trace_kind_t. */
    uint8_t kind;
    /* The event's task, as in zule_task_ids.h: the released, started, or ended
     * task, the faulting task, and zero for an event that has no task. */
    uint8_t task_id;
    /* What the kind needs besides its task: the window index for a release,
     * start, or end; the slot for a tick start; the schedule ID for a
     * switch, as in zule_schedule_ids.h; and the zule_result_t reason for a
     * fault. Zero where the kind has nothing more to report. */
    uint16_t detail;
} zule_trace_event_t;

/* What the trace is, which a decoder cannot know: its events are chosen when
 * Zule is built, and their timestamps and slots mean nothing without the clock
 * and the slot length. */
typedef struct {
    /* Events the ring holds at once, from ZULE_CONFIG_TRACE_EVENTS. */
    uint32_t capacity;
    /* Events recorded and not yet read. */
    uint32_t held;
    /* Events lost to a full ring since the trace was last cleared. */
    uint32_t dropped;
    /* The slot length of the run being traced, and the timebase frequency, for
     * placing events in slots and converting counts to time. */
    uint32_t slot_us;
    uint32_t timebase_hz;
    /* Bit (1u << kind) set for each zule_trace_kind_t the build records. */
    uint32_t kinds;
    /* Whether recording has stopped, so the events held can be read. */
    bool frozen;
} zule_trace_info_t;

/* Copy the events held, oldest first, into the first capacity entries of
 * *events, free the slots they occupied, and return how many were copied: all
 * of them, unless the array is smaller, when the rest stay for the next call.
 *
 * Returns 0 while the trace is not frozen, since the ring may overwrite what it
 * holds. A call that copies the last event lets recording resume, so a trace is
 * read in a loop: freeze, read until a call returns less than the array holds,
 * and recording goes on from there.
 *
 * Call from application context, including tasks; not from hooks or the fault
 * handler. */
size_t zule_trace_read(zule_trace_event_t *events, size_t capacity);

/* Copy what the trace is to *info, which must point to writable storage. Same
 * calling rules as zule_trace_read(). */
void zule_trace_info_get(zule_trace_info_t *info);

/* Stop recording, keeping the events held, so that they can be read. A trace
 * already frozen stays as it is. Same calling rules as zule_trace_read(). */
void zule_trace_freeze(void);

/* Discard the events held, with the dropped count, and record again. Same
 * calling rules as zule_trace_read(). */
void zule_trace_reset(void);

#endif

#endif
