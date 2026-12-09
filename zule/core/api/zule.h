#ifndef ZULE_H
#define ZULE_H

#include "zule_config_apply.h"
#include "zule_hooks.h"

#include <stddef.h>
#include <stdint.h>

typedef enum {
    ZULE_RESULT_OK,
    ZULE_RESULT_NOT_INITIALIZED,
    ZULE_RESULT_INVALID_SCHEDULE,
    ZULE_RESULT_DISPATCH_MISSED,
    ZULE_RESULT_EXECUTION_OVERRUN,
    ZULE_RESULT_PORT_ERROR,
    ZULE_RESULT_ALREADY_RUNNING,
    ZULE_RESULT_INVALID_CONFIG,
    ZULE_RESULT_TICK_TIMING,
    ZULE_RESULT_TERMINATED,
} zule_result_t;

typedef struct {
    /* DISPATCH_MISSED, EXECUTION_OVERRUN, or TICK_TIMING. */
    zule_result_t reason;
    /* The active schedule's ID, as in zule_schedule_ids.h; window_index is an
     * index into its windows. */
    uint32_t schedule_id;
    size_t window_index;
    /* Slot at which the fault was detected. */
    uint32_t slot;
    /* Zero-based cycle count, reset at initialization and continuing across
     * schedule switches. Wraps modulo 2^32. A fault detected at slot zero
     * reports the new cycle, even if the faulting window started in the
     * previous cycle. */
    uint32_t cycle_count;
    /* ID of the active window's task: the faulting task, or for a tick timing
     * fault, the task whose window is in progress or next to start. */
    uint32_t task_id;
#if ZULE_CONFIG_TICK_CHECK
    /* Deviation of the tick that detected the fault from its expected time, in
     * timebase counts: positive when late, negative when early. */
    int32_t tick_deviation_counts;
#endif
} zule_fault_info_t;

/* Called once after the first missed-dispatch, overrun, or tick timing fault is
 * latched.
 * Runs in tick/ISR context (the excluded timer thread on native ports), possibly
 * interrupting a task. Must be bounded and nonblocking: do not allocate, log
 * synchronously, call Zule APIs or port lifecycle functions, or wait for main.
 * The snapshot pointer is valid only during the call; copy it if needed later.
 * Application-owned state shared with main needs appropriate synchronization.
 * Returning does not clear the fault or terminate an overrunning function.
 * Initialization and port errors do not invoke this handler. */
typedef void (*zule_fault_handler_t)(const zule_fault_info_t *fault);

#if ZULE_CONFIG_WATCHDOG
/* What the scheduler is doing, for an application servicing a watchdog. */
typedef enum {
    /* Running normally: the tick is processing slots and dispatching tasks. */
    ZULE_WATCHDOG_RUNNING,
    /* A task has requested a stop, and the run is ending. Ticks continue until
     * the task returns and zule_run() stops them, which is an orderly shutdown
     * rather than a failure. */
    ZULE_WATCHDOG_TERMINATING,
    /* A fault is latched: no task is dispatched and no schedule switches
     * again. Ticks continue until zule_run() returns, which an overrunning
     * task can prevent indefinitely. */
    ZULE_WATCHDOG_FAULTED,
} zule_watchdog_state_t;

typedef struct {
    zule_watchdog_state_t state;
    /* The latched fault with ZULE_WATCHDOG_FAULTED, and OK otherwise. */
    zule_result_t reason;
    /* The slot this tick processed, and the cycle it was in. */
    uint32_t slot;
    uint32_t cycle_count;
} zule_watchdog_info_t;

/* Called at the end of every tick, after the tick's checks, releases and any
 * schedule switch, so it reports what this tick concluded. Enabled by
 * ZULE_CONFIG_WATCHDOG, and then defined by the application.
 *
 * It is for servicing a hardware watchdog with what the scheduler knows, and
 * Zule never services one itself: the policy, the peripheral, and what a reset
 * means are the application's. Service the watchdog unless the state is
 * ZULE_WATCHDOG_FAULTED, which is the whole of the rule; a system that wants a
 * fault to reset it simply stops.
 *
 * Calls continue after a fault, which is what makes a watchdog worth having:
 * an overrunning task never returns, so zule_run() never stops the tick, and
 * this is the only code still running that can decline to service.
 *
 * Tick context, with the same rules as the fault handler: bounded,
 * nonblocking, no Zule or port calls, and the pointer is valid only during the
 * call. It is not a hook, carries no timestamp, and needs no timebase.
 *
 * Nothing calls it once zule_run() has returned, however the run ended, so
 * servicing from then on is the application's own. */
void zule_user_watchdog(const zule_watchdog_info_t *info);
#endif

typedef struct {
    zule_fault_handler_t on_fault;
    /* The schedule zule_run() starts, as a schedule ID from the generated
     * zule_schedule_ids.h, such as ZULE_SCHEDULE_ID_MAIN for a single schedule.
     * ID 0 is the first schedule by name. */
    uint32_t schedule_id;
} zule_config_t;

/* Copy configuration while stopped. While running, return ALREADY_RUNNING.
 * Otherwise NULL, or a schedule ID that is not one of the application's
 * schedules, returns INVALID_CONFIG without changing the previous config.
 * Configuration is optional: without it, zule_run() starts the schedule with ID
 * 0 and notifies no fault handler. A null handler disables notification while
 * faults still latch. The copied configuration persists across runs. Use the
 * same application context as zule_run(); concurrent configuration is
 * unsupported. */
