/* Sound-only selection and shared wheel slip for distant opponents. */
#ifndef OPENUG2_RIVAL_DISTANT_H
#define OPENUG2_RIVAL_DISTANT_H
#include "rival_skid.h"
#include "resistance.h"
#include <limits.h>
#include <math.h>

typedef struct { unsigned wake_until; int active; } RivalDistant;
static inline int rival_distant_select(RivalDistant *s, unsigned tick, unsigned hz, int eligible,
                                       float forward, unsigned mask, int pair_contact, const float car[3],
                                       const float player[3], const float player2[3]) {
    if (!s) return 0;
    if (!tick) { *s=(RivalDistant){0}; return 0; }
    if (s->active && pair_contact) {
        unsigned wait = hz > UINT_MAX/2 ? UINT_MAX : hz*2;
        s->wake_until = wait > UINT_MAX-tick ? UINT_MAX : tick+wait;
    }
    s->active=0;
    if (!eligible || !hz || tick/hz<30 || !isfinite(forward) || forward<5 || !(mask&15) ||
        !car || (!player && !player2) || tick<s->wake_until) return 0;
    for (int i=0;i<3;i++) if (!isfinite(car[i])) return 0;
    const float *players[2]={player,player2};
    for (int p=0;p<2;p++) if (players[p]) {
        double d2=0;
        for (int i=0;i<3;i++) {
            if (!isfinite(players[p][i])) return 0;
            double d=(double)car[i]-players[p][i]; d2+=d*d;
        }
        if (d2<120.0*120.0) return 0;
    }
    return s->active=1;
}
static inline int rival_distant_slip(RivalSkidInput *out, float rate, const float velocity[3], const ResBasis *basis) {
    if (!out || !velocity || !basis || !isfinite(rate)) return 0;
    double along=res_dot(velocity,basis->forward), across=res_dot(velocity,basis->lateral);
    float spin=(float)((double)rate-along), side=(float)-across;
    if (!isfinite(along) || !isfinite(across) || !isfinite(spin) || !isfinite(side)) return 0;
    for (int i=0;i<4;i++) out->wheel[i]=(RivalWheelSlip){spin,side,0};
    return 1;
}
#endif
