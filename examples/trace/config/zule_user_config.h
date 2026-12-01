#ifndef ZULE_USER_CONFIG_H
#define ZULE_USER_CONFIG_H

/* Trace example build settings. */
#define ZULE_CONFIG_TASK_NAMES 1

/* The timebase, which timestamps every event. */
#define ZULE_CONFIG_TIMEBASE 1

#define ZULE_CONFIG_MODULE_TRACE 1

/* Every kind of event, including the ticks, which are off by default: this
 * example exists to show what a trace can hold. A tick costs two events, a
 * task's run three, so the run below records about 120 of them; see
 * "Sizing the trace" in README.md. */
#define ZULE_CONFIG_TRACE_EVENTS 256
#define ZULE_CONFIG_TRACE_TICK_START 1
#define ZULE_CONFIG_TRACE_TICK_END 1

#endif