zule_result_t zule_configure(const zule_config_t *config);

/* Return the immutable diagnostic name for a declared task, or NULL for an
 * unknown ID or when the schedule has no names. Task IDs are task indexes,
 * starting at zero, as defined by the generated zule_task_ids.h. The linked schedule and names must
 * remain valid and unchanged for the lifetime of the application. */
const char *zule_task_name_get(uint32_t task_id);

/* Initialize the scheduler, start periodic ticks, and dispatch tasks until a
 * scheduler or port failure, or a termination request. This blocking entry point
 * must be called from one application context; recursive calls return
 * ALREADY_RUNNING. Concurrent calls from separate application threads are
 * unsupported. Tick delivery is stopped and quiesced before returning. Tasks
 * must return for the runner to exit. */
zule_result_t zule_run(void);

/* Request that the scheduler stop, so that zule_run() returns TERMINATED. Call
 * from a task. The requesting task runs to its end as usual, and the run then
 * returns without dispatching another task: a task already released is not
 * dispatched, and tick delivery is stopped and quiesced before returning, as on
 * any other exit. A request cannot be withdrawn, and repeating it changes
 * nothing. Ticks are delivered until the run returns, so one may still retire a
 * window, release a task that is then never dispatched, or latch a fault and
 * notify the handler. A fault latched before the run returns takes precedence,
 * so zule_run() reports the fault rather than the request; one latched after
 * that does not change what zule_run() returns. Returns OK, or NOT_INITIALIZED
 * when the scheduler is not running. Each run starts with no request pending, so a terminated
 * application can call zule_run() again. */
zule_result_t zule_terminate(void);

/* Exclude tick context around a few instructions of a task. Zule protects its
 * own state; application data shared between application context and tick
 * context is the application's to protect, and these are for the cases where
 * atomic access for the target is not enough. Call them from a task: a tick
 * hook and the fault handler already exclude tasks and each other, must not
 * call these, and no Zule API may be called while a section is held. Sections
 * nest, and the outermost exit ends exclusion; an exit without an enter does
 * nothing. What a section holds delays the tick, so hold it for a few
 * instructions only: one that spans a slot boundary causes the dispatch or tick
 * timing fault it was taken to report. */
void zule_critical_enter(void);
void zule_critical_exit(void);

/* Request a switch to another schedule, by schedule ID from the generated
 * zule_schedule_ids.h. Call from a task. The switch takes effect at the start of
 * the next cycle, after the current schedule's final window: its first window
 * starts at slot 0 of the new schedule, and the cycle count continues. A later
 * request before then replaces an earlier one, and requesting the active
 * schedule cancels a pending switch. No switch takes place while a fault is
 * latched. Returns OK; INVALID_CONFIG for an ID that is not one of the
 * application's schedules, keeping any earlier request; and NOT_INITIALIZED when
 * the scheduler is not running. Each run starts with the configured schedule,
 * with no request pending. */
zule_result_t zule_schedule_request(uint32_t schedule_id);

#if ZULE_CONFIG_SLOT_COUNT
/* Read the slots elapsed since initialization into *slots, for timing an
 * application's own work in units of the schedule rather than of a clock. One
 * slot is ZULE_SLOT_US microseconds, from the generated zule_schedule_timing.h,
 * whatever schedule is active, so the count converts to time across cycles and
 * schedule switches alike: a task that records the count and compares it with a
 * later one measures nominal elapsed time, which is what a cyclic application
 * counting its own executions measures, and is correct for a task placed in
 * several windows or at uneven intervals.
 *
 * The count wraps modulo 2^32, so measure by unsigned subtraction, as with
 * timebase counts. It counts the scheduler's slots, not real time: it advances
 * with the slot, so it stops while a fault is latched, and it says nothing about
 * tick accuracy, which ZULE_CONFIG_TICK_CHECK and the tick timing module
 * measure. For timing finer than a slot, read the timebase instead.
 *
 * Call from a task. Returns OK; INVALID_CONFIG for a null pointer; and
 * NOT_INITIALIZED when the scheduler is not running, leaving *slots unchanged.
 * Declared only when ZULE_CONFIG_SLOT_COUNT is enabled, and it needs no
 * timebase. */
zule_result_t zule_slot_count_get(uint32_t *slots);
#endif

#if ZULE_CONFIG_TIMEBASE
/* Return the timebase frequency in counts per second, for converting hook
 * timestamps and other timebase counts. Nonzero, constant, and callable at any
 * time. Declared only when ZULE_CONFIG_TIMEBASE is enabled. */
uint32_t zule_timebase_hz(void);

/* Read the timebase into *counts, in the same counts and clock that hook
 * timestamps use, so an application can place its own events against them and
 * measure intervals of its own. The count is free-running and wraps modulo
 * 2^32, so measure by unsigned subtraction, as with hook timestamps. Call from
 * a task; the timebase runs only while the scheduler does. Returns OK;
 * INVALID_CONFIG for a null pointer; and NOT_INITIALIZED when the scheduler is
 * not running, leaving *counts unchanged. Declared only when
 * ZULE_CONFIG_TIMEBASE is enabled. */
zule_result_t zule_timebase_get(uint32_t *counts);
#endif

#endif
