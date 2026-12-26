/* fe_entries.c -- see fe_entries.h. */
#include "fe_entries.h"
#include <string.h>

#include "race.h"
#include "ugui/ugui_core.h"

typedef struct Proto { int id; const char *icon, *label_name, *label; } Proto;

static const Proto k_main[] = {
    { FE_MAIN_CAREER,     "MAIN_ICON_CAREER",        "UI_MAIN_CAREER",     "Career" },
    { FE_MAIN_QUICK_RACE, "MAIN_ICON_QUICK_RACE",    "UI_MAIN_QUICK_RACE", "Quick Race" },
    { FE_MAIN_SPLIT_SCREEN, "MAIN_ICON_SPLIT_SCREEN", "UI_MAIN_SPLIT_SCREEN", "2 Player Split-Screen" },
    { FE_MAIN_GO_ONLINE,  "MAIN_ICON_GO_ONLINE",     "UI_MAIN_ONLINE",     "Online" },
    { FE_MAIN_LAN,        "MAIN_ICON_LAN",           "UI_MAIN_ONLINE_LAN", "Online LAN" },
    { FE_MAIN_CUSTOMIZE,  "MAIN_ICON_CUSTOMIZE_CAR", "UI_MAIN_CUSTOMIZE",  "Customize" },
    { FE_MAIN_PROFILE,    "MAIN_ICON_PROFILE_MANAG", "UI_MAIN_PROFILE",    "Profile Manager" },
    { FE_MAIN_OPTIONS,    "MAIN_ICON_OPTIONS",       "UI_MAIN_OPTIONS",    "Options" },
};
/* GlobalB MODE_ICON art has no progress badges (retail r03-quickrace.png). */
static const Proto k_mode[] = {
    { FE_MODE_CIRCUIT,  "MODE_ICON_CIRCUIT",      "QR_CIRCUIT",      "Circuit" },
    { FE_MODE_SPRINT,   "MODE_ICON_SPRINT",       "QR_SPRINT",       "Sprint" },
    { FE_MODE_DRAG,     "MODE_ICON_DRAG",         "QR_DRAG",         "Drag" },
    { FE_MODE_DRIFT,    "MODE_ICON_DRIFT",        "QR_DRIFT",        "Drift" },
    { FE_MODE_STREET_X, "MODE_ICON_SHORT_TRACK",  "QR_STREET_CROSS", "Street X" },
    { FE_MODE_URL,      "MODE_ICON_U_RACING_LEAGUE", "QR_URL",          "URL Race" },
    { FE_MODE_FREE_RUN, "MODE_ICON_FREE_RUN",     "QR_FREE_RUN",     "Free Run" },
};

static const Proto k_career[] = {
    { FE_CAREER_RESUME, "CRIB_ICON_RESUME_CAREER", "RESUME_CAREER", "Resume Career" },
    { FE_CAREER_NEW,    "MAIN_ICON_NEW_CAREER",  "NEW_CAREER",    "Start New Career" },
};

static void fill(FeEntry *e, const Proto *p, int disabled) {
    e->id = p->id;
    e->icon_key = ug_hash_upper(p->icon);
    e->label_key = ug_hash_upper(p->label_name);
    e->icon_name = p->icon;
    e->label = p->label;
    e->disabled = disabled;
    e->inert = 0;
}

int fe_main_entries(FeEntry out[GC_MAX], unsigned enabled_mask) {
    int n = 0;
    if (!out) return 0;
    for (int i = 0; i < (int)(sizeof k_main / sizeof k_main[0]); i++) {
        int net = k_main[i].id == FE_MAIN_GO_ONLINE || k_main[i].id == FE_MAIN_LAN;
        if (k_main[i].id == FE_MAIN_SPLIT_SCREEN && !(enabled_mask >> FE_MAIN_SPLIT_SCREEN & 1u)) continue;
        fill(&out[n], &k_main[i], !net && !(enabled_mask >> k_main[i].id & 1u));
        out[n].inert = net && !(k_main[i].id == FE_MAIN_LAN && (enabled_mask >> FE_MAIN_LAN & 1u));
        if (k_main[i].id == FE_MAIN_PROFILE) out[n].label_key = 0xbcb18f38u;   /* 0x4aefd2 */
        n++;
    }
    return n;
}

int fe_career_entries(FeEntry out[GC_MAX], int has_save, int confirm_new) {
    if (!out) return 0;
    fill(&out[0], &k_career[0], !has_save);
    fill(&out[1], &k_career[1], 0);
    (void)confirm_new;   /* confirmation belongs to the modal dialog */
    return 2;
}

int fe_mode_entries(FeEntry out[GC_MAX]) {
    int n = (int)(sizeof k_mode / sizeof k_mode[0]);
    if (!out) return 0;
    for (int i = 0; i < n; i++) fill(&out[i], &k_mode[i], 0);
    return n;
}

