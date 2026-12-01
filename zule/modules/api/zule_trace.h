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
 * that starts records nothing until the trace is read or reset.
 *
 * A frozen trace records nothing, a fault included: a fault while the events
 * are being read is reported to the application's fault handler as ever, but it
 * leaves no record, and if it arrives as the last events are read, the trace
 * goes on recording afterwards. Read a trace when its run has stopped, or
 * accept that the stretch spent reading is not in it. */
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
    ZULE_TRACE_RUN_START,
} zule_trace_kind_t;

/* An event's task_id when the event has no task of its own. Task IDs are task
 * indexes, so one is spent on this and a traced schedule names at most 255
 * tasks, which initialization checks. */
#define ZULE_TRACE_NO_TASK 255U

/* One event, eight bytes. Timestamps are timebase counts, as the hooks report
 * them: they wrap every 2^32 counts, so a decoder works in differences. */
typedef struct {
    uint32_t time_counts;
    /* A zule_trace_kind_t. */
    uint8_t kind;
    /* The task the event is about, as in zule_task_ids.h: the task released,
     * started, or ended. ZULE_TRACE_NO_TASK for every other kind. */
    uint8_t task_id;
    /* The window index, as in the schedule, whenever the event has a task;
     * otherwise what the event is about: the slot for a tick start, the
     * schedule ID for a switch or a run start, as in zule_schedule_ids.h, the
     * zule_result_t reason for a fault, and nothing for a tick end.
     *
     * A fault names no task, though the scheduler knows which one faulted: the
     * release or start before it names the task, and the fault handler reports
     * it in full, so the field says what only this event can. */
    uint16_t detail;
} zule_trace_event_t;

/* What the trace is, which a decoder cannot know: its events are chosen when
 * Zule is built, and their timestamps and slots mean nothing without the clock
 * and the slot length. */
typedef struct {
    /* Events the ring holds at once, from ZULE_CONFIG_TRACE_EVENTS. */
    uint32_t capacity;
    /* Events the ring holds now, which is what reading a frozen trace copies.
     * It never passes the capacity: a full ring overwrites its oldest event,
     * which is then lost rather than waiting. So held equal to the capacity
     * says the trace is the tail of its run, not the whole of it. */
    uint32_t held;
    /* The slot length the events held were recorded at, and the timebase
     * frequency, for placing events in slots and converting counts to time. A
     * frozen trace carried into another run keeps the length of the run that
     * recorded it, and reports this run's once those events have been read. */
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

/* Bytes a packet adds to the events it carries, which is its header. */
#define ZULE_TRACE_PACKET_HEADER_BYTES 32U
/* Bytes one event takes in a packet, which is not sizeof(zule_trace_event_t):
 * a packet holds each field in a fixed place and order of its own. */
#define ZULE_TRACE_PACKET_EVENT_BYTES 8U

/* Package events for export, and return the bytes written, or 0 if the buffer
 * cannot hold a packet of count events: that needs
 * ZULE_TRACE_PACKET_HEADER_BYTES + count * ZULE_TRACE_PACKET_EVENT_BYTES.
 *
 * A packet carries what a decoder needs to read the events in it, so each one
 * stands alone: a transport that loses or corrupts a packet costs that packet
 * rather than the trace, and a receiver that joins a stream late can decode
 * from the next packet it sees. The events are the caller's, usually from
 * zule_trace_read(), and the rest comes from the trace, so a packet cannot
 * disagree with what recorded it.
 *
 * Packets are bytes to hand to a transport; Zule neither writes nor frames
 * them. Every field is little-endian, and every field of the header is four
 * bytes, so the header is the sync word and seven words:
 *
 *     offset  bytes  field
 *     0       4      'Z' 'T' 'R' 'C', for finding a packet in a stream
 *     4       4      version, 1
 *     8       4      reserved, 0; a reader of version 1 ignores it
 *     12      4      events in this packet
 *     16      4      the slot length the events were recorded at, in us
 *     20      4      the timebase frequency, in counts per second
 *     24      4      the kinds this build records, as zule_trace_info_t.kinds
 *     28      4      CRC-32 of the packet, as below
 *     32      8      an event: a 32-bit timestamp, a kind byte, a task byte,
 *                    and a 16-bit detail, in that order; then the next event
 *
 * The CRC is the usual reflected CRC-32, polynomial 0xEDB88320, initialized to
 * and finally exclusive-ored with 0xFFFFFFFF, over the whole packet with the
 * CRC's own four bytes zero. So a mangled count or slot length is caught with
 * the events, and a packet cut short by a transport fails to match.
 *
 * Call from application context, including tasks; not from hooks or the fault
 * handler. */
size_t zule_trace_pack(uint8_t *bytes, size_t capacity, const zule_trace_event_t *events,
                       size_t count);

/* Stop recording, keeping the events held, so that they can be read. A trace
 * already frozen stays as it is. Same calling rules as zule_trace_read(). */
void zule_trace_freeze(void);

/* Discard the events held and record again. Same calling rules as
 * zule_trace_read(). */
void zule_trace_reset(void);

#endif

#endif
