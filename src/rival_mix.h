/* Opponent turbo and tyre mix routes from the installed map. */
#ifndef OPENUG2_RIVAL_MIX_H
#define OPENUG2_RIVAL_MIX_H
#include "mix_levels.h"
typedef struct { OpsMix distance; float gain[3]; } RivalMix;
static inline int rival_mix_parse(const unsigned char *data, size_t n, unsigned output, RivalMix *out) {
    if (!out) return 0;
    *out = (RivalMix){0};
    if (!data || (output != 1 && output != 3)) return 0;
    RivalMix mix = {0}; float engine, level;
    if (!ops_output_distance_parse(data,n,2,output,&mix.distance) ||
        !mix_output_db(data,n,1,0,&engine) || !mix_output_db(data,n,2,output,&level)) return 0;
    const unsigned turbo[3] = {0,1,2}, skid[3] = {3,5,4};
    const unsigned *destination = output == 1 ? turbo : skid;
    float relative = powf(10.f,(level-engine)/20.f);
    if (!isfinite(relative)) return 0;
    for (int i=0;i<3;i++) {
        float voice;
        if (!mix_destination_gain(data,n,2,output,destination[i],&voice)) return 0;
        mix.gain[i] = relative * voice;
        if (!isfinite(mix.gain[i])) return 0;
    }
    *out = mix; return 1;
}
#endif
