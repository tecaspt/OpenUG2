#ifndef OPENUG2_FLIGHT_REC_H
#define OPENUG2_FLIGHT_REC_H
/* Gameplay flight recorder for device bug reports: a small tab separated text log of pose, GPS
 * decisions, lighting state and screen changes. No personal data and no paths. All calls are no-ops
 * until fr_open succeeds; main thread only. */
#define FR_CAP (8*1024*1024)      /* bytes per file */
#define FR_WATCH_MAX 12
typedef struct { float v[FR_WATCH_MAX]; int n; } FrWatch;
int fr_open(const char *path);            /* keeps the previous session as "<path>.prev" */
int fr_on(void);
void fr_line(char tag,const char *fmt,...);
void fr_frame(double seconds);            /* session clock; flushes about every 2 s */
void fr_flush(void);
void fr_close(void);
/* 1 when any value moved by more than rel (relative to the larger magnitude) and abs_min since the last
 * call; remembers the new values either way. The first call returns 1. */
int fr_changed(FrWatch *w,const float *v,int n,float rel,float abs_min);
/* 1 once per whole second of the session clock per slot (0..7). */
int fr_every_second(int slot);
#endif
