#ifndef ZULE_TRACE_HOOKS_H
#define ZULE_TRACE_HOOKS_H

/* Internal: the trace module's handlers, called by the module entry points in
 * zule_modules.c with the guarantees of the hooks they serve. Each is declared
 * only when its event is recorded, so an event nothing records has no push site
 * at all. */
#include "zule.h"
#include "zule_schedule.h"
#include "zule_schedule_definition.h"
#include "zule_trace.h"

#include <stddef.h>
#include <stdint.h>

#if ZULE_CONFIG_MODULE_TRACE
/* Start a run: discard what an unfrozen trace holds, so a trace covers one run,
 * and keep a frozen one, which records nothing until it is read or reset. Takes
 * the slot length for zule_trace_info_t. Fails with INVALID_CONFIG when the
 * schedules hold more than a record can name: a task ID above 255, or a window
 * index, slot, or schedule ID above 65535. */
zule_result_t zule_trace_init(const zule_schedule_definition_t *definition, uint32_t schedule_id);

#if ZULE_CONFIG_TRACE_TICK_START
void zule_trace_tick_start(uint32_t time_counts, uint32_t slot);
#endif
#if ZULE_CONFIG_TRACE_TICK_END
void zule_trace_tick_end(uint32_t time_counts);
#endif
#if ZULE_CONFIG_TRACE_TICK_TASK_RELEASE
void zule_trace_tick_task_release(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif
#if ZULE_CONFIG_TRACE_TICK_SCHEDULE_SWITCH
void zule_trace_tick_schedule_switch(uint32_t time_counts, uint32_t schedule_id);
#endif
#if ZULE_CONFIG_TRACE_TASK_START
void zule_trace_task_start(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif
#if ZULE_CONFIG_TRACE_TASK_END
void zule_trace_task_end(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif
#if ZULE_CONFIG_TRACE_FAULT || ZULE_CONFIG_TRACE_FREEZE_ON_FAULT
void zule_trace_fault(uint32_t time_counts, const zule_fault_info_t *fault);
#endif
#endif

#endif
