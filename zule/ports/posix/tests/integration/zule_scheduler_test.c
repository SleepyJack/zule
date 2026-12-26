/* Keep test assertions active in release builds too. */
#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>

#include "zule.h"
#include "zule_schedule_ids.h"
#include "zule_task_ids.h"
#include "zule_tasks.h"

/* The core on the real POSIX port: a schedule generated from schedule.json,
 * dispatched by the port's timer thread, on the host's own clock. The port's
 * own tests beside this one drive the port contract directly and never start
 * the scheduler, so this is where the two meet.
 *
 * What it checks is what only the pair can show: that ticks from a real timer
 * dispatch the right task in the right slot, cycle after cycle, that a task can
 * stop the run, and that the run reports the stop rather than a fault. Timing
 * margins are deliberately wide, since the host schedules the timer thread
 * alongside everything else it is running: a 5 ms slot gives each task a whole
 * slot of budget to do nothing in. */

#define CYCLES 10U

static uint32_t sample_runs;
static uint32_t control_runs;
static uint32_t supervise_runs;

/* The order tasks ran in, as a cycle's worth of task IDs repeated: a slot that
 * dispatched the wrong task would show up here rather than in the counts. */
static uint8_t order[3U * CYCLES];
static uint32_t order_count;

static void record(uint8_t task_id) {
    if (order_count < (sizeof(order) / sizeof(order[0]))) {
        order[order_count] = task_id;
        ++order_count;
    }
}

void zule_task_sample(void) {
    ++sample_runs;
    record(ZULE_TASK_ID_SAMPLE);
}

void zule_task_control(void) {
    ++control_runs;
    record(ZULE_TASK_ID_CONTROL);
}

/* The last task of the cycle, so a run of whole cycles ends with this one. */
void zule_task_supervise(void) {
    ++supervise_runs;
    record(ZULE_TASK_ID_SUPERVISE);
    if (supervise_runs == CYCLES) {
        assert(zule_terminate() == ZULE_RESULT_OK);
    }
}

static zule_fault_info_t last_fault;
static bool fault_seen;

static void handle_fault(const zule_fault_info_t *fault) {
    /* Tick context: keep the report and let zule_run() return it. */
    last_fault = *fault;
    fault_seen = true;
}

int main(void) {
    const zule_config_t config = {
        .on_fault = handle_fault,
        .schedule_id = ZULE_SCHEDULE_ID_MAIN,
    };
    assert(zule_configure(&config) == ZULE_RESULT_OK);

    /* Returns when the supervisor stops the run, which is the only way out
     * here: a fault would return its reason instead. */
    const zule_result_t result = zule_run();
    assert(!fault_seen);
    assert(last_fault.reason == ZULE_RESULT_OK);
    assert(result == ZULE_RESULT_TERMINATED);

    /* Every cycle ran every task once, and the run stopped in the cycle the
     * supervisor asked it to. */
    assert(supervise_runs == CYCLES);
    assert(sample_runs == CYCLES);
    assert(control_runs == CYCLES);

    /* In the order the schedule places them, cycle after cycle. */
    assert(order_count == 3U * CYCLES);
    for (uint32_t index = 0U; index < order_count; index += 3U) {
        assert(order[index] == ZULE_TASK_ID_SAMPLE);
        assert(order[index + 1U] == ZULE_TASK_ID_CONTROL);
        assert(order[index + 2U] == ZULE_TASK_ID_SUPERVISE);
    }

    /* The run is over, so the scheduler refuses what only a run can do, and a
     * second run would start from the configuration again. */
    assert(zule_terminate() == ZULE_RESULT_NOT_INITIALIZED);
    return 0;
}
