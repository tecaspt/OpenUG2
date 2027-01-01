/* Generic traffic horn recordings from an installed environment bank. */
#ifndef OPENUG2_HORN_BANK_H
#define OPENUG2_HORN_BANK_H
#include "sfx_selector.h"

typedef struct { int sample[3]; float sample_gain[3]; } HornBank;
static inline int horn_bank_parse(const SfxBank *bank,HornBank *out) {
    if (!out) return 0;
    const unsigned char *rows=sfx_selector_rows(bank,2,10);
    if (!rows) return 0;
    HornBank result={0};
    for (int i=0;i<3;i++) {
        if (!sfx_selector_sample(bank,rows+12*(i+5),&result.sample[i],&result.sample_gain[i])) return 0;
        const SfxSample *s=&bank->samples[result.sample[i]];
        if (s->loop_tags!=3 || s->loop_start!=0 || s->loop_end!=s->frames-1) return 0;
    }
    *out=result;
    return 1;
}
#endif
