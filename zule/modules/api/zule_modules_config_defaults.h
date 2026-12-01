#ifndef ZULE_MODULES_CONFIG_DEFAULTS_H
#define ZULE_MODULES_CONFIG_DEFAULTS_H

/* The module settings and their defaults. Included by
 * zule_modules_config_apply.h, after any zule_user_config.h; not included on
 * its own. Each module is enabled by a ZULE_CONFIG_MODULE_... setting, defaulting
 * to 0. */

/* Tick timing: worst tick deviations and longest tick handler; see
 * zule_tick_timing.h. */
#ifndef ZULE_CONFIG_MODULE_TICK_TIMING
#define ZULE_CONFIG_MODULE_TICK_TIMING 0
#endif

/* Task statistics: execution times and dispatch latency for each task, and
 * totals for each schedule; see zule_task_stats.h. */
#ifndef ZULE_CONFIG_MODULE_TASK_STATS
#define ZULE_CONFIG_MODULE_TASK_STATS 0
#endif

/* Trace: a ring of the events the scheduler reports, to read back after a
 * fault; see zule_trace.h. The settings below apply when it is enabled. */
#ifndef ZULE_CONFIG_MODULE_TRACE
#define ZULE_CONFIG_MODULE_TRACE 0
#endif

/* Events the ring holds at once, each eight bytes of static storage. How many a
 * trace needs depends on the schedule and the memory there is to spare. */
#ifndef ZULE_CONFIG_TRACE_EVENTS
#define ZULE_CONFIG_TRACE_EVENTS 256
#endif

/* Which events the trace records. Each is a hook the module then consumes, so
 * an event nothing records costs the tick nothing.
 *
 * Task release, start, and end say what ran and when, and a schedule switch
 * says in which schedule, which is what a timeline needs; a release is reported
 * in tick context at its window's start slot, which is what places the events
 * after it. Tick start and end report every tick, two events each tick, so they
 * are off unless a trace of the ticks themselves is wanted. */
#ifndef ZULE_CONFIG_TRACE_TICK_START
#define ZULE_CONFIG_TRACE_TICK_START 0
#endif
#ifndef ZULE_CONFIG_TRACE_TICK_END
#define ZULE_CONFIG_TRACE_TICK_END 0
#endif
#ifndef ZULE_CONFIG_TRACE_TICK_TASK_RELEASE
#define ZULE_CONFIG_TRACE_TICK_TASK_RELEASE 1
#endif
#ifndef ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH
#define ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH 1
#endif
#ifndef ZULE_CONFIG_TRACE_TASK_START
#define ZULE_CONFIG_TRACE_TASK_START 1
#endif
#ifndef ZULE_CONFIG_TRACE_TASK_END
#define ZULE_CONFIG_TRACE_TASK_END 1
#endif

/* Whether a run records that it started, with the schedule it started in. It
 * is the one event a decoder cannot do without for a file of several schedules:
 * a window is an index into whichever schedule is active, and a trace otherwise
 * says which only where it records a switch. */
#ifndef ZULE_CONFIG_TRACE_RUN_START
#define ZULE_CONFIG_TRACE_RUN_START 1
#endif

/* Whether the first fault of a run is recorded, and whether it stops recording.
 * Stopping is what keeps the run up to a fault: the ticks after one still
 * report events, which would otherwise overwrite the lead-up. Keep recording
 * through faults only to freeze the trace somewhere else, with
 * zule_trace_freeze(). */
#ifndef ZULE_CONFIG_TRACE_FAULT
#define ZULE_CONFIG_TRACE_FAULT 1
#endif
#ifndef ZULE_CONFIG_TRACE_FREEZE_ON_FAULT
#define ZULE_CONFIG_TRACE_FREEZE_ON_FAULT 1
#endif

#endif
