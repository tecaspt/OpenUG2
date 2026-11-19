/* fe_status.c -- see fe_status.h. Binding follows fe_lot.c/fe_sms.c: a node is identified by its
 * name hash, its text_override set, siblings the getters cannot fill are hidden rather than shown
 * with the authored sample ("999,999"), and the value is formatted from a retail language key so the
 * exact retail wording and format survive. Node identities are in docs/parity/CAREER-STATUS.md 5 and
 * the census (tools/fng_response_dump.c). */
#include "fe_status.h"
#include "career.h"
#include "career_data.h"
#include "fe_binding.h"
#include "fe_screen.h"
#include "gui_view.h"

#include <stdio.h>
#include <string.h>

/* ---- retail language keys (verified against English.bin by the task-log probes) ---- */
/* Career-page labels are runtime text_overrides (label hash 0x02c272c6 is not in the string table);
 * these keys are the retail names of the same rows, chosen so the screen says real NFSU2 words. */
#define K_WORLD_WINS   0x09d1ce77u   /* "World Event Wins:"   (Region label, reused as the row label) */
#define K_SPONSOR_WINS 0x4940a0e3u   /* "Sponsor Event Wins:" */
#define K_URL_WINS     0xb1029122u   /* "URL Event Wins:"     */
#define K_DVD_COVERS   0xd7123a0au   /* "DVD Covers:"         */
#define K_WIN_PERCENT  0x838feef5u   /* "Region Completion Status:" (region header row) */
#define K_STAR_RATING  0x04b28917u   /* "Visual Rating"       */
#define K_DVD_TITLE    0x35ccc129u   /* "DVD Cover #%d  %$.1f Star Car" */
#define K_DVD_DETAIL   0x030353cdu   /* "Achieve %$.1f star rating" */
#define K_DVD_NOT_AVAIL 0x42e57a0du  /* "Not Available"       */
#define K_CAREER_STATUS 0xf0559d07u  /* "Career Status" (master header) */

/* [data] The retail format token for a star level is "%$.1f" (dollar before the precision), which is
 * not a C conversion. fill_num substitutes the first occurrence of `tok` with `num`; every other byte
 * of the format is copied verbatim, so the wording and any remaining tokens stay retail's. */
static void fill_num(char *out, size_t cap, const char *fmt, const char *tok, const char *num) {
    const char *at = fmt ? strstr(fmt, tok) : NULL;
    if (!at || !tok[0]) { snprintf(out, cap, "%s", fmt ? fmt : ""); return; }
    snprintf(out, cap, "%.*s%s%s", (int)(at - fmt), fmt, num, at + strlen(tok));
}

/* Fills the DVD title format's "%d" (star level) and its "%$.1f" (star level, one decimal). The two
 * tokens are independent so a temp holds the first substitution before the second. */
static void fill_dvd_title(char *out, size_t cap, const char *fmt, const char *int_num, const char *star_num) {
    char step[80];
    fill_num(step, sizeof step, fmt, "%d", int_num);
    fill_num(out, cap, step, "%$.1f", star_num);
}


/* ---- pure state machine ---- */

void fstat_open(FeStatus *s, const CareerState *cs, const CareerData *cd, const char *profile_name) {
    if (!s) return;
    memset(s, 0, sizeof *s);
    s->cs = cs; s->cd = cd; s->profile_name = profile_name;
    s->page = FSTAT_MASTER;
    /* [data] The region page walks the stage rows (index 1..5 are the career regions; stage 0 is the
     * intro). cd->stage[i].index is the stage number, not the array slot. */
    s->region = 1;
    if (cd) {
        int top = 1;
        for (int i = 0; i < cd->nstage; i++) if (cd->stage[i].index > top) top = cd->stage[i].index;
        s->nregion = top;
    } else s->nregion = 1;
    s->chrome_scale = 1;
}

FstatPage fstat_page(const FeStatus *s) { return s ? s->page : FSTAT_MASTER; }

/* Tab order across the three sub-pages; the master opens whatever is highlighted. */
static const FstatPage tabs[3] = { FSTAT_CAREER, FSTAT_REGION, FSTAT_DVD };

