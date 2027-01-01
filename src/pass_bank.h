/* One-shot selectors for the installed stitched passing sounds. */
#ifndef OPENUG2_PASS_BANK_H
#define OPENUG2_PASS_BANK_H
#include "sfx_selector.h"

enum { PASS_SAMPLES=16 };
typedef struct { int sample[PASS_SAMPLES]; float sample_gain[PASS_SAMPLES]; } PassBank;
static inline int pass_bank_parse(const SfxBank *bank,PassBank *out) {
    if (!out) return 0;
    const unsigned char *rows=sfx_selector_rows(bank,1,PASS_SAMPLES);
    if (!rows) return 0;
    PassBank result={0};
    for (int i=0;i<PASS_SAMPLES;i++) {
        if (!sfx_selector_sample(bank,rows+12*i,&result.sample[i],&result.sample_gain[i])) return 0;
        if (bank->samples[result.sample[i]].loop_tags) return 0;
    }
    *out=result;
    return 1;
}
#endif
