/* Select the banner language entry and its animation owner. */
#ifndef OPENUG2_HUD_OUTCOME_H
#define OPENUG2_HUD_OUTCOME_H
#include "hud.h"
#include "hud_race.h"
#include <string.h>
#include "race_rules.h"

/* The host override keeps its own text. Other notices precede a race result. */
static inline int hud_outcome_mode(const HudState *s) {
    if (!s || !s->racing) return 0;
    if (s->race_over_text && s->race_over_text[0]) return 1;
    if (!s->show_race_outcome || s->network_outrun || (s->notice && s->notice[0])) return 0;
    if (s->race_phase == HUD_RACE_FINISHED) return 2;
    if (s->race_phase == HUD_RACE_FAILED) return 3;
    return 0;
}
static inline const char *hud_outcome_key(const HudState *s) {
    int mode = hud_outcome_mode(s);
    if (mode == 3) {
        switch (s->race_failure) {
        case RR_FAIL_ENGINE: return "HUD_DNF_BLOWN_ENGINE";
        case RR_FAIL_CRASH: return "HUD_DNF_TOTALLED";
        case RR_FAIL_KNOCKOUT: return "HUD_DNF_KNOCKED_OUT";
        default: return s->engine_failed ? "HUD_DNF_BLOWN_ENGINE" : NULL;
        }
    }
    if (mode != 2) return NULL;
    if (s->position < 1 || s->cars < 1 || s->position > s->cars) return "FINISHED";
    if (s->cars == 1 && s->have_race_time && s->race_kind != N2_RACE_DRIFT) return NULL;   /* the time alone */
    if (s->position == s->cars && s->cars > 2) return "HUD_FINISH_LAST";
    static const char *const place[] = {
        "HUD_FINISH_WIN", "HUD_FINISH_SECOND", "HUD_FINISH_THIRD",
        "HUD_FINISH_FOURTH", "HUD_FINISH_FIFTH"
    };
    return s->position <= 5 ? place[s->position - 1] : "FINISHED";
}
/* Preserve a winner's separately formatted time line. A missing label keeps
 * the host's fallback text, including notices and an unavailable language. */
static inline void hud_outcome_apply(char *out,size_t capacity,const char *label) {
    if (!out || !capacity || !label || !label[0]) return;
    char *suffix = strchr(out, '\n');
    size_t tail = suffix ? strlen(suffix) : 0;
    size_t n = strlen(label);
    if (tail >= capacity || n >= capacity - tail) return;
    if (suffix) memmove(out+n,suffix,tail+1);
    else out[n]='\0';
    memcpy(out,label,n);
}

/* Use race ticks so pausing cannot consume a notification. A terminal lap
 * always gives the banner directly to the result, even during a prior notice. */
static inline int hud_ko_notice_visible(int running,int started,int now,int hz) {
    return running && started>=0 && now>=started && now-started<2*hz;
}
#endif
