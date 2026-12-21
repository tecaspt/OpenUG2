#ifndef TUNE_CURVE_FIT_H
#define TUNE_CURVE_FIT_H
#include <stdint.h>

/* UNVERIFIED: capture-derived first-column response, extended to other columns
 * by translating its peak and preserving the total. Byte scaling and extension
 * are assumptions; see CRIB-DYNO.md. Units in the fit are lb-ft. */
static inline void tune_curve_ecu_fit(const float base[9], const uint8_t ecu[9], float out[9]) {
    static const float d[9] = {22.009876f, 5.399106f, 5.383765f, -5.560699f,
        -5.660351f, -5.357796f, -5.254550f, -5.653038f, -5.255870f};
    float tmp[9];
    for (int i=0;i<9;i++) tmp[i]=base[i];
    for (int k=0;k<9;k++) {
        float scale=((int)ecu[k]-100)/100.0f/737.5621199607849f;
        for (int i=0;i<9;i++) tmp[(i+k)%9]+=d[i]*scale;
    }
    for (int i=0;i<9;i++) out[i]=tmp[i];
}

#endif