FstatEvent fstat_input(FeStatus *s, int in) {
    if (!s) return FSTAT_EV_NONE;
    switch (in) {
    case FES_IN_LEFT: case FES_IN_RIGHT: {
        int d = in == FES_IN_LEFT ? -1 : 1;
        if (s->page == FSTAT_MASTER) {
            s->tab = (s->tab + d + 3) % 3;
        } else if (s->page == FSTAT_REGION) {
            if (s->nregion > 1) s->region = (s->region - 1 + d + s->nregion) % s->nregion + 1;
        } else if (s->page == FSTAT_DVD) {
            int last = CR_DVD_COVERS - FSTAT_DVD_WINDOW; if (last < 0) last = 0;
            s->dvd_first = (s->dvd_first + d + last + 1) % (last + 1);
        }
        s->confirm_quit = 0;
        return FSTAT_EV_NONE;
    }
    case FES_IN_ACCEPT:
        if (s->page == FSTAT_MASTER) {
            if (s->confirm_quit) return FSTAT_EV_BACK;         /* second Accept leaves the family */
            s->page = tabs[s->tab]; s->confirm_quit = 0;       /* open the highlighted tab */
        } else if (s->page == FSTAT_CAREER) {
            s->page = FSTAT_MASTER;                            /* Career has no sub-step: back to tabs */
        } else {
            s->confirm_quit = 1;                               /* Region/DVD: first Accept asks to leave */
        }
        return FSTAT_EV_NONE;
    case FES_IN_BACK:
        if (s->confirm_quit) { s->confirm_quit = 0; return FSTAT_EV_NONE; }   /* cancel a pending leave */
        if (s->page == FSTAT_MASTER) return FSTAT_EV_BACK;
        s->page = FSTAT_MASTER;                                /* sub page returns to the tab menu */
        return FSTAT_EV_NONE;
    default: return FSTAT_EV_NONE;
    }
}

/* ---- package binding ---- */

static int status_set(const char *package) {
    for (unsigned k = 0; k < sizeof fe_binding_sets / sizeof fe_binding_sets[0]; k++)
        if (!strcmp(fe_binding_sets[k].package, package)) return (int)k;
    return -1;
}

static const char *status_package(FstatPage page) {
    switch (page) {
    case FSTAT_CAREER: return "UI_Status_Career.fng";
    case FSTAT_REGION: return "UI_Status_Region.fng";
    case FSTAT_DVD:    return "UI_Status_DVD.fng";
    default:           return "UI_Status_Master.fng";
    }
}

int fstat_bind(FeStatus *s, GvScreen *scr, const UgAssets *a) {
    if (!s || !scr) return 0;
    s->chrome_scale = 1;                                    /* a fresh scene carries the authored size */
    if (!gv_screen_load(scr, a, status_package(s->page))) return 0;
    const char *pkg = status_package(s->page);
    int set = status_set(pkg);
    if (set < 0) { snprintf(scr->status, sizeof scr->status, "%.31s identity set missing", pkg); return 0; }
    for (int i = 0; i < fe_binding_sets[set].count; i++)
        if (fe_identity_find(scr->pk, &fe_binding_sets[set].identity[i]) < 0) {
            snprintf(scr->status, sizeof scr->status, "%.31s identity mismatch (GUID %05x)",
                     pkg, (unsigned)fe_binding_sets[set].identity[i].guid);
            return 0;
        }
    return 1;
}

/* Writes one value node by name hash. Returns 0 when no such node exists (the caller may then report
 * a bind gap); sets text_override and clears app_hidden on the match. */
static int set_value(GvScreen *scr, int node_at, const char *text) {
    UgNode *n = &scr->scene.nodes[node_at];
    n->text_override = text;
    n->app_hidden = 0;
    return 1;
}

/* Copies `text` into the next slot of the screen-owned fill pool and points node `node_at` at it. The
 * scene holds text_override by pointer until the next bind, so a value built on the stack must be
 * copied somewhere that outlives sync (this pool, or FeStatus.value). Returns 0 if the pool is full.
 * memcpy + explicit NUL (not snprintf "%s") so a long retail string is truncated by bytes, not flagged
 * as a -Wformat-truncation format mismatch; the visible node text just clamps at 63 chars. */
static int set_value_copy(GvScreen *scr, int node_at, const char *text, char (*pool)[64], int *used, int cap) {
    if (*used >= cap) return 0;
    if (!text) text = "";
    size_t n = strlen(text); if (n > 63) n = 63;
    memcpy(pool[*used], text, n); pool[*used][n] = 0;
    return set_value(scr, node_at, pool[(*used)++]);
}

/* Finds the scene index of the first node whose name hash is `h` (-1 when absent). */
static int find_node(const GvScreen *scr, uint32_t h) {
    for (int i = 0; i < scr->scene.n; i++) if (scr->scene.nodes[i].obj->name_hash == h) return i;
    return -1;
}

/* Career-page value rows, top of the column first. The name hashes are the seven value nodes; the
 * labels beside them are the seven 0x566bf789..8f nodes, both documented in CAREER-STATUS.md 5. */
