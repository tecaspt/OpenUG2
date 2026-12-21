#ifndef FE_COVER_GATE_H
#define FE_COVER_GATE_H
/* The reward and showcase screens use different capture counters.
 * If the user leaves early, keep the host screen until capture or a short
 * frame-count fallback when no drawable frame arrives. */
typedef struct { int active, frames, closing, wait, required; } FeCoverGate;
static inline void fe_cover_gate_arm(FeCoverGate *g, int showcase) {
    *g=(FeCoverGate){.active=1, .required=showcase ? 5 : 3};
}
static inline int fe_cover_gate_close(FeCoverGate *g, int drawable) {
    if (!g->active || !drawable) return 1;
    g->closing=1; g->wait=0; return 0;
}
static inline int fe_cover_gate_poll(FeCoverGate *g) {
    if (!g->closing) return 0;
    if (!g->active || ++g->wait > g->required) { g->active=0; g->closing=0; return 1; }
    return 0;
}
static inline int fe_cover_gate_draw(FeCoverGate *g, int drawable) {
    if (!g->active || !drawable || ++g->frames < g->required) return 0;
    g->active=0; return 1;
}
#endif
