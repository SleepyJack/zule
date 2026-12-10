#ifndef TRACE_SINK_H
#define TRACE_SINK_H

/* Where the example's exported trace goes, which is the target's to say: a
 * packet is bytes, and how bytes leave a target is the one thing this example
 * cannot write once for all of them. Each target under targets/ implements
 * this; see README.md.
 *
 * The bytes are a packet as zule_trace_pack() wrote it, handed over whole, so
 * an implementation neither frames nor buffers them. It must pass them through
 * unaltered: a console that translates a newline for a terminal's sake would
 * corrupt a packet, which is why a target with such a console writes its trace
 * past it rather than through it. */
#include <stddef.h>
#include <stdint.h>

void trace_sink_write(const uint8_t *bytes, size_t count);

#endif
