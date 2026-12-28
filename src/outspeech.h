#ifndef OPENUG2_OUTSPEECH_H
#define OPENUG2_OUTSPEECH_H
#include <stdint.h>
#include "speech.h"
/* A confirmed visit blocks speech through loading, the scene and shop pages. */
static inline int outspeech_shop_blocked(int loading, int scene, int crib, int page) {
    return loading || scene || crib || page;
}
/* All calls are made on the frame thread. The loader owns one detached job.
 * Cancel invalidates pending work without joining; keep calling update to reap it.
 * Destroy joins any outstanding work and is intended for final shutdown. */
typedef struct OutSpeech OutSpeech;
OutSpeech *outspeech_create(const char *root);
void outspeech_request(OutSpeech *s, unsigned moment, unsigned voice, uint32_t random_value, uint32_t now);
/* Returns an owned clip when ready within 1500 ms, otherwise NULL. */
Speech *outspeech_update(OutSpeech *s, uint32_t now, int enabled);
void outspeech_cancel(OutSpeech *s);
int outspeech_busy(const OutSpeech *s);
void outspeech_destroy(OutSpeech *s);
/* Configure only while idle; the callback runs on the decoder worker. */
void outspeech_set_decode_hook(OutSpeech *s, void (*hook)(void *), void *data);
#endif
