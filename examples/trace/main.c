#include <stdbool.h>
#include <stdio.h>

#include "zule.h"
#include "zule_schedule_ids.h"
#include "zule_tasks.h"
#include "zule_trace.h"

/* Capture a run in the trace module, and write it out for the host tools. The
 * run is made to be worth looking at: it starts in the startup schedule,
 * switches to the operational one, runs a few cycles of work, and then has the
 * control task overrun its budget, which faults and freezes the trace. The
 * trace therefore holds the whole run, from its first tick to the fault, and
 * the file this writes decodes into a timeline; see README.md. */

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

/* The default file the trace is written to, which argv[1] replaces. */
#define DEFAULT_TRACE_PATH "zule_trace.ztrc"

/* Events read from the trace at a time, and the packet that many fill. A real
 * application sizes these by what its transport sends at once. */
#define BATCH_EVENTS 32U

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

/* Write the trace as packets, reading it a batch at a time, which is how an
 * application with a transport of its own would send it. */
static bool write_trace(const char *path) {
    FILE *const file = fopen(path, "wb");
    if (file == NULL) {
        (void)fprintf(stderr, "cannot write %s\n", path);
        return false;
    }
    zule_trace_event_t events[BATCH_EVENTS];
    uint8_t packet[ZULE_TRACE_PACKET_HEADER_BYTES + (BATCH_EVENTS * ZULE_TRACE_PACKET_EVENT_BYTES)];
    size_t written = 0U;
    for (size_t count = zule_trace_read(events, BATCH_EVENTS); count != 0U;
         count = zule_trace_read(events, BATCH_EVENTS)) {
        const size_t bytes = zule_trace_pack(packet, sizeof(packet), events, count);
        if (fwrite(packet, 1U, bytes, file) != bytes) {
            (void)fprintf(stderr, "cannot write %s\n", path);
            (void)fclose(file);
            return false;
        }
        written += count;
    }
    if (fclose(file) != 0) {
        (void)fprintf(stderr, "cannot write %s\n", path);
        return false;
    }
    printf("Zule trace: wrote %lu events to %s\n", (unsigned long)written, path);
    return true;
}

int main(int argc, char *argv[]) {
    (void)setvbuf(stdout, NULL, _IONBF, 0);
    /* A target's C library may hand main() an empty argument rather than none:
     * semihosting gives argv[0] whether or not a command line was passed. */
    const char *path = DEFAULT_TRACE_PATH;
    if ((argc > 1) && (argv[1] != NULL) && (argv[1][0] != '\0')) {
        path = argv[1];
    }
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
    if (!fault_seen || !write_trace(path)) {
        return 1;
    }
    /* The overrun is this example's successful end. */
    return 0;
}
