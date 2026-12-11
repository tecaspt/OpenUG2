/* MicroTalk packet geometry and stateful mono decoder. */
#ifndef MTALK_H
#define MTALK_H

#include <stddef.h>
#include <stdint.h>

#define MTALK_UNIT      4            /* body length is always a whole number of these */
#define MTALK_SCDL_HDR  8            /* LE sample count + LE mono channel offset (0 here), before the body */
#define MTALK_HIST_BINS 256          /* one bin per possible word-header byte */

/* Splits one SCDl payload. On success returns 1 and sets *frames to word0, *body and *body_len to
 * the frame bytes (payload + MTALK_SCDL_HDR). Returns 0 if the payload is too short, if the body is
 * not a whole number of MTALK_UNIT words, or if the second word is not 0. */
int mtalk_scdl(const unsigned char *payload, size_t payload_len,
               uint32_t *frames, const unsigned char **body, size_t *body_len);

/* Fills hist[256] (zeroed by the call) with a count of each first byte of every MTALK_UNIT word in
 * the run, and *units with the number of words. Either output may be NULL. */
void mtalk_unit_hist(const unsigned char *body, size_t body_len, unsigned int *hist,
                     unsigned long *units);

typedef struct MtalkDecoder {
    float gain[64], rc[12], history[12], excitation[756];
    int initialized, reduced, threshold;
} MtalkDecoder;

void mtalk_init(MtalkDecoder *decoder);
/* Revision 3 frame stream, after the packet channel offset and start flag.
 * Each packet begins on a byte boundary; predictor state persists across packets.
 * Returns 1 on success, 0 on truncated or invalid input. */
int mtalk_decode(MtalkDecoder *decoder, const unsigned char *body, size_t length,
                 int16_t *out, size_t samples);

#endif /* MTALK_H */
