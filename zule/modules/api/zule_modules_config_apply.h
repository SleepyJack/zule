#ifndef ZULE_MODULES_CONFIG_APPLY_H
#define ZULE_MODULES_CONFIG_APPLY_H

/* Apply the module settings: included by zule_config_apply.h after the core
 * settings, it supplies the module defaults from zule_modules_config_defaults.h,
 * then checks the values and derives the conditions below.
 *
 * The derived conditions are what the core reads: whether to initialize
 * modules, and whether to call the module entry point for each hook. The core
 * never names a module. A module adds its setting to ZULE_MODULES_ANY and to the
 * condition of each hook it consumes, to ZULE_MODULES_TASK_DATA if it keeps
 * data for each task, and to ZULE_MODULES_SCHEDULE_DATA if it keeps data for
 * each schedule. */

#include "zule_modules_config_defaults.h"

#if ZULE_CONFIG_MODULE_TICK_TIMING != 0 && ZULE_CONFIG_MODULE_TICK_TIMING != 1
#error "ZULE_CONFIG_MODULE_TICK_TIMING must be 0 or 1"
#endif

#if ZULE_CONFIG_MODULE_TASK_STATS != 0 && ZULE_CONFIG_MODULE_TASK_STATS != 1
#error "ZULE_CONFIG_MODULE_TASK_STATS must be 0 or 1"
#endif

#if ZULE_CONFIG_MODULE_TRACE != 0 && ZULE_CONFIG_MODULE_TRACE != 1
#error "ZULE_CONFIG_MODULE_TRACE must be 0 or 1"
#endif

#if ZULE_CONFIG_TRACE_TICK_START != 0 && ZULE_CONFIG_TRACE_TICK_START != 1
#error "ZULE_CONFIG_TRACE_TICK_START must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_TICK_END != 0 && ZULE_CONFIG_TRACE_TICK_END != 1
#error "ZULE_CONFIG_TRACE_TICK_END must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_TICK_TASK_RELEASE != 0 && ZULE_CONFIG_TRACE_TICK_TASK_RELEASE != 1
#error "ZULE_CONFIG_TRACE_TICK_TASK_RELEASE must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH != 0 && ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH != 1
#error "ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_TASK_START != 0 && ZULE_CONFIG_TRACE_TASK_START != 1
#error "ZULE_CONFIG_TRACE_TASK_START must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_TASK_END != 0 && ZULE_CONFIG_TRACE_TASK_END != 1
#error "ZULE_CONFIG_TRACE_TASK_END must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_FAULT != 0 && ZULE_CONFIG_TRACE_FAULT != 1
#error "ZULE_CONFIG_TRACE_FAULT must be 0 or 1"
#endif
#if ZULE_CONFIG_TRACE_FREEZE_ON_FAULT != 0 && ZULE_CONFIG_TRACE_FREEZE_ON_FAULT != 1
#error "ZULE_CONFIG_TRACE_FREEZE_ON_FAULT must be 0 or 1"
#endif

/* The ring wraps by masking, so its capacity is a power of two, and holding one
 * event would leave nothing of a run to read. */
#if ZULE_CONFIG_MODULE_TRACE && (ZULE_CONFIG_TRACE_EVENTS < 2 ||                                   \
                                 (ZULE_CONFIG_TRACE_EVENTS & (ZULE_CONFIG_TRACE_EVENTS - 1)) != 0)
#error "ZULE_CONFIG_TRACE_EVENTS must be a power of two of at least two"
#endif

/* 1 when any module is enabled; the core then calls zule_modules_init(). */
#define ZULE_MODULES_ANY                                                                           \
    (ZULE_CONFIG_MODULE_TICK_TIMING || ZULE_CONFIG_MODULE_TASK_STATS || ZULE_CONFIG_MODULE_TRACE)

/* 1 when the trace records an event, which is what makes it a hook consumer.
 * Spelled out for each event, since MISRA C:2012 leaves out the preprocessor's
 * pasting operator. */
#define ZULE_TRACE_RECORDS_TICK_START (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TICK_START)
#define ZULE_TRACE_RECORDS_TICK_END (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TICK_END)
#define ZULE_TRACE_RECORDS_TICK_TASK_RELEASE                                                       \
    (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TICK_TASK_RELEASE)
#define ZULE_TRACE_RECORDS_TICK_SCHEDULE_SWITCH                                                    \
    (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH)
#define ZULE_TRACE_RECORDS_TASK_START (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TASK_START)
#define ZULE_TRACE_RECORDS_TASK_END (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_TASK_END)
#define ZULE_TRACE_RECORDS_FAULT (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_FAULT)
#define ZULE_TRACE_FREEZES_ON_FAULT (ZULE_CONFIG_MODULE_TRACE && ZULE_CONFIG_TRACE_FREEZE_ON_FAULT)

/* For each hook, 1 when any enabled module consumes it. */
#define ZULE_MODULES_HOOK_TICK_START                                                               \
    (ZULE_CONFIG_MODULE_TICK_TIMING || ZULE_CONFIG_MODULE_TASK_STATS ||                            \
     ZULE_TRACE_RECORDS_TICK_START)
#define ZULE_MODULES_HOOK_TICK_END (ZULE_CONFIG_MODULE_TICK_TIMING || ZULE_TRACE_RECORDS_TICK_END)
#define ZULE_MODULES_HOOK_TICK_TASK_RELEASE                                                        \
    (ZULE_CONFIG_MODULE_TASK_STATS || ZULE_TRACE_RECORDS_TICK_TASK_RELEASE)
#define ZULE_MODULES_HOOK_TICK_SCHEDULE_SWITCH                                                     \
    (ZULE_CONFIG_MODULE_TASK_STATS || ZULE_TRACE_RECORDS_TICK_SCHEDULE_SWITCH)
#define ZULE_MODULES_HOOK_TASK_START                                                               \
    (ZULE_CONFIG_MODULE_TASK_STATS || ZULE_TRACE_RECORDS_TASK_START)
#define ZULE_MODULES_HOOK_TASK_END (ZULE_CONFIG_MODULE_TASK_STATS || ZULE_TRACE_RECORDS_TASK_END)

/* The fault event, which only modules receive. The trace takes it to record a
 * fault, to stop recording at one, or both. */
#define ZULE_MODULES_HOOK_FAULT (ZULE_TRACE_RECORDS_FAULT || ZULE_TRACE_FREEZES_ON_FAULT)

/* 1 when any enabled module keeps data for each task. The generated schedule
 * then defines that storage, with one entry per task; see
 * zule_modules_task_data.h. */
#define ZULE_MODULES_TASK_DATA (ZULE_CONFIG_MODULE_TASK_STATS)

/* 1 when any enabled module keeps data for each schedule. The generated schedule
 * then defines that storage, with one entry per schedule; see
 * zule_modules_schedule_data.h. */
#define ZULE_MODULES_SCHEDULE_DATA (ZULE_CONFIG_MODULE_TASK_STATS)

/* Modules receive timestamps, so they require the timebase. */
#if ZULE_MODULES_ANY && !ZULE_CONFIG_TIMEBASE
#error "Enabled modules require ZULE_CONFIG_TIMEBASE"
#endif

#endif
