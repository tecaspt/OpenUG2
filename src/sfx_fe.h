/* sfx_fe.h -- front-end menu sounds from the retail FE banks (OpenUG2 task AQ).
 *
 * The menu (gui_view and the FE hosts) names navigation events; this module owns the two retail
 * front-end banks and plays one short sample per event, on the audio thread, through sfx_play.
 * The game thread pushes up to SFX_FE_QUEUE - 1 events into a single-producer/single-consumer
 * ring. Atomic indices publish each slot and release it after use. Each audio callback drains
 * the events already queued when sfx_fe_render starts, then mixes the voices into the buffer.
 *
 * The default action table selects common-bank samples and starts their three graph layers.
 * Page overrides, shared audio RNG state and the original panning law require further tracing. */
#ifndef OPENUG2_SFX_FE_H
#define OPENUG2_SFX_FE_H

#include <stdint.h>

typedef struct SfxFe SfxFe;

/* Navigation events, the vocabulary gui_view emits. Values are the ring's payload: stable across
 * translation units, never renumbered while a build is live. */
enum {
    SFX_FE_MOVE = 0,       /* focus / carousel selection moved, any screen */
    SFX_FE_SCROLL,         /* the list scrolled while focus stayed put */
    SFX_FE_ACCEPT,         /* confirm / activate the focused entry */
    SFX_FE_BACK,           /* back / exit a screen */
    SFX_FE_ERROR,          /* an input the screen refused (locked row, bad entry) */
    SFX_FE_TAB,            /* category / tab / device-selector change */
    SFX_FE_SCREEN_IN,      /* a screen finished entering */
    SFX_FE_SCREEN_OUT,     /* a screen began exiting */
    SFX_FE_DIALOG_OPEN,
    SFX_FE_DIALOG_CLOSE,
    SFX_FE_UP, SFX_FE_DOWN, SFX_FE_LEFT, SFX_FE_RIGHT,
    SFX_FE_GPS_CONNECTED,
    SFX_FE_EVENT_COUNT
};

#define SFX_FE_QUEUE 16    /* pending events; overflow drops the NEWEST (a stuck key loses a blip, not audio) */

/* Opens SOUND/FE/FE_MB.abk and SOUND/GLOBAL/FE_COMMON_MB.abk under dataroot and decodes the
 * mapped clips. NULL when neither bank opens (the host keeps silent menus, like sfg_create). */
SfxFe *sfx_fe_create(const char *dataroot, uint32_t out_rate);
void sfx_fe_destroy(SfxFe *m);

/* The host publishes the product of the master and SFX sliders (0..1). */
void sfx_fe_set_volume(SfxFe *m, float volume);

/* Game thread: push one event. 1 when queued, 0 when the ring is full (dropped). Thread-safe
 * against the audio thread (producer = this thread only). */
int sfx_fe_event(SfxFe *m, int event);

/* Audio thread: drains the queue and adds the mono mix to the device buffer. */
void sfx_fe_render(SfxFe *m, int16_t *out, int n);

unsigned sfx_fe_dropped(const SfxFe *m);    /* ring-full and muted drops (tests/telemetry) */
int sfx_fe_voices(const SfxFe *m);          /* observe only while the callback is idle (tests) */
int sfx_fe_event_voice(const SfxFe *m, int event);  /* mapped clip index, -1 = silent event */

#endif
