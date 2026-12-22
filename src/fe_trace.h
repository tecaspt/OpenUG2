#ifndef FE_TRACE_H
#define FE_TRACE_H

/* Optional headless return-path evidence: OPENUG2_FE_TRACE=1. */
void fe_trace_frame(long frame);
void fe_trace(const char *format, ...);

#endif
