/* Retail speech and NIS audio from SDATA/sdat.viv. */
#ifndef OPENUG2_SPEECH_H
#define OPENUG2_SPEECH_H

#include <stddef.h>
#include <stdint.h>

typedef struct Speech Speech;   /* opaque */

typedef enum SpeechCue {
    SPEECH_INTRO_SMS,
    SPEECH_AIRPORT_VOICE,
    SPEECH_AIRPORT_NIS,
    SPEECH_SHOP_ENTER,
    SPEECH_SHOP_EXIT,
    SPEECH_CUE_COUNT
} SpeechCue;

/* Resolves a supported cue in its bank's .idx and returns the offset in .big. */
int speech_cue_offset(SpeechCue cue, const unsigned char *idx, size_t size, uint32_t *offset);

/* Pure race-intro selection. scene is 1..28, camera is the effective retail
 * camera selector 0..13 (track plus context adjustment), race_mode_three tests
 * retail race-options +0x1c == 3. Missing tuples return 0, without fallback. */
int speech_intro_offset(unsigned scene, unsigned camera, int race_mode_three,
                        const unsigned char *idx, size_t size, uint32_t *offset);
/* Loads one selected race-intro clip; caller owns it and mixes/stops it as other Speech clips. */
Speech *speech_load_intro(const char *root, unsigned scene, unsigned camera, int race_mode_three);

/* Load the mapped clips in one archive pass. Each unavailable clip is NULL. */
void speech_load_cues(const char *dataroot, Speech *clips[SPEECH_CUE_COUNT]);

/* Decode a MicroTalk stream by zero-based SCHl ordinal at its native rate. */
Speech *speech_create(const char *dataroot, int stream);
void speech_destroy(Speech *s);

/* PCM rate and count of the loaded stream (22 050 Hz and 296 250 for stream 0). */
uint32_t speech_rate(const Speech *s);
uint32_t speech_samples(const Speech *s);

/* Starts the line at `volume` (clamped 0..1; a NaN is silent), resampled by the mixer to the
 * output rate configured for the clip. Returns the mixer's voice handle (> 0), or 0 when there is
 * nothing to play. A mutator: call it on the audio thread, or with the device locked. */
int speech_play(Speech *s, float volume);
void speech_stop(Speech *s);

/* ADDS the line's current samples into out[0..n) (mono S16), saturating, never overwriting —
 * sfx_play.h's sfx_mix_s16 with the voice bookkeeping this module owns. Audio thread only. */
void speech_render(Speech *s, int16_t *out, int n);

/* The voice handle of the last accepted request, 0 once it has ended or never played.
 * Read-only. */
int speech_voice(const Speech *s);

/* Bytes of decoded mono PCM held by this clip. */
size_t speech_bytes(const Speech *s);

#endif /* OPENUG2_SPEECH_H */
