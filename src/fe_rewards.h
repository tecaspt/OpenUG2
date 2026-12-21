/* Career progress gates for the crib rewards carousel. */
#ifndef OPENUG2_FE_REWARDS_H
#define OPENUG2_FE_REWARDS_H
#include "career.h"
#include "fe_entries.h"
#include "ugui/ugui_scene.h"

/* 0x51df00–0x51df31 selects SHOW/HIDE for the disabled presentation;
 * LOCK_MASTER's authored tracks are instantaneous (FrontB.lzc). */
static inline void fe_reward_sync_lock(UgScene *scene, int locked)
{
    int node = ug_scene_find_name(scene, 0xa2f11b13u);
    if (node >= 0)
        ug_scene_start_script(scene, node, locked ? 0x001ca7c0u : 0x0016a259u);
}

/* 0x510d50–0x510de6 counts earned covers; 0x5009e0–0x500a3e
 * counts all eight sponsor slots, independently of the current stage.
 * TODO(0x510d50–0x510de6): exact retail cover composition is unverified;
 * the saved earned masks are the best available host representation. */
static inline unsigned fe_reward_availability(const CareerState *s)
{
    unsigned mask = 0;
    if (!s) return 0;
    if (cr_mag_count(s)) mask |= 1u << FE_REWARD_MAGAZINES;
    if (cr_dvd_count(s)) mask |= 1u << FE_REWARD_DVD;
    for (int i = 0; i < CD_MAX_STAGES; i++)
        if (s->sponsor[i]) { mask |= 1u << FE_REWARD_SPONSORS; break; }
    return mask;
}
#endif
