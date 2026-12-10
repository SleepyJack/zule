#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

#include "zule.h"
#include "zule_schedule_ids.h"
#include "zule_tasks.h"
#include "zule_trace.h"

/* Capture a run in the trace module, and export it for the host tools. The run
 * is made to be worth looking at: it starts in the startup schedule, switches
 * to the operational one, runs a few cycles of work, and then has the control
 * task overrun its budget, which faults and freezes the trace. The trace
 * therefore holds the whole run, from its first tick to the fault, and what
 * this prints decodes into a timeline; see README.md.
 *
 * The export goes to the console, as base64 on marked lines, which is what a
 * target with one serial port and nothing to write a file to can do: the
 * encoding survives a console that turns a newline into a carriage return and
 * a newline, which a packet's bytes would not, and leaves a terminal readable
 * while the run is watched. A capture is then whatever the console was logged
 * to, and the host tools take the lines back to packets. */

/* Operational cycles to run before the control task overruns. The trace holds
 * the whole run, so this and ZULE_CONFIG_TRACE_EVENTS go together. */
#define CYCLES_BEFORE_OVERRUN 3U

/* What the tasks spend their windows doing, in microseconds. The control task
 * varies, so its spans are not all alike, and overruns its three 10 ms slots
 * once. */
#define SENSE_WORK_US 5200U
#define CONTROL_WORK_US 11800U
#define CONTROL_WORK_STEP_US 900U
#define CONTROL_WORK_STEPS 3U
#define CONTROL_OVERRUN_WORK_US 42000U
#define MODE_MANAGER_WORK_US 700U

/* Events read from the trace at a time, and the packet that many fill. A real
 * application sizes these by what its transport sends at once. */
#define BATCH_EVENTS 32U

/* Bytes a packet of that many events takes, and the base64 that carries it:
 * four digits for every three bytes, rounded up to a whole group. */
#define PACKET_BYTES                                                                               \
    (ZULE_TRACE_PACKET_HEADER_BYTES + (BATCH_EVENTS * ZULE_TRACE_PACKET_EVENT_BYTES))
#define ENCODED_BYTES (((PACKET_BYTES + 2U) / 3U) * 4U)

/* What marks a line the host tools decode, so that they can tell a packet from
 * anything else the console carried. */
#define TRACE_LINE_MARKER "ZTRC64:"

/* How far through the run the example is. Tasks run one after another, so this
 * needs no locking. */
static bool operational_requested;
static uint32_t operational_cycles;
static bool overrun_next;
/* Which of the control task's work lengths to use next, wrapped by comparing
 * rather than by a remainder, which a target without a divide instruction
 * would pay for on every dispatch. */
static uint32_t control_step;

/* Timebase counts in a microsecond, from the frequency the port reports. Read
 * once before the run, since dividing is for initialization. */
static uint32_t counts_per_us;

/* Stands in for work, so a window holds something a timeline can show. A task
 * holds its window by watching the timebase the scheduler timestamps events
 * with, which every port has, rather than by sleeping, which not every target
 * can do. */
static void work(uint32_t microseconds) {
    const uint32_t counts = microseconds * counts_per_us;
    uint32_t started;
    if (zule_timebase_get(&started) != ZULE_RESULT_OK) {
        return;
    }
    uint32_t now = started;
    while ((now - started) < counts) {
        if (zule_timebase_get(&now) != ZULE_RESULT_OK) {
            break;
        }
    }
}

void zule_task_sense(void) {
    work(SENSE_WORK_US);
}

void zule_task_control(void) {
    if (overrun_next) {
        /* Past the task's three slots, so the window ends while it is still
         * running, which is the fault this example captures. */
        work(CONTROL_OVERRUN_WORK_US);
        return;
    }
    work(CONTROL_WORK_US + (control_step * CONTROL_WORK_STEP_US));
    ++control_step;
    if (control_step == CONTROL_WORK_STEPS) {
        control_step = 0U;
    }
}

void zule_task_mode_manager(void) {
    work(MODE_MANAGER_WORK_US);
    if (!operational_requested) {
        if (zule_schedule_request(ZULE_SCHEDULE_ID_OPERATIONAL) == ZULE_RESULT_OK) {
            operational_requested = true;
            puts("mode_manager: startup complete, switching to operational");
        }
        return;
    }
    /* The mode manager runs in the last slot of an operational cycle, so it
     * counts them, and arms the overrun for the cycle after the last one. */
    ++operational_cycles;
    if (operational_cycles == CYCLES_BEFORE_OVERRUN) {
        overrun_next = true;
        puts("mode_manager: cycles done, the next control run will overrun");
    }
}

/* The fault handler runs in tick context, so it only keeps the report. The
 * trace freezes itself on a fault, so nothing here has to. */