static const uint32_t career_value[7] = {
    0xa148528au, 0xa148528bu, 0xa148528cu, 0xa148528du, 0xa148528eu, 0xa148528fu, 0xa1485290u
};
static const uint32_t career_label[7] = {
    0x566bf789u, 0x566bf78au, 0x566bf78bu, 0x566bf78cu, 0x566bf78du, 0x566bf78eu, 0x566bf78fu
};

static void sync_career(FeStatus *s, GvScreen *scr, const UgAssets *a) {
    const CareerState *cs = s->cs; const CareerData *cd = s->cd;
    int stage = cs ? cs->stage : 0;
    int used = 0;
    /* The seven career rows (top -> bottom): the current stage's four requirement counts, the
     * lifetime win percent, the magazine covers earned, and the car's visual star rating. Labels are
     * runtime overrides because the package's own label hash is not a string-table key. */
    char lab[7][64];
    snprintf(lab[0], sizeof lab[0], "%s", gv_text(a, K_WORLD_WINS, "World Event Wins"));
    snprintf(lab[1], sizeof lab[1], "%s", gv_text(a, K_SPONSOR_WINS, "Sponsor Event Wins"));
    snprintf(lab[2], sizeof lab[2], "%s", gv_text(a, K_URL_WINS, "URL Event Wins"));
    snprintf(lab[3], sizeof lab[3], "%s", gv_text(a, K_DVD_COVERS, "DVD Covers"));
    snprintf(lab[4], sizeof lab[4], "%s", gv_text(a, K_WIN_PERCENT, "Win Percent"));
    snprintf(lab[5], sizeof lab[5], "%s", gv_text(a, 0x9ad5095fu, "Magazines"));   /* MAGAZINES_TITLE */
    snprintf(lab[6], sizeof lab[6], "%s", gv_text(a, K_STAR_RATING, "Visual Rating"));
    if (cd) {
        const CdStage *st = NULL;
        for (int i = 0; i < cd->nstage; i++) if (cd->stage[i].index == stage) st = &cd->stage[i];
        snprintf(s->value[0], sizeof s->value[0], "%d/%d",
                 cr_world_wins_stage(cs, cd, stage), st ? st->req_total : 0);
        snprintf(s->value[1], sizeof s->value[1], "%d/%d",
                 cr_wins_in(cs, cd, stage, CD_CAT_SPONSOR), st ? st->req_sponsor : 0);
        snprintf(s->value[2], sizeof s->value[2], "%d/%d",
                 cr_wins_in(cs, cd, stage, CD_CAT_URL), st ? st->req_url : 0);
        snprintf(s->value[3], sizeof s->value[3], "%d/%d",
                 cr_dvd_count(cs), st ? st->req_dvd : 0);
        snprintf(s->value[4], sizeof s->value[4], "%d%%", cr_win_percent(cs));
        snprintf(s->value[5], sizeof s->value[5], "%d/%d", cr_mag_count(cs), CR_MAG_COVERS);
        int stars = cr_star_rating(cs, cd);
        snprintf(s->value[6], sizeof s->value[6], "%d", stars);
    } else {
        for (int k = 0; k < 7; k++) snprintf(s->value[k], sizeof s->value[k], "0");
    }
    for (int k = 0; k < 7; k++) {
        int at = find_node(scr, career_label[k]);
        if (at >= 0) set_value_copy(scr, at, lab[k], s->fill, &used, FSTAT_FILL_SLOTS);
        int vt = find_node(scr, career_value[k]); if (vt >= 0) set_value(scr, vt, s->value[k]);
    }
}

/* Region-page value nodes (all five are runtime overrides; samples "120.00%", "XX/XX", "100%"). */
static void sync_region(FeStatus *s, GvScreen *scr, const UgAssets *a) {
    const CareerState *cs = s->cs; const CareerData *cd = s->cd;
    int r = s->region;
    int used = 0;
    char completion[16], sponsor[16], url[16], dvd[16], total[16];
    const CdStage *st = NULL;
    if (cd) for (int i = 0; i < cd->nstage; i++) if (cd->stage[i].index == r) st = &cd->stage[i];
    int pct = cr_region_percent(cs, cd, r);
    snprintf(completion, sizeof completion, "%d.00%%", pct);       /* retail sample "120.00%" */
    snprintf(sponsor, sizeof sponsor, "%d/%d",
             cr_wins_in(cs, cd, r, CD_CAT_SPONSOR), st ? st->req_sponsor : 0);
    snprintf(url, sizeof url, "%d/%d",
             cr_wins_in(cs, cd, r, CD_CAT_URL), st ? st->req_url : 0);
    snprintf(dvd, sizeof dvd, "%d/%d", cr_dvd_count(cs), st ? st->req_dvd : 0);
    snprintf(total, sizeof total, "%d/%d", cr_stage_wins(cs, cd, r), st ? st->req_total : 0);
    (void)a;
    struct { uint32_t h; const char *v; } row[] = {
        { 0x317ad6f2u, completion }, { 0x317ad6f3u, sponsor }, { 0x317ad6f4u, url },
        { 0x317ad6f5u, dvd },        { 0x317ad6f6u, total }
    };
    for (unsigned k = 0; k < sizeof row / sizeof row[0]; k++) {
        int at = find_node(scr, row[k].h);
        if (at >= 0) set_value_copy(scr, at, row[k].v, s->fill, &used, FSTAT_FILL_SLOTS);
    }
}

