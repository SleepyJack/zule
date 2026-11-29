#ifndef ZULE_MODULES_H
#define ZULE_MODULES_H

/* Internal: the core's contract for modules, implemented by the modules layer in
 * zule_modules.c. Visible only within the Zule library, which also builds the
 * modules; applications cannot include it.
 *
 * It covers initialization and the hook entry points. Each is declared when an
 * enabled module needs it, as derived in zule_modules_config_apply.h. Hook entry
 * points take the same arguments and give the same guarantees as the user hooks
 * in zule_hooks.h, and are called first. */
#include "zule.h"
#include "zule_schedule.h"

#include <stddef.h>
#include <stdint.h>

#if ZULE_MODULES_ANY
/* Called on each run from scheduler initialization, in application context
 * before ticks start, after the schedule and the core's own checks pass, with
 * the ID of the schedule the run starts with. Each enabled module validates and
 * prepares, and the first failure is returned, normally INVALID_CONFIG. Modules
 * keep accumulated results unless they document otherwise. */
zule_result_t zule_modules_init(const zule_schedule_definition_t *definition, uint32_t schedule_id);
#endif

#if ZULE_MODULES_HOOK_TICK_START
void zule_modules_tick_start(uint32_t time_counts, uint32_t slot, uint32_t cycle_count);
#endif

#if ZULE_MODULES_HOOK_TICK_END
void zule_modules_tick_end(uint32_t time_counts);
#endif

#if ZULE_MODULES_HOOK_TICK_TASK_RELEASE
void zule_modules_tick_task_release(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif

#if ZULE_MODULES_HOOK_TICK_SCHEDULE_SWITCH
void zule_modules_tick_schedule_switch(uint32_t time_counts, uint32_t schedule_id);
#endif

#if ZULE_MODULES_HOOK_TASK_START
void zule_modules_task_start(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif

#if ZULE_MODULES_HOOK_TASK_END
void zule_modules_task_end(uint32_t time_counts, uint32_t task_id, size_t window_index);
#endif

#if ZULE_MODULES_HOOK_FAULT
/* Called in tick context when the first fault of a run is latched, before the
 * application's fault handler, with the same snapshot the handler receives. The
 * snapshot is valid only during the call. There is no user hook for this event:
 * an application receives faults through its handler. */
void zule_modules_fault(uint32_t time_counts, const zule_fault_info_t *fault);
#endif

#endif