static zule_fault_info_t last_fault;
static bool fault_seen;

static void handle_fault(const zule_fault_info_t *fault) {
    last_fault = *fault;
    fault_seen = true;
}

/* The base64 alphabet of RFC 4648, which the host tools decode with. */
static const char base64_digits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
                                    "0123456789+/";

/* The six bits of a group of three bytes that one digit stands for. */
static char digit_of(uint32_t group, uint32_t shift) {
    return base64_digits[(size_t)((group >> shift) & 0x3FU)];
}

/* Encode count bytes into digits as base64, terminated, which takes
 * ENCODED_BYTES + 1 of room for a packet. A group short of three bytes is
 * padded, so a decoder reads back the bytes rather than a multiple of three. */
static void encode_base64(char *digits, const uint8_t *bytes, size_t count) {
    size_t read_at = 0U;
    size_t write_at = 0U;
    while (read_at < count) {
        const size_t left = count - read_at;
        const uint32_t first = bytes[read_at];
        const uint32_t second = (left > 1U) ? bytes[read_at + 1U] : 0U;
        const uint32_t third = (left > 2U) ? bytes[read_at + 2U] : 0U;
        const uint32_t group = (first << 16U) | (second << 8U) | third;
        digits[write_at] = digit_of(group, 18U);
        digits[write_at + 1U] = digit_of(group, 12U);
        digits[write_at + 2U] = (left > 1U) ? digit_of(group, 6U) : '=';
        digits[write_at + 3U] = (left > 2U) ? digit_of(group, 0U) : '=';
        read_at += 3U;
        write_at += 4U;
    }
    digits[write_at] = '\0';
}

/* Export the trace as packets, reading it a batch at a time, which is how an
 * application with a transport of its own would send it. */
static void export_trace(void) {
    zule_trace_event_t events[BATCH_EVENTS];
    uint8_t packet[PACKET_BYTES];
    char digits[ENCODED_BYTES + 1U];
    size_t exported = 0U;
    for (size_t count = zule_trace_read(events, BATCH_EVENTS); count != 0U;
         count = zule_trace_read(events, BATCH_EVENTS)) {
        const size_t bytes = zule_trace_pack(packet, sizeof(packet), events, count);
        encode_base64(digits, packet, bytes);
        printf("%s%s\n", TRACE_LINE_MARKER, digits);
        exported += count;
    }
    printf("Zule trace: exported %lu events\n", (unsigned long)exported);
}

int main(void) {
    /* The example prints as it runs, and a host pipes that to a file or a
     * checker, where a block-buffered stream would hold the printing until the
     * run ended. Unbuffered output costs a target nothing it was not paying: a
     * console sends a character at a time regardless. */
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    counts_per_us = zule_timebase_hz() / 1000000U;
    if (counts_per_us == 0U) {
        (void)fputs("the timebase is slower than 1 MHz, so the work would not be timed\n", stderr);
        return 1;
    }
    const zule_config_t config = {
        .on_fault = handle_fault,
        .schedule_id = ZULE_SCHEDULE_ID_STARTUP,
    };
    if (zule_configure(&config) != ZULE_RESULT_OK) {
        (void)fputs("Zule configuration failed\n", stderr);
        return 1;
    }
    puts("Zule trace: starting in the startup schedule");
    const zule_result_t result = zule_run();
    if (result != ZULE_RESULT_EXECUTION_OVERRUN) {
        (void)fprintf(stderr, "Zule stopped: %u, wanted the overrun\n", (unsigned int)result);
        return 1;
    }
    /* Casts rather than %zu and friends: a target's C library may be a small
     * one, and newlib-nano's printf has no length modifiers. */
    printf("Zule trace: control overran in schedule %lu, window %lu, at slot %lu (cycle %lu)\n",
           (unsigned long)last_fault.schedule_id, (unsigned long)last_fault.window_index,
           (unsigned long)last_fault.slot, (unsigned long)last_fault.cycle_count);

    /* The fault froze the trace, which is what makes it readable. */
    zule_trace_info_t info;
    zule_trace_info_get(&info);
    printf("Zule trace: %lu of %lu events held, frozen %lu\n", (unsigned long)info.held,
           (unsigned long)info.capacity, (unsigned long)info.frozen);
    if (info.held == info.capacity) {
        /* The ring wrapped, so the oldest events are gone and the trace is the
         * tail of the run rather than all of it. */
        puts("Zule trace: the trace filled, so it starts where the overwriting did");
    }
    if (!fault_seen) {
        (void)fputs("the fault handler never ran, so the trace is not the run's\n", stderr);
        return 1;
    }
    export_trace();
    /* The overrun is this example's successful end. */
    return 0;
}