int fe_lan_mode_entries(FeEntry out[GC_MAX]) {
    int n=fe_mode_entries(out);
    if(!n)return 0;
    /* 0x4b2f5e..0x4b2f6f, immediately after URL. Network-only entry. */
    out[n-1]=(FeEntry){.id=FE_MODE_OUTRUN,.icon_key=0x086c74cbu,
        .label_key=0x613d3106u,.icon_name="0x086c74cb",.label="Outrun"};
    return n;
}

int fe_mode_race_kind(int mode) {
    switch (mode) {
    case FE_MODE_CIRCUIT: return N2_RACE_CIRCUIT;
    case FE_MODE_SPRINT: return N2_RACE_SPRINT;
    case FE_MODE_DRAG: return N2_RACE_DRAG;
    case FE_MODE_DRIFT: return N2_RACE_DRIFT;
    case FE_MODE_STREET_X: return N2_RACE_STREETX;
    case FE_MODE_URL: return N2_RACE_URL;
    default: return -1;
    }
}

/* [RE 0x4af820] label key, icon key. Icon names recovered by hash; the Performance icon name is unknown. */
static const struct { int id; uint32_t label, icon; const char *icon_name, *text; } k_crib[] = {
    { FE_CRIB_EXPLORE,    0x194efa7au, 0xa230cd88u, "CRIB_ICON_RESUME_CAREER", "Return to Explore Mode" },
    { FE_CRIB_WORLD_MAP,  0x9c07ca52u, 0x22f2ceabu, "CRIB_ICON_WORLD_MAP",     "World Map" },
    { FE_CRIB_CAR_SELECT, 0x451879e2u, 0xa964095bu, "CRIB_ICON_CAR_SELECT",    "Car Select" },
    { FE_CRIB_PARTS,      0xabb24bbcu, 0x511f9d75u, "CRIB_ICON_CHANGE_PARTS",  "Change Parts" },
    { FE_CRIB_PERF,       0x8513f2c0u, 0x7a9b397au, "(0x7a9b397a)",            "Performance Tuning" },
    { FE_CRIB_REWARDS,    0xce62c0bfu, 0x49d2e3deu, "CRIB_ICON_REWARDS",       "View Rewards" },
    { FE_CRIB_SAVE,       0x03ec7395u, 0x8ada6fd4u, "CRIB_ICON_SAVE_LOAD",     "Save" },
    { FE_CRIB_MAIN_MENU,  0x046e7d84u, 0xfc39853fu, "CRIB_ICON_MAIN_MENU",     "Back to Main Menu" },
};

/* 0x4afbc0–0x4afcd1 inserts all three categories in this order and
 * sets their availability byte when the corresponding count is zero. The
 * label keys are resolved through the active language table by the menu. */
static const struct { int id; uint32_t label, icon; const char *icon_name, *text; } k_reward[] = {
    { FE_REWARD_MAGAZINES, 0xc7993f9au, 0xff293517u, "(0xff293517)", "View Magazines" },        /* handler 0x510d50 */
    { FE_REWARD_DVD,       0x7647b08cu, 0x597df2a7u, "(0x597df2a7)", "View DVD Covers" },       /* handler 0x4afb20 */
    { FE_REWARD_SPONSORS,  0xe0004602u, 0x0878ffdfu, "(0x0878ffdf)", "View Signed Sponsors" },  /* handler 0x4afb40 */
};
int fe_reward_entries(FeEntry out[GC_MAX], unsigned available) {
    if (!out) return 0;
    for (int i = 0; i < FE_REWARD_COUNT; i++) {
        FeEntry *e = &out[i]; memset(e, 0, sizeof *e);
        e->id = k_reward[i].id; e->label_key = k_reward[i].label; e->icon_key = k_reward[i].icon;
        e->icon_name = k_reward[i].icon_name; e->label = k_reward[i].text;
        /* 0x4afc04–0x4afcbd gates each category by its own count.
         * TODO(0x51df00–0x51df31): the complete disabled presentation is
         * unverified; the host uses the authored lock animation. */
        e->disabled = !(available & (1u << e->id));
    }
    return FE_REWARD_COUNT;
}

int fe_crib_entries(FeEntry out[GC_MAX]) {
    if (!out) return 0;
    for (int i = 0; i < FE_CRIB_COUNT; i++) {
        FeEntry *e = &out[i];
        e->id = k_crib[i].id; e->label_key = k_crib[i].label; e->icon_key = k_crib[i].icon;
        e->icon_name = k_crib[i].icon_name; e->label = k_crib[i].text; e->disabled = 0; e->inert = 0;
    }
    return FE_CRIB_COUNT;
}