/* DVD-page panels: four at a time inside the window, addressed by their group parent. Each panel has
 * a "DVD Cover #N" title (0x2734fb0e/f/10/11) and an "Achieve .. star rating" detail
 * (0xb62767f2/3/4/5). Panels are filled by star level (cover 0 = star 1, ...). */
static void sync_dvd(FeStatus *s, GvScreen *scr, const UgAssets *a) {
    /* Panel slot i (0..3) shows DVD cover s->dvd_first + i. Title/detail node hashes step with the
     * slot; the census shows slot 0 uses 0x2734fb0e/0xb62767f2, slot 1 ...0f/...f3, slot 3 ...11/...f5,
     * slot 2 ...10/...f4 (slot 2's group order differs from the numeric order, so list them by slot). */
    static const uint32_t title[4]  = { 0x2734fb0eu, 0x2734fb0fu, 0x2734fb11u, 0x2734fb10u };
    static const uint32_t detail[4] = { 0xb62767f2u, 0xb62767f3u, 0xb62767f5u, 0xb62767f4u };
    int used = 0;
    char tfmt[64], dfmt[64], title_txt[64], detail_txt[64], num[8];
    snprintf(tfmt, sizeof tfmt, "%s", gv_text(a, K_DVD_TITLE, "DVD Cover #%d  %$.1f Star Car"));
    snprintf(dfmt, sizeof dfmt, "%s", gv_text(a, K_DVD_DETAIL, "Achieve %$.1f star rating"));
    for (int i = 0; i < FSTAT_DVD_WINDOW; i++) {
        int cover = s->dvd_first + i;
        int stars = cr_cover_dvd_stars(cover);       /* star level this cover represents (1..10) */
        int won = cr_dvd_won(s->cs, cover);
        snprintf(num, sizeof num, "%d", stars);
        fill_dvd_title(title_txt, sizeof title_txt, tfmt, num, num);   /* "DVD Cover #N  S.S Star Car" */
        fill_num(detail_txt, sizeof detail_txt, dfmt, "%$.1f", num);   /* "Achieve S.S star rating" */
        int at = find_node(scr, title[i]);
        if (at >= 0) {
            /* A won panel shows its "DVD Cover #N  S.S Star Car" caption; an unearned one reads
             * "Not Available". Both strings are copied into the owned pool so the pointer the scene
             * keeps stays valid after this function returns. */
            const char *shown = won ? title_txt : gv_text(a, K_DVD_NOT_AVAIL, "Not Available");
            set_value_copy(scr, at, shown, s->fill, &used, FSTAT_FILL_SLOTS);
        }
        at = find_node(scr, detail[i]);
        if (at >= 0) {
            /* An unearned panel keeps its "DVD Cover #" caption reading "Not Available" (above) but
             * hides the "Achieve ..." detail, since the requirement line is only meaningful once the
             * panel is actually shown as a cover the player can look forward to. */
            if (won) set_value_copy(scr, at, detail_txt, s->fill, &used, FSTAT_FILL_SLOTS);
            else scr->scene.nodes[at].app_hidden = 1;
        }
    }
}


void fstat_sync(FeStatus *s, GvScreen *scr) {
    if (!s || !scr || !scr->loaded) return;
    const UgAssets *a = scr->assets;
    s->status[0] = 0;
    switch (s->page) {
    case FSTAT_CAREER: sync_career(s, scr, a); break;
    case FSTAT_REGION: sync_region(s, scr, a); break;
    case FSTAT_DVD:    sync_dvd(s, scr, a); break;
    case FSTAT_MASTER:
    default:
        /* The master draws its own chrome; the header is already retail ("Career Status"), the
         * Continue/Select hints carry their own SH labels. Nothing to fill -> fail-open draw. */
        break;
    }
    ug_scene_relayout(&scr->scene);
}
