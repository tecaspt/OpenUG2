#include "fe_trace.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static long current_frame = -1;

void fe_trace_frame(long frame) { current_frame = frame; }

void fe_trace(const char *format, ...)
{
    if (!getenv("OPENUG2_FE_TRACE")) return;
    va_list args;
    va_start(args, format);
    fprintf(stderr, "FE_TRACE f=%ld ", current_frame);
    vfprintf(stderr, format, args);
    fputc('\n', stderr);
    va_end(args);
}
