/* qemu-mps2-an385: the trace goes to standard output, which the board support's
 * rdimon carries to the host over semihosting, byte for byte, so the packets go
 * out as they are, among what the example prints. */
#include "trace_sink.h"

#include <stdio.h>

void trace_sink_write(const uint8_t *bytes, size_t count) {
    if (fwrite(bytes, 1U, count, stdout) != count) {
        (void)fputs("the trace could not be written\n", stderr);
    }
}
