#include "fe_trace.h"
#include "controls_store.h"
/* fe_menu.c -- see fe_menu.h. Structure follows pause_menu.c (assets, UgGL, canvas, GvScreen +
 * GvCarousel, pointer events) and pause_screen.c (exit timing: the choice fires after the exit). */
#include "fe_menu.h"
#include "fe_dyno_math.h"
#include "fe_dyno_nos.h"
#include "fe_dyno_nos_view.h"
#include "fe_dyno_graph.h"
#include "fe_dyno_scalar.h"
#include "fe_dyno_gear.h"
#include "fe_cover_art.h"
#include "fe_dyno_style.h"
#include "fe_cover_clock.h"
#include "fe_cover_store.h"
#include "fe_cover_tex.h"
#include "fe_crib_save_view.h"


#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <limits.h>
#include <math.h>

#include "fe_entries.h"
#include "fe_rewards.h"
#include "fe_screen.h"
#include "fe_backdrop.h"
#include "fe_garage.h"
#include "fe_trax.h"
#include "fe_lan.h"
#include "race.h"
#include "fe_credits.h"
#include "game_catalog.h"
#include "gui_timing.h"
#include "gui_view.h"
#include "pause_menu_layout.h"      /* window <-> 640x480 virtual transform */
#include "rhi.h"
#include "ugui/ugui_assets.h"
#include "ugui/ugui_core.h"
#include "ugui/ugui_gl.h"
#include "ugui/ugui_scene.h"
#include "ugui/ugui_ui.h"

enum { FEM_IN_CUSTOMIZE = 7, FEM_IN_QUIT, FEM_IN_DELETE };
#define SMS_CONTINUE_X (-217.0f)
#define SMS_BACK_X 220.0f
#define SMS_PILL_Y 203.0f

#define FE_EXIT_TIMEOUT_MS 700.0f     /* safety: a package whose exit script never reports completion */
#define FE_M1_MAIN_ENABLED ((1u << FE_MAIN_CUSTOMIZE)|(1u << FE_MAIN_QUICK_RACE)|(1u << FE_MAIN_OPTIONS)|(1u << FE_MAIN_PROFILE))   /* Options joins in M2 */

typedef struct FeHook { const char *name; } FeHook;
static const FeHook k_hooks[] = {
 [FEM_SCR_QR_TRACK]={"UI_QRTrackSelect.fng"},
 [FEM_SCR_QR_OPTIONS]={"UI_QRModeOptions.fng"},
 [FEM_SCR_QR_CAR]={"UI_QRCarSelect.fng"}
};

struct FeMenu {
    uint8_t *session_garage;
    size_t session_garage_len;
    const struct LapRecords_ *records;   /* the host's */
    char dataroot[512];
    const struct GameCatalog *cat;
    int allow_quit;
    unsigned main_enabled;   /* FE_MAIN_* bits; Career joins when the host says career data loaded (M6) */
    int career_save;         /* the current profile has a saved career: Career continues it */
    UgAssets assets;
    UgSkin skin;
    UgGL *gl;
    UgCanvas canvas;
    UgCtx ui;
    int assets_open, compatible;
    float ui_ms;
    FemScreen screen;
    int open;
    CrAwardPage award_page;
    int award_showcase;
    CrUniqueChoice award_choices[CR_UNIQUE_CHOICES];
    int award_choice, award_count, award_photo, award_photo_slot;
    FeCoverArtSelection award_art;
    int award_rng_ready, award_back_drawn, award_photo_has_back;
    uint32_t award_rng;
    char cover_root[1024], cover_profile[64];
    char award_title[96], award_cash[32];
    int showroom_drawn;
    int splash_faded;   /* title: the prompt fade-in script has been started */
    GvScreen scr;
    GvScreen cover_back;
    GvScreen gauges;
    int gauges_tried, gauge_imperial;
    float gauge_limiter, gauge_redline;
    GvScreen help;               /* Shared UI_PC_Help_Bar.fng */
    int help_tried, accept_pressed, boot_fade;
    GvScreen rating; int rating_tried; float rating_ms;       /* the shops' visual rating bar */
    char rating_text[16], shop_cash[32];
    GvScreen help_sms; int help_sms_tried;     /* the same bar over the in-game resources */
    float mouse_x, mouse_y;      /* pointer of a real mouse; far outside when there is none */
    int bar_n, bar_down; unsigned bar_bit[6]; float bar_x[6], bar_y[6];   /* pills of the last draw */
    int boot_prompt;             /* boot Save/Load dialog: 1 = pending/open (holds boot_fade), set once per run */
    int boot_want_create;        /* Yes answered on the title: the Create flow starts once Main is up */
    int boot_prompt_done;
    int boot_create_return;      /* the Create flow came from the boot dialog: commit returns to Main */
    GvCarousel car_v;
    FeCarouselScreen fes;
    int has_carousel;            /* the current screen is a carousel */
    int visual;                  /* the current screen was built and can be drawn */
    int load_art_hidden;         /* LOADING: the authored PC_load quad was found and hidden (task CC2) */
    int exit_sent;               /* the authored exit script was started */
    float exit_wait_ms;
    int back_pressed, quit_pressed;
    int locked;                  /* a request was issued: input is ignored until the host reacts */
    unsigned icon_warned;
    int career_focus;
    unsigned reward_available;
    int crib_focus, reward_focus;   /* M6 career start screen */
    struct { FeDynoNos nos; FeDynoScalar scalar[25]; FeDynoGraph graph[5][2]; FeDynoGear gear[5]; uint8_t records[5][41]; float slider[5][41]; uint32_t available; int page, selected, slot, category, row, first;
             int (*save)(void *, const uint8_t *); int (*curve_source)(void *, const uint8_t *, float *);
             void *user; GuiCarousel carousel; int bound, nos_graph_bound; char nos_title[96];
             float base[9], curve[9], rpm_min, rpm_max, elapsed; FeDynoPoint points[32], previous[32]; size_t npoints, nprevious;
             struct { unsigned held, fresh, repeated, ticks; } repeat[4]; } dyno;
    int main_focus, mode_focus;  /* last focused entry ids, restored when a screen is re-entered */
    char cur_car[32], cur_track[16];
    FeChoice choice;
    CareerState track_state;
    const CareerState *track_live;
    const char *track_live_profile;
    FeGarage *garage;
    int (*career_parts_save)(void *,const char *,const GarageRequest *);
    void *career_save_user;
    int qr_customize_pending, qr_garage;
    FeLan lan; LanGame lan_wanted; int lan_step;   /* network pages; lan_step: 1 = creating, 2 = joining lan_wanted, 3 = editing the room event */
    int split, split_car, split_setup;      /* two players: chosen on Main; player one's car while player two chooses */
    const CareerState *visual_state;
    const CareerData *visual_data;
    FegVisualBuyFn visual_buy;
    void *visual_user;
    int visual_return_paint, vinyl_from_paint, garage_asked;
    int career_garage;           /* M6: Garage opened from career roam; leaving it requests FEM_REQ_CAREER_ROAM */
    FeWorldMap world_map;
    int map_pressed;
    UgAssets sms_assets; UgSkin sms_skin; UgGL *sms_gl; int sms_assets_open;
    FeSms sms;
    const CareerData *sms_cd;
    int (*sms_read)(void *,uint32_t); int (*sms_delete)(void *,uint32_t); void *sms_user;
    uint32_t sms_last_opened;
    char sms_body[2048], sms_subject[192], sms_sender[128];
    char sms_from_line[160], sms_subject_line[224];
    int sms_scroll, sms_lines;   /* first body line shown, and how many the opened body wraps to */
    FeLot lot;                   /* M6 Car Lot state (fe_lot.h) */
    FeSponsor sponsor;
    FePaint paint;
    FeVinyl vinyl;               /* career graphics-shop vinyl layers (fe_vinyl.h) */
    FePerf perf;                 /* career Performance Shop state (fe_perf.h) */
    FeStatus status_scr;         /* Task AS: career Status family state (fe_status.h) */
    FeMagazine magazine;         /* Task AS: career magazine covers state (fe_magazine.h) */
    const CareerData *stat_cd;   /* borrowed: same lifetime as the m->status_scr/magazine owner */
    const CareerState *stat_cs;
    char stat_name[64];
    int pending_input, pressed;
    int car_setup, car_reload;
    int loading_event;
    OptionsMenu options;
    const OmHostRow *resolution;
    const int *camera_option;
    GvList opt_list;
    GvDialog opt_dialog;
    FeTrax trax; FeCredits credits; const ChyronSong *songs; int song_wanted;
    FemControls controls; GvControls ctl_v; uint32_t ctl_dialog;
    OmScreen opt_shown;
    StGraphics graphics;
    StGfxCaps caps;
    StRegStore store;
    int store_open;
    char config_path[1024]; /* empty: platform default store */
    FeProfile *profile;
    unsigned apply_flags;
    int editing,profile_action,key_focus,key_nodes[96],nkeys,caps_lock,delete_confirm;
    GvDialog lot_purchase;
    GuiDialog map_confirm; GvDialog map_confirm_v; FeMapDestination map_pending;
    int map_guidance;
    GuiDialog prof_create; GvDialog prof_create_v;
    int name_keyboard_page;      /* [assumed] last active device chooses the name-entry UI */
    int name_tap;                /* the tap that switched to the keyboard page is still down: it types nothing */
    GuiDialog prof_del; GvDialog prof_del_v;   /* retail three-button delete question (Task AT) */
    FeCribSave crib_save; FeCribSaveView crib_save_v; int crib_save_open;
    int (*prof_del_run)(FeMenu *,const char *); /* host hook: 0 = deleted; the menu locks until fem_profile_delete_result */
    int prof_del_wait;
    int save_ask;                /* the same modal sheet asks whether to save (options hub, 0x4b6010) */
    uint8_t options_entry[ST_PAYLOAD_SIZE]; int options_entry_mode, options_entry_valid;   /* the profile when the hub was entered (0x4aece0) */
    GdResult prof_del_answer;    /* last answer the delete question gave (GD_RES_NONE until one is) */
    int prof_del_click;   /* the sheet answered this left-click on its press; its release completes the gesture */
    char delete_message[256];
    char edit_name[LAN_CHAT],profile_title[192];
    int lan_text, lan_text_step; FemScreen lan_text_return;
    char lan_mask[LAN_CHAT], lan_notice_text[256];
    unsigned char lan_pin[32]; char lan_pin_text[256];
    char status[256];
    char res_status[256];        /* why the resources are unavailable (set at creation) */
};

static int dyno_imperial(const FeMenu *m) {
    return m->profile && m->profile->valid ?
        m->profile->value.gameplay.speedo_units == 0 : m->gauge_imperial;
}

static const char *screen_name(FemScreen s) {
    switch (s) {
    case FEM_SCR_SPONSOR: return "SPONSOR";
    case FEM_SCR_SMS: return "SMS";
    case FEM_SCR_WORLD_MAP: return "WORLD_MAP";
    case FEM_SCR_CRIB: return "CRIB";
    case FEM_SCR_CRIB_REWARDS: return "CRIB_REWARDS";
    case FEM_SCR_DYNO: return "DYNO";
    case FEM_SCR_CAREER_STATUS: return "CAREER_STATUS";
    case FEM_SCR_MAGAZINE: return "MAGAZINE";
    case FEM_SCR_AWARD: return "AWARD";
    case FEM_SCR_MAIN: return "MAIN";
    case FEM_SCR_QR_MODE: return "QR_MODE";
    case FEM_SCR_QR_TRACK: return "QR_TRACK";
    case FEM_SCR_QR_OPTIONS: return "QR_OPTIONS";
    case FEM_SCR_LAN: return "LAN";
    case FEM_SCR_LAN_ROOM: return "LAN_ROOM";
    case FEM_SCR_QR_CAR: return "QR_CAR";
    case FEM_SCR_OPTIONS:return "OPTIONS";
    case FEM_SCR_PROFILE:return "PROFILE";
    case FEM_SCR_CAREER: return "CAREER";
    case FEM_SCR_GARAGE:return "GARAGE";
    case FEM_SCR_CAREER_LOT: return "CAREER_LOT";
    case FEM_SCR_CAREER_PAINT: return "CAREER_PAINT";
    case FEM_SCR_CAREER_PERF: return "CAREER_PERF";
    case FEM_SCR_CAREER_VINYL: return "CAREER_VINYL";
    case FEM_SCR_LOADING: return "LOADING";
    case FEM_SCR_TITLE: return "TITLE";
    default: return "NONE";
    }
}
static const char *package_of(FemScreen s) {
    switch (s) {
    case FEM_SCR_SPONSOR:return "UI_SponsorPopup.fng";
    case FEM_SCR_SMS:return "UI_SMS_Mailbox.fng";
    case FEM_SCR_WORLD_MAP:return "UI_CareerWorldMap.fng";
    case FEM_SCR_CRIB_REWARDS: return "UI_CribRewardOptionsMain.fng";   /* [RE] pushed from the crib at 0x495c9e */
    case FEM_SCR_DYNO: return "UI_PerformanceDyno_MAIN.fng";
    case FEM_SCR_CRIB: return "UI_CareerCrib.fng";   /* [RE] factory 0x4ed780 registered at 0x7f7f38 */
    case FEM_SCR_CAREER_STATUS:return "UI_Status_Master.fng";
    case FEM_SCR_MAGAZINE:return "UI_MagazineSelect.fng";
    case FEM_SCR_AWARD:return "UI_MagazineReward.fng";
    case FEM_SCR_GARAGE:return "UI_ChooseCustomizeCategory.fng";
    case FEM_SCR_CAREER_LOT: return "UI_CareerCarLot.fng";
    case FEM_SCR_CAREER_PAINT: return "UI_ChoosePaintCategory.fng";
    case FEM_SCR_CAREER_PERF: return "UI_ChoosePerformanceCategory.fng";   /* the current page: fpr_package */
    case FEM_SCR_CAREER_VINYL: return "UI_ChooseVinylLayer.fng";
    case FEM_SCR_OPTIONS:return "UI_OptionsMain.fng";
    case FEM_SCR_PROFILE:return "UI_ProfileManager.fng";
    case FEM_SCR_MAIN: return "UI_Main.fng";
    case FEM_SCR_QR_MODE: return "UI_QRModeSelect.fng";
    case FEM_SCR_CAREER: return "UI_StartCareer.fng";   /* [data] same carousel layout as UI_QRModeSelect */
    case FEM_SCR_LOADING: return "PC_Loading.fng";
    case FEM_SCR_LAN: return "PC_OL_Lobby.fng";
    case FEM_SCR_LAN_ROOM: return "PC_OL_GameRoom.fng";
    default: return s>=FEM_SCR_QR_TRACK && s<=FEM_SCR_QR_CAR ? k_hooks[s].name : NULL;
    }
}

/* ---- views ------------------------------------------------------------------------------------ */

static void drop_view(FeMenu *m) {
    if (m->crib_save_open) {
        fcsv_close(&m->crib_save_v);
        m->crib_save_open = 0;
        m->crib_save.page = FCS_CLOSED;
    }
    gv_dialog_close(&m->prof_create_v);
    gv_dialog_close(&m->opt_dialog);
    fcr_close(&m->credits);
    m->trax.scr=NULL;
    gv_dialog_close(&m->lot_purchase);
    gv_dialog_close(&m->map_confirm_v);
    memset(&m->map_confirm, 0, sizeof m->map_confirm);
    gv_dialog_close(&m->prof_del_v);
    if (m->scr.loaded) gv_screen_free(&m->scr);
    if (m->cover_back.loaded) gv_screen_free(&m->cover_back);
    m->visual = 0;
    m->load_art_hidden = 0;
    m->back_pressed = m->quit_pressed = m->accept_pressed = 0;
    m->map_pressed = -1;
    m->has_carousel = 0;
    m->boot_fade = 0;
    m->exit_sent = 0;
    m->exit_wait_ms = 0;
}

static void set_status(FeMenu *m, const char *fmt, const char *a) {
    snprintf(m->status, sizeof m->status, fmt, a);
}

/* Marks nodes hidden by their name-hash key. Returns how many were found. The caller relayouts. */
static int fem_hide_nodes(GvScreen *s, const uint32_t *keys, int n) {
    int hit = 0;
    for (int i = 0; i < n; i++) {
        int j = ug_scene_find_name(&s->scene, keys[i]);
        if (j >= 0) s->scene.nodes[j].app_hidden = 1, hit++;
    }
    return hit;
}

/* Width of the package's ScrollBar_Backing (the rail), or `dflt` when absent. */
static float rail_width(const GvScreen *s, float dflt) {
    int i = ug_scene_find_name(&s->scene, ug_hash_upper("ScrollBar_Backing"));
    return i >= 0 ? s->scene.nodes[i].obj->size[0] : dflt;
}

static void profile_entries(FeMenu *m,FeEntry out[GC_MAX],int *count) {
    /* Captions and icons of 0x4c58b0 / 0x4c5a40. Rename is our own addition and comes last. */
    static const struct { int id; uint32_t icon,key; const char *label; } row[]={
        {0,0x56026748,0x55423473,"Create"}, {2,0x2287e063,0x0018ecff,"Load"},
        {3,0xb9929709,0x56b00632,"Delete"}, {1,0x6b303856,0,"Rename Profile"}};
    for(int i=0;i<4;i++)out[i]=(FeEntry){row[i].id,row[i].icon,row[i].key,"MAIN_ICON_PROFILE_MANAGER",row[i].label,0,0};
    (void)m;*count=4;
}
static int build_options(FeMenu *m) {
    const char *pkg=om_package_name(OM_CTX_FRONTEND,om_screen(&m->options));
    if(!pkg || !gv_screen_load(&m->scr,&m->assets,pkg))return 0;
    m->opt_shown=om_screen(&m->options);
    if(m->opt_shown==OM_SCREEN_HUB) {
        m->has_carousel=0;
        return gv_carousel_bind(&m->car_v,&m->scr,&m->options.hub);
    }
    if(m->opt_shown==OM_SCREEN_CONTROLS) {
        m->ctl_dialog=(uint32_t)m->options.dialog_serial;
        return gv_controls_bind(&m->ctl_v,&m->scr,&m->options.cm);
    }
    if(m->opt_shown==OM_SCREEN_TRAX) {
        ftx_open(&m->trax,&m->profile->value);
        return ftx_bind(&m->trax,&m->scr);
    }
    if(m->opt_shown==OM_SCREEN_CREDITS) {
        /* The template line, and the caption of the console hint strip, are never shown as such. */
        int line=ug_scene_find_name(&m->scr.scene,0xe6093486u);
        if(line>=0)m->scr.scene.nodes[line].app_hidden=1;
        if(!fcr_open(&m->credits,m->dataroot,m->assets.language))snprintf(m->scr.status,sizeof m->scr.status,"credits text unavailable");
        return 1;
    }
    return gv_list_bind(&m->opt_list,&m->scr,&m->options);
}
static int award_ingame(const FeMenu *m)
{
    return m->screen == FEM_SCR_AWARD &&
           (m->award_page == CR_AWARD_CONFIRM || m->award_page == CR_AWARD_PREVIEW ||
            (m->award_page == CR_AWARD_REWARD && m->award_showcase));
}

static void award_text(GvScreen *scr, uint32_t key, const char *text)
{
    int node = ug_scene_find_name(&scr->scene, key);
    if (node >= 0) {
        scr->scene.nodes[node].text_override = text;
        scr->scene.nodes[node].app_hidden = 0;
    }
}

/* Split screen includes downhill drift; LAN also carries drift points. */
static void lan_edit_event(FeMenu *m);
static void lan_text_open(FeMenu *, int, FemScreen);
static void lan_text_done(FeMenu *, int);
static void lan_pin_sheet(FeMenu *, int);
static int mode_entries(const FeMenu *m, FeEntry *e) {
    int n = m->lan_step ? fe_lan_mode_entries(e) : fe_mode_entries(e);
    if (m->split || m->lan_step) for (int i = 0; i < n; i++)
        e[i].disabled |= m->lan_step ? !fln_mode_available(e[i].id==FE_MODE_OUTRUN?LAN_RACE_OUTRUN:fe_mode_race_kind(e[i].id), 0) :
            e[i].id != FE_MODE_CIRCUIT && e[i].id != FE_MODE_SPRINT && e[i].id != FE_MODE_STREET_X &&
            e[i].id != FE_MODE_DRIFT;
    return n;
}

static void build_keyboard(FeMenu *m) {
    if(!gv_screen_load(&m->scr,&m->assets,"UI_VirtualKeyboard.fng")){set_status(m,"%s",m->scr.status);return;}
    m->nkeys=0;m->key_focus=0;
    for(int i=0;i<m->scr.scene.n;i++) {
        UgNode *n=&m->scr.scene.nodes[i];const UgFngObject *o=n->obj;
        if(o->type==UG_OBJ_TEXT && o->parent_guid==0x1130e && o->text && m->nkeys<96) {
            n->text_override=o->text;m->key_nodes[m->nkeys++]=i;
        }
    }
    int header=0,entry=0,done=0,back=0;
    for(int i=0;i<m->scr.scene.n;i++) {
        const UgFngObject *o=m->scr.scene.nodes[i].obj;
        header|=o->type==UG_OBJ_TEXT && o->guid==0xdec3d && o->name_hash==0x42adb44c;
        entry|=o->type==UG_OBJ_TEXT && o->guid==0x10b1f && o->name_hash==0x5dfa6642;
    }
    for(int k=0;k<m->nkeys;k++) {
        const char *label=m->scr.scene.nodes[m->key_nodes[k]].obj->text;
        done|=!strcmp(label,"DONE");back|=!strcmp(label,"BACK");
    }
    m->visual=m->nkeys>0 && header && entry && done && back;
    if(!m->visual)set_status(m,"%s","profile keyboard: required retail fields/keys unavailable");
    return;
}

static void track_remember(FeMenu *m) {
    if(m->choice.network || !m->profile || !m->profile->valid || m->choice.kind<1 || m->choice.kind>6)return;
    static const int mode[]={0,0,1,2,3,10,4};
    size_t at=0xc5bfu+(size_t)mode[m->choice.kind]*20;
    int id=m->choice.remembered[m->choice.kind];
    if(m->profile->value.raw[at]!=(uint8_t)id || m->profile->value.raw[at+1]!=(uint8_t)(id>>8)) {
        m->profile->value.raw[at]=(uint8_t)id;m->profile->value.raw[at+1]=(uint8_t)(id>>8);
        m->profile->unsaved=1;
    }
}
static void build_screen(FeMenu *m) {
    fe_trace("build screen=%s", screen_name(m->screen));
    drop_view(m);
    m->bar_n = m->bar_down = 0;
    m->status[0] = 0;
    m->icon_warned = 0;
    /* A dialog question survives a rebuild: the page behind it is re-shown with
     * the sheet, and the dialog keeps owning input (Task AT). */
    if (!m->prof_del.open) m->locked = 0;
    if((m->screen==FEM_SCR_OPTIONS || m->screen==FEM_SCR_PROFILE) && !m->profile){set_status(m,"%s","profile storage unavailable");return;}
    const char *pkg = package_of(m->screen);
    if (!pkg) {set_status(m,"%s: unknown screen",screen_name(m->screen));return;}
    if (!m->assets_open || !m->compatible || !m->gl) {
        snprintf(m->status, sizeof m->status, "%s: front-end resources unavailable (%.180s)", screen_name(m->screen), m->res_status);
        return;
    }
    if (m->screen == FEM_SCR_DYNO) {
        static const char *packages[] = {"UI_PerformanceDyno_MAIN.fng", "UI_PerformanceTuning_Setting.fng",
            "UI_PerformanceTuning_Master.fng", "UI_PerformanceTuning_Sliders.fng",
            "UI_PerformanceDyno_Chart.fng", "UI_PerformanceDyno_Results.fng"};
        const char *name = packages[m->dyno.page];
        if (m->dyno.page == 3 && m->dyno.category == 1 && (m->dyno.available & (1u << 10))) name = "UI_PerformanceTuning_Drivetrain.fng";
        if (m->dyno.page == 3 && (m->dyno.category == 4 || m->dyno.category == 5)) name = "UI_PerformanceTuning_Graph.fng";
        if (m->dyno.page == 3 && m->dyno.category == 6) name = "UI_PerformanceTuning_NOS.fng";
        if (!ug_assets_load_tuning(&m->assets)) { set_status(m, "%s", "tuning bundle unavailable"); return; }
        m->visual = gv_screen_load(&m->scr, &m->assets, name);
        m->dyno.bound = 0;
        m->dyno.nos_graph_bound = 0;
        if (m->visual && m->dyno.page <= 2) {
            gc_init(&m->dyno.carousel, rail_width(&m->scr, GC_RAIL_HUB));
            gc_set_entries(&m->dyno.carousel, m->dyno.page == 0 ? 2 : m->dyno.page == 1 ? 5 : 7, NULL);
            m->dyno.bound = gv_carousel_bind(&m->car_v, &m->scr, &m->dyno.carousel);
            if (!m->dyno.bound) m->visual = 0;
            else {
                /* The filter text has no host binding yet. */
                const uint32_t hidden[] = {0x242217c1u};
                fem_hide_nodes(&m->scr, hidden, 1);
                if (m->dyno.page != 2) {
                    const uint32_t lock[] = {0xa2f11b13u};
                    fem_hide_nodes(&m->scr, lock, 1);
                }
            }
        } else if (m->visual) {
            /* These editors require retail row/graph binding and physical value conversion. */
            for (int i = 0; i < m->scr.scene.n; i++) m->scr.scene.nodes[i].app_hidden = 1;
            if (m->dyno.page == 3 && m->dyno.category == 6 && m->dyno.nos.valid) {
                m->dyno.nos_graph_bound = fe_dyno_nos_bind(&m->scr.scene);
                if (m->dyno.nos_graph_bound) {
                    const char *format=gv_text(&m->assets,0x38d548d2u,"Torque (%s)");
                    int imperial = dyno_imperial(m);
                    const char *unit=gv_text(&m->assets,imperial?0xacb8dff3u:0x5b81d613u,
                                             imperial?"ft-lbs":"Nm");
                    fe_dyno_nos_title(m->dyno.nos_title,sizeof m->dyno.nos_title,format,unit);
                    fe_dyno_nos_captions(&m->scr.scene,
                        gv_text(&m->assets,0x035c9376u,"Duration (s)"),m->dyno.nos_title);
                }
            }
            ug_scene_relayout(&m->scr.scene);
            if (m->dyno.nos_graph_bound && !gv_screen_ready(&m->scr)) {
                for (int i=0;i<m->scr.scene.n;i++) m->scr.scene.nodes[i].app_hidden=1;
                m->dyno.nos_graph_bound=0;
                ug_scene_relayout(&m->scr.scene);
            }
        }
        return;
    }
    if(m->screen==FEM_SCR_SMS || m->screen==FEM_SCR_SPONSOR || award_ingame(m)) {
        if(!m->sms_assets_open) {
            m->sms_assets_open=ug_assets_open_ingame(&m->sms_assets,m->dataroot,NULL,m->status,sizeof m->status);
            if(m->sms_assets_open) {
                ug_skin_resolve(&m->sms_skin,&m->sms_assets);
                m->sms_gl=ug_gl_create();
                if(m->sms_gl)ug_gl_set_texlib(m->sms_gl,&m->sms_assets.tex);
            }
        }
        if(!m->sms_assets_open || !m->sms_gl) {snprintf(m->status,sizeof m->status,"SMS assets unavailable");return;}
        if (award_ingame(m)) {
            const char *package = m->award_page == CR_AWARD_CONFIRM ? "UI_EngageEventDialog.fng" :
                                  "UI_ShowCase_Preview.fng";
            m->visual = gv_screen_load(&m->scr, &m->sms_assets, package);
            if (m->visual && m->award_page != CR_AWARD_CONFIRM) {
                const uint32_t unavailable[] = {
                    0x95ad0949u, 0x95ad094au, 0x95ad094bu,
                    0xf9f1f5cdu, 0xf9f1f5ceu, 0xf9f1f5cfu,
                    0xc2ea8de7u, 0xc2ea8de8u, 0xc2ea8de9u
                };
                fem_hide_nodes(&m->scr, unavailable, sizeof unavailable / sizeof unavailable[0]);
                if (m->award_page == CR_AWARD_REWARD) {
                    const uint32_t controls[] = {0x95ad094cu, 0x5ffe9a68u, 0xf9f1f5d0u, 0xc2ea8deau};
                    fem_hide_nodes(&m->scr, controls, sizeof controls / sizeof controls[0]);
                    award_text(&m->scr, 0xb8a7c6ceu, "Continue");
                    award_text(&m->scr, 0xb8a7c6cdu, m->award_cash);
                }
                ug_scene_relayout(&m->scr.scene);
            } else if (m->visual) {
                const uint32_t placeholders[] = {0xfeced617u, 0x2c167533u, 0xb8a7c6ceu};
                fem_hide_nodes(&m->scr, placeholders, sizeof placeholders / sizeof placeholders[0]);
                award_text(&m->scr, 0x42adb44cu, m->award_title);
                award_text(&m->scr, 0xde075b62u, "Take Picture?");
                ug_scene_relayout(&m->scr.scene);
            }
            return;
        }
        if(m->screen==FEM_SCR_SPONSOR) {
            m->visual=fsp_bind(&m->sponsor,&m->scr,m->sponsor.page==2?&m->assets:&m->sms_assets);
            if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
            return;
        }
        m->visual=fe_sms_showing(&m->sms)?gv_screen_load(&m->scr,&m->sms_assets,"UI_EngageMessageDialog.fng"):
                  fe_sms_bind(&m->sms,&m->scr,&m->sms_assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    /* Task AS: the status family and the magazine screens live in GLOBAL/GlobalB.lzc and
     * FRONTEND/FrontB.lzc respectively. ugui_assets.c:205-206 loads both bundles into m->assets for
     * every FE (ingame=0), so the same set that already carries the SMS/lot/paint/perf/world-map
     * packages also carries these. Their page enum is what fstat_bind/fmag_bind reads each call: the
     * host's build_screen is only re-entered when the page actually changes, at which point the
     * package_of/screen_name switch above already shows the master/select for the menu's lock check. */
    if (m->screen == FEM_SCR_AWARD) {
        m->visual = gv_screen_load(&m->scr, &m->assets,
            m->award_page == CR_AWARD_CHOOSE ? "UI_ChooseUniquePart.fng" : pkg);
        if (m->visual && m->award_page == CR_AWARD_CHOOSE) {
            award_text(&m->scr, 0x42adb44cu, m->award_title);
            award_text(&m->scr, 0x5e7b09c9u, m->award_count ?
                       m->award_choices[m->award_choice].name : "No available parts");
        } else if (m->visual) {
            award_text(&m->scr, 0xb8a7c6cfu, m->award_cash);
            if (m->award_page == CR_AWARD_REWARD) {
                fe_cover_art_bind(&m->scr.scene, m->award_art.layers + 1);
                if (m->award_art.layers[0] && gv_screen_load(&m->cover_back, &m->assets, "UI_MagazineBack.fng")) {
                    fe_cover_art_bind_back(&m->cover_back.scene, m->award_art.layers[0]);
                    ug_scene_relayout(&m->cover_back.scene);
                }
            }
        }
        return;
    }
    if(m->screen==FEM_SCR_CAREER_STATUS) {
        m->visual=fstat_bind(&m->status_scr,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_MAGAZINE) {
        m->visual=fmag_bind(&m->magazine,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_WORLD_MAP) {
        m->visual=fwm_bind(&m->world_map,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",
            m->world_map.status[0]?m->world_map.status:m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_GARAGE) {
        m->visual=feg_open(m->garage,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_CAREER_LOT) {
        m->visual=fel_bind(&m->lot,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_CAREER_PAINT) {
        m->visual=fpt_bind(&m->paint,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_CAREER_VINYL) {
        m->visual=fvt_bind(&m->vinyl,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_CAREER_PERF) {
        m->visual=fpr_bind(&m->perf,&m->scr,&m->assets);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_OPTIONS) {
        m->visual=build_options(m);
        if(!m->visual)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if(m->screen==FEM_SCR_PROFILE && m->editing && !m->prof_create.open) { build_keyboard(m);return; }
    if(m->screen==FEM_SCR_LAN || m->screen==FEM_SCR_LAN_ROOM) {
        m->visual=gv_screen_load(&m->scr,&m->assets,m->lan.filter_open?"UI_OLFilters.fng":pkg) && fln_bind(&m->lan,&m->scr,m->screen==FEM_SCR_LAN_ROOM);
        if(!m->visual)set_status(m,"%s",m->scr.status);
        return;
    }
    if(m->screen>=FEM_SCR_QR_TRACK && m->screen<=FEM_SCR_QR_CAR) {
        if(m->screen==FEM_SCR_QR_TRACK) {
            memset(&m->track_state,0,sizeof m->track_state);
            if(m->profile && m->profile->valid) {
                if(m->track_live && m->track_live_profile && m->track_live_profile[0] &&
                   !strcmp(m->profile->value.name,m->track_live_profile))m->track_state=*m->track_live;
                else cr_load_file(m->profile->root,m->profile->value.name,&m->track_state);
            }
            m->choice.track_career_state=&m->track_state;
            if(!m->choice.network && m->profile && m->profile->valid && m->choice.kind>=1 && m->choice.kind<=6) {
                static const int mode[]={0,0,1,2,3,10,4};
                size_t at=0xc5bfu+(size_t)mode[m->choice.kind]*20;
                m->choice.remembered[m->choice.kind]=m->profile->value.raw[at] | m->profile->value.raw[at+1]<<8;
            }
        }
        if(m->screen==FEM_SCR_QR_CAR && !m->choice.owned_filter) {
            memset(&m->track_state,0,sizeof m->track_state);
            if(m->profile && m->profile->valid) {
                if(m->track_live && m->track_live_profile && m->track_live_profile[0] &&
                   !strcmp(m->profile->value.name,m->track_live_profile))m->track_state=*m->track_live;
                else cr_load_file(m->profile->root,m->profile->value.name,&m->track_state);
            }
            m->choice.filter_career=&m->track_state;
            memset(m->choice.custom_cars,0,sizeof m->choice.custom_cars);
            if(m->cat)for(int i=0;i<m->cat->ncar && i<64;i++) {
                GarageConfig cfg;int rc=fem_garage_saved(m,m->cat->car[i].name,&cfg);
                m->choice.custom_cars[i]=(uint8_t)(rc==ST_OK);
            }
        }
        int ok=m->screen==FEM_SCR_QR_CAR ? fec_open(&m->choice,&m->scr,&m->assets) :
               fet_open(&m->choice,&m->scr,&m->assets,m->screen==FEM_SCR_QR_OPTIONS);
        if(ok && m->screen==FEM_SCR_QR_TRACK)track_remember(m);
        m->visual=ok;
        if(ok && m->screen==FEM_SCR_QR_CAR && !m->choice.owned_filter) {m->car_setup=m->choice.car_filter;m->car_reload=1;}
        if(!ok)snprintf(m->status,sizeof m->status,"%s",m->scr.status);
        return;
    }
    if (!gv_screen_load(&m->scr, &m->assets, pkg)) { set_status(m, "%s", m->scr.status); return; }
    int ok = 1;
    if (m->screen != FEM_SCR_LOADING) {
        FeEntry e[GC_MAX];
        int n;
        if(m->screen==FEM_SCR_PROFILE)profile_entries(m,e,&n);
        else if(m->screen==FEM_SCR_CAREER)n=fe_career_entries(e,m->career_save,0);
        else if(m->screen==FEM_SCR_CRIB)n=fe_crib_entries(e);
        else if(m->screen==FEM_SCR_CRIB_REWARDS)n=fe_reward_entries(e, m->reward_available);
        else n = m->screen == FEM_SCR_MAIN ? fe_main_entries(e, m->main_enabled) : mode_entries(m, e);
        fes_open(&m->fes, e, n, m->screen == FEM_SCR_MAIN ? m->main_focus : m->screen == FEM_SCR_CAREER ? m->career_focus : m->screen == FEM_SCR_CRIB ? m->crib_focus : m->screen == FEM_SCR_CRIB_REWARDS ? m->reward_focus : m->screen == FEM_SCR_PROFILE ? 0 : m->mode_focus,
                 rail_width(&m->scr, GC_RAIL_PAUSE));
        if (m->screen == FEM_SCR_CRIB_REWARDS) fes_focus_disabled(&m->fes, m->reward_focus);
        ok = gv_carousel_bind(&m->car_v, &m->scr, &m->fes.car);
        m->has_carousel = ok;
        if (ok) {                                            /* geometry of this package: rail and arrow boxes */
            const UgScene *sc = &m->scr.scene;
            const GvCarousel *v = &m->car_v;
            m->fes.car.rail_cx = sc->nodes[v->rail].obj->pos[0];
            m->fes.car.rail_cy = sc->nodes[v->rail].obj->pos[1];
            fes_set_arrows(&m->fes, sc->nodes[v->arrow_l].obj->pos[0], sc->nodes[v->arrow_r].obj->pos[0], sc->nodes[v->arrow_l].obj->pos[1]);
        }
    }
    if (!ok) { set_status(m, "%s", m->scr.status); gv_screen_free(&m->scr); return; }
    m->visual = 1;
}

/* Logic-only carousel when the package cannot be bound: state and input still work. */
static void ensure_logic(FeMenu *m) {
    if (m->has_carousel || (m->screen != FEM_SCR_MAIN && m->screen != FEM_SCR_QR_MODE &&
                            m->screen != FEM_SCR_CAREER && m->screen != FEM_SCR_CRIB && m->screen != FEM_SCR_CRIB_REWARDS &&
                            !(m->screen == FEM_SCR_PROFILE && !m->editing)))
        return;   /* the profile manager keeps its four rows logic-only too (Task AT) */
    FeEntry e[GC_MAX];
    int n = m->screen == FEM_SCR_MAIN ? fe_main_entries(e, m->main_enabled) :
            m->screen == FEM_SCR_CAREER ? fe_career_entries(e, m->career_save, 0) :
            m->screen == FEM_SCR_CRIB ? fe_crib_entries(e) :
            m->screen == FEM_SCR_CRIB_REWARDS ? fe_reward_entries(e, m->reward_available) :
            m->screen == FEM_SCR_PROFILE ? (profile_entries(m, e, &n), n) : mode_entries(m, e);
    fes_open(&m->fes, e, n, m->screen == FEM_SCR_MAIN ? m->main_focus : m->screen == FEM_SCR_CAREER ? m->career_focus : m->screen == FEM_SCR_CRIB ? m->crib_focus : m->screen == FEM_SCR_CRIB_REWARDS ? m->reward_focus : m->screen == FEM_SCR_PROFILE ? 0 : m->mode_focus,
             GC_RAIL_PAUSE);
    if (m->screen == FEM_SCR_CRIB_REWARDS) fes_focus_disabled(&m->fes, m->reward_focus);
}

static int is_logic_screen(const FeMenu *m) { return m->screen==FEM_SCR_MAIN || m->screen==FEM_SCR_QR_MODE || m->screen==FEM_SCR_CAREER || m->screen==FEM_SCR_CRIB || m->screen==FEM_SCR_CRIB_REWARDS || (m->screen==FEM_SCR_PROFILE && !m->editing && !m->prof_del.open); }
static void menu_input(FeMenu *m,int in) {
    if(is_logic_screen(m)) {
        int was_exiting = m->fes.exiting;
        fes_input(&m->fes,in);
        if (!was_exiting && in == FES_IN_ACCEPT)
            gv_nav_notify(m->fes.exiting ? GV_NAV_ACCEPT : GV_NAV_ERROR);
        else if (!was_exiting && in == FES_IN_BACK && m->fes.exiting)
            gv_nav_notify(GV_NAV_BACK);
    }
    else if(m->screen==FEM_SCR_CAREER_LOT) {
        /* Apply each browse event in order. Only the model preview waits for
         * 0.3 s (0x4affa0). Leave modal creation and exit to fem_update. */
        if(m->locked || m->lot.purchase.open || m->pending_input)return;
        if(in==FES_IN_LEFT || in==FES_IN_RIGHT) {
            int before=m->lot.sel;
            fel_input(&m->lot,in);
            if(m->lot.sel!=before)gv_nav_notify(in==FES_IN_LEFT?GV_NAV_LEFT:GV_NAV_RIGHT);
        } else if(in==FES_IN_ACCEPT || in==FES_IN_BACK)m->pending_input=in;
    }
    else if(m->screen==FEM_SCR_GARAGE || m->screen==FEM_SCR_CAREER_PAINT || m->screen==FEM_SCR_CAREER_PERF || m->screen==FEM_SCR_WORLD_MAP || m->screen==FEM_SCR_SMS || m->screen==FEM_SCR_SPONSOR || m->screen==FEM_SCR_CAREER_VINYL || m->screen==FEM_SCR_CAREER_STATUS || m->screen==FEM_SCR_MAGAZINE || m->screen==FEM_SCR_AWARD || m->screen==FEM_SCR_DYNO)m->pending_input=in;
    else if((m->screen>=FEM_SCR_QR_TRACK && m->screen<=FEM_SCR_QR_CAR) || m->screen==FEM_SCR_LAN || m->screen==FEM_SCR_LAN_ROOM)m->pending_input=in;
}

static void entries_to_view(FeMenu *m, GvEntry out[GC_MAX]) {
    for (int i = 0; i < m->fes.n; i++) {
        const FeEntry *e = &m->fes.e[i];
        out[i].tex = gv_texture(&m->assets, m->screen==FEM_SCR_MAIN && e->id==FE_MAIN_PROFILE?0x6b303856:e->icon_key);
        out[i].label = gv_text(&m->assets, e->label_key, e->label);
        if (!out[i].tex && !(m->icon_warned & (1u << i))) {          /* omitted, never replaced */
            m->icon_warned |= 1u << i;
            fprintf(stderr, "fem: icon texture 0x%08X (%s) of \"%s\" unavailable; the entry is not drawn\n", e->icon_key, e->icon_name, e->label);
        }
    }
}

/* The opened message's From/Subject nodes carry "From: %s" / "Subject: %s" as their label. */
static const char *sms_labelled(FeMenu *m,const UgNode *n,const char *fallback,const char *value,char *out,size_t cap) {
    const char *fmt=n->obj->has_label_hash?gv_text(&m->sms_assets,n->obj->label_hash,fallback):fallback;
    const char *at=strstr(fmt,"%s");
    if(!at)fmt=fallback,at=strstr(fmt,"%s");
    snprintf(out,cap,"%.*s%s%s",(int)(at-fmt),fmt,value,at+2);
    return out;
}

/* [data] Body of UI_EngageMessageDialog.fng: ten rows authored as text nodes, 0xde075b61..69 and
 * 0x9ef2c7b1 from the top (package y -58, -35, -11, 12, 36, 60, 83, 107, 131, 154), all TT21i 0.7.
 * The retail frame ref-retail-sms-instructions.png puts its lines on exactly these rows (pitch 23.55),
 * wrapped between 506 and 519 virtual units (its line breaks), in grey 180/217 of the From line. */
#define SMS_WRAP 512.0f
#define SMS_VISIBLE 10
static void sms_draw_body(FeMenu *m,UgCanvas *cv) {
    float row[SMS_VISIBLE];
    const UgNode *n=NULL;
    for(int k=SMS_VISIBLE-1;k>=0;k--) {
        int at=ug_scene_find_name(&m->scr.scene,k<9?0xde075b61u+(uint32_t)k:0x9ef2c7b1u);
        if(at<0){cv->visual_status=UG_VIS_UNAVAILABLE;return;}
        n=&m->scr.scene.nodes[at];row[k]=n->wf;
    }
    if(!n->face){cv->visual_status=UG_VIS_UNAVAILABLE;return;}
    float scale=n->props.w[UG_P_SIZE], x=n->we, y=row[0];
    ug_text_set_face(n->face);
    UgTextLayout layout;
    ug_text_layout(&layout,m->sms_body,SMS_WRAP/scale,(float)n->obj->leading,UG_GLYPHS_MOUSE);
    float pitch=layout.pitch*scale;
    m->sms_lines=layout.nlines;
    ug_text_layout_free(&layout);
    if(m->sms_scroll>m->sms_lines-SMS_VISIBLE)m->sms_scroll=m->sms_lines-SMS_VISIBLE;
    if(m->sms_scroll<0)m->sms_scroll=0;
    int first=cv->n, keep=cv->n;
    ug_text_draw(cv,m->sms_body,x,y,scale,(UgColor){190,190,190,255},0,
                 SMS_WRAP/scale,(float)n->obj->leading,UG_GLYPHS_MOUSE);
    for(int q=first;q+6<=cv->n;q+=6) {       /* move each line of the window onto its authored row */
        int line=(int)floorf((0.5f*(cv->v[q].y+cv->v[q+2].y)-y)/pitch), k=line-m->sms_scroll;
        if(k<0 || k>=SMS_VISIBLE)continue;
        float shift=row[k]-(y+(float)line*pitch);
        memmove(&cv->v[keep],&cv->v[q],6*sizeof cv->v[0]);
        for(int v=0;v<6;v++)cv->v[keep+v].y+=shift;
        keep+=6;
    }
    cv->n=keep;
}

/* [data] Retail draws two PC pills at the foot of this dialog, "Continue" left and "Back" right:
 * 144 units wide, centres 640x480 (103,443) and (540,443) (same frame). */
static void sms_draw_buttons(FeMenu *m,UgCanvas *cv) {
    int pill=ug_assets_texture_by_name(&m->sms_assets,"UI_PC_Generic_Button");
    const UgFace *face=ug_assets_main_face(&m->sms_assets);
    if(pill<0 || !face){cv->visual_status=UG_VIS_UNAVAILABLE;return;}
    ug_text_set_face(face);
    for(int i=0;i<2;i++) {
        float cx=i?SMS_BACK_X:SMS_CONTINUE_X;
        ug_cv_image(cv,cx-72,SMS_PILL_Y-12,cx+72,SMS_PILL_Y+12,0,0,1,1,pill+1,UG_RGBA(255,255,255,150));
        ug_text_draw(cv,gv_text(&m->sms_assets,i?0x1c0787e6u:0x9f1b2c7au,i?"Back":"Continue"),cx,SMS_PILL_Y-2,
                     .45f,UG_WHITE,UG_J_CENTER|UG_J_VCENTER,0,0,UG_GLYPHS_MOUSE);
    }
}
static int sms_message_open(const FeMenu *m) { return m->screen==FEM_SCR_SMS && m->visual && fe_sms_showing(&m->sms); }

static void views_update(FeMenu *m, float ms) {
    if (!m->visual || !m->scr.loaded) return;
    gv_screen_update(&m->scr, ms);
    m->rating_ms+=ms;
    if (m->cover_back.loaded) gv_screen_update(&m->cover_back, ms);
    if(m->screen==FEM_SCR_SMS) {
        if(!fe_sms_showing(&m->sms))fe_sms_sync(&m->sms,&m->scr);
        else {
            for(int i=0;i<m->scr.scene.n;i++) {
                UgNode *n=&m->scr.scene.nodes[i]; uint32_t hash=n->obj->name_hash;
                if(n->obj->type!=UG_OBJ_TEXT)continue;
                if(hash==0x42adb44cu)n->text_override=gv_text(&m->assets,ug_hash_upper("SMS_HEADER"),"");
                else if(hash==0x2c167533u)n->text_override=sms_labelled(m,n,"Subject: %s",m->sms_subject,m->sms_subject_line,sizeof m->sms_subject_line);
                else if(hash==0xfeced617u)n->text_override=sms_labelled(m,n,"From: %s",m->sms_sender,m->sms_from_line,sizeof m->sms_from_line);
                else if(hash!=0x00169268u && hash!=0xe202f7c4u)n->app_hidden=1;
            }
            /* [data] Scroll tab 0xf31e8ed3: retail shows it at 640x480 y=162 at the top of the body
             * (reports/parity/retail-emu/ref-retail-sms-instructions.png); the travel mirrors that
             * about the track node's centre (package y=32) [inferred]. */
            int tab=ug_scene_find_name(&m->scr.scene,0xf31e8ed3u);
            if(tab>=0) {
                int most=m->sms_lines-SMS_VISIBLE;
                float t=most>0?(float)m->sms_scroll/(float)most:0;
                float pos[3]={271,-77.6f+t*219.2f,1};
                ug_scene_app_write(&m->scr.scene,tab,UG_P_POS,3,pos);
            }
            ug_scene_relayout(&m->scr.scene);
        }
    }
    /* Task AS: the status/magazine state machines write their value/photo nodes each frame. */
    if(m->screen==FEM_SCR_CAREER_STATUS) fstat_sync(&m->status_scr,&m->scr);
    else if(m->screen==FEM_SCR_MAGAZINE) fmag_sync(&m->magazine,&m->scr);
    if(m->screen==FEM_SCR_WORLD_MAP && !fwm_sync(&m->world_map,&m->scr)) {
        m->visual=0;
        snprintf(m->status,sizeof m->status,"%s",m->world_map.status);
        return;
    }
    if(m->screen==FEM_SCR_GARAGE && !feg_sync(m->garage,&m->scr,ms)){m->visual=0;snprintf(m->status,sizeof m->status,"%s",feg_status(m->garage));return;}
    if(m->screen==FEM_SCR_QR_CAR)fec_sync(&m->choice,&m->scr,ms/1000);
    else if(m->screen==FEM_SCR_LAN || m->screen==FEM_SCR_LAN_ROOM)fln_sync(&m->lan, ms);
    else if(m->screen==FEM_SCR_CAREER_LOT)fel_sync(&m->lot,&m->scr);
    else if(m->screen==FEM_SCR_SPONSOR && !fsp_sync(&m->sponsor,&m->scr)){m->visual=0;return;}
    else if(m->screen==FEM_SCR_CAREER_PAINT && !fpt_sync(&m->paint,&m->scr,ms)){m->visual=0;snprintf(m->status,sizeof m->status,"%s",m->paint.status);return;}
    else if(m->screen==FEM_SCR_CAREER_VINYL && !fvt_sync(&m->vinyl,&m->scr,ms)){m->visual=0;snprintf(m->status,sizeof m->status,"%s",m->vinyl.status);return;}
    else if(m->screen==FEM_SCR_CAREER_PERF && !fpr_sync(&m->perf,&m->scr,ms)){m->visual=0;snprintf(m->status,sizeof m->status,"%s",m->perf.status);return;}
    else if(m->screen==FEM_SCR_QR_TRACK || m->screen==FEM_SCR_QR_OPTIONS) {
        m->choice.metric=!dyno_imperial(m);m->choice.records=m->records;
        fet_sync(&m->choice,&m->scr,ms,m->screen==FEM_SCR_QR_OPTIONS);
    }
    uint32_t split_title=!m->split?0:m->screen==FEM_SCR_QR_MODE?0xef9f780du:m->screen==FEM_SCR_QR_TRACK?0x1bf733bdu:
        m->screen==FEM_SCR_QR_OPTIONS?0x7d7a6e0eu:0;   /* the original's two-player titles */
    if(m->lan_step)split_title=m->screen==FEM_SCR_QR_MODE?0x47b276efu:m->screen==FEM_SCR_QR_TRACK?0x766a0edfu:m->screen==FEM_SCR_QR_OPTIONS?0x245448dbu:0;   /* and its network ones (0x4e2b82, 0x4e3119, 0x4ef533) */
    if(split_title)for(int i=0;i<m->scr.scene.n;i++)
        if(m->scr.scene.nodes[i].obj->name_hash==0x42adb44c)
            m->scr.scene.nodes[i].text_override=gv_text(&m->assets,split_title,m->lan_step?"Online LAN":"2 Player Split-Screen");
    if(m->screen==FEM_SCR_QR_TRACK && m->status[0])for(int i=0;i<m->scr.scene.n;i++)
        if(m->scr.scene.nodes[i].obj->guid==0xdf142)m->scr.scene.nodes[i].text_override=m->status;
    if(m->screen==FEM_SCR_OPTIONS) {
        if(m->opt_shown==OM_SCREEN_HUB) {
            GvEntry entries[OM_HUB_MAX];
            for(int i=0;i<om_hub_count(&m->options);i++){const OmHubEntry *e=om_hub_entry_of(&m->options,i);entries[i]=(GvEntry){gv_texture(&m->assets,e->icon_key),gv_text(&m->assets,e->label_key,e->label)};}
            gv_carousel_apply(&m->car_v,&m->options.hub,entries,om_hub_count(&m->options),gv_text(&m->assets,0xc7ca52ed,"Options"),m->options.blink_serial,m->options.blink_dir);
        } else if(m->opt_shown==OM_SCREEN_CONTROLS) {
            if(m->ctl_dialog!=(uint32_t)m->options.dialog_serial) {
                m->ctl_dialog=(uint32_t)m->options.dialog_serial;
                gv_screen_dim(&m->scr,om_dialog_is_open(&m->options));
            }
            gv_controls_sync(&m->ctl_v,&m->options.cm,ms);
            if(m->options.exiting)gv_screen_exit(&m->scr);
        } else if(m->opt_shown==OM_SCREEN_TRAX || m->opt_shown==OM_SCREEN_CREDITS) {
            if(m->opt_shown==OM_SCREEN_TRAX)ftx_sync(&m->trax,m->songs);
            else if(!m->options.exiting && m->scr.enter_done)fcr_update(&m->credits,ms);
            if(m->options.exiting)gv_screen_exit(&m->scr);
        } else gv_list_sync(&m->opt_list,&m->options,ms);
        if(m->options.dialog.open) {
            if(!m->opt_dialog.open)gv_dialog_open(&m->opt_dialog,&m->assets,&m->options.dialog);
            gv_dialog_sync(&m->opt_dialog,&m->options.dialog,ms);
        } else gv_dialog_close(&m->opt_dialog);
    }
    if(m->map_confirm.open && !m->map_confirm_v.open && gv_dialog_open(&m->map_confirm_v,&m->assets,&m->map_confirm))
        m->map_confirm_v.open = 1;                           /* the boot dialog opens before the Main package is bound */
    if(m->prof_del.open) {                                   /* the retail three-button question over the manager */
        if(!m->prof_del_v.open && gv_dialog_open(&m->prof_del_v,&m->assets,&m->prof_del))
            m->prof_del_v.open = 1;
        if(m->prof_del_v.open)gv_dialog_sync(&m->prof_del_v,&m->prof_del,ms);
    }
    if (m->prof_create.open) {
        if (!m->prof_create_v.open && m->visual && !gv_dialog_open(&m->prof_create_v, &m->assets, &m->prof_create)) {
            memset(&m->prof_create, 0, sizeof m->prof_create); build_screen(m);       /* no such sheet: the keyboard page */
        } else gv_dialog_sync(&m->prof_create_v, &m->prof_create, ms);
    }
    if(m->screen==FEM_SCR_PROFILE && m->profile && !m->lan_text) {
        const char *name=m->editing?m->edit_name:m->profile->value.name;
        if(m->editing && !m->prof_create.open)snprintf(m->profile_title,sizeof m->profile_title,"%s: %s",m->delete_confirm?"Confirm Delete":gv_text(&m->assets,0x75e2a098u,"Enter Name"),name);
        else snprintf(m->profile_title,sizeof m->profile_title,"%s",gv_text(&m->assets,0xbcb18f38u,"Profile Manager"));   /* 0x4eb740 */
        if(m->profile->status[0]) {
            const char *status=m->profile->status;
            if(!strcmp(status,"Save Failed"))status=gv_text(&m->assets,0xa959b6beu,"Save Failed");
            else if(!strcmp(status,"Load Failed"))status=gv_text(&m->assets,0xc1ed97cfu,"Load Failed");
            snprintf(m->profile_title,sizeof m->profile_title,"%s",status);
        }
        for(int i=0;i<m->scr.scene.n;i++) {
            UgNode *n=&m->scr.scene.nodes[i];
            if(n->obj->name_hash==0x42adb44c)n->text_override=m->profile_title;
            if(m->editing && n->obj->guid==0x10b1f)n->text_override=m->edit_name;
        }
    }
    if(m->lan_text) {
        size_t len=strlen(m->edit_name);memset(m->lan_mask,'*',len);m->lan_mask[len]=0;
        const char *title=gv_text(&m->assets,m->lan_text>=4?(m->lan_text==5?0x69b36b15u:0x53f9fd5cu):m->lan_text==2?0x97cb518bu:0x332c0b6fu,m->lan_text>=4?"Chat":m->lan_text==2?"Confirm Password":"Enter Password:");
        for(int i=0;i<m->scr.scene.n;i++) {
            UgNode *n=&m->scr.scene.nodes[i];
            if(n->obj->name_hash==0x42adb44c)n->text_override=title;
            if(n->obj->guid==0x10b1f)n->text_override=m->lan_text>=4?m->edit_name:m->lan_mask;
        }
    }
    if(m->screen==FEM_SCR_PROFILE && m->editing && !m->prof_create.open) {
        for(int k=0;k<m->nkeys;k++){float col[4]={255,255,255,255};if(k==m->key_focus){col[0]=202;col[1]=244;col[2]=138;}ug_scene_app_write(&m->scr.scene,m->key_nodes[k],UG_P_COLOR,4,col);}
        ug_scene_relayout(&m->scr.scene);
    }
    if (m->has_carousel) {
        if (m->fes.exiting && !m->exit_sent) { m->exit_sent = 1; gv_screen_exit(&m->scr); }
        GvEntry e[GC_MAX];
        entries_to_view(m, e);
        /* [data] UI_StartCareer's header object resolves to the Options caption; the application titles it */
        const char *hdr = m->screen == FEM_SCR_CAREER ? gv_text(&m->assets, ug_hash_upper("UI_MAIN_CAREER"), "Career") : NULL;
        if (m->screen == FEM_SCR_MAIN && m->fes.car.cur != m->car_v.seen_cur) {
            /* The rim belongs to the selected tile. Start its authored pulse on a focus change. */
            int rim = ug_scene_find_name(&m->scr.scene, 0xdf422345u);
            ug_scene_start_script(&m->scr.scene, rim, 0x5a8e4ebeu);
        }
        gv_carousel_apply(&m->car_v, &m->fes.car, e, m->fes.n, hdr, 0, 0);
        if (m->screen == FEM_SCR_CRIB_REWARDS && m->fes.car.cur >= 0 && m->fes.car.cur < m->fes.n) {
            fe_reward_sync_lock(&m->scr.scene, m->fes.e[m->fes.car.cur].disabled);
            ug_scene_relayout(&m->scr.scene);
        }
        /* Retail boot closes its load/save dialog over the first main menu, which enables the edge
         * fade (SPEC_GUI_ART 3.3): slot alphas are then written by the application and rest at 255.
         * With the boot Save/Load dialog (fem_boot_profile_prompt) the fade waits for it to close;
         * otherwise enable it at the same point (FadeIn finished). */
        if (m->screen == FEM_SCR_MAIN && !m->boot_fade && !m->boot_prompt && m->scr.enter_done && gv_carousel_idle(&m->car_v)) {
            m->boot_fade = 1;
            gc_enable_fade(&m->fes.car, 1);
            gv_carousel_rewrite(&m->car_v);
        }
    }
}

static int save_garage(void *user,const char *car,const GarageRequest *request) {
 const GarageConfig *cfg=&request->config;
 FeMenu *m=user;
 if(!m)return ST_E_ARG;
 if(!m->profile||!m->profile->valid) {
  uint8_t *next=NULL;size_t len=0;
  int rc=garage_store_put(m->session_garage,m->session_garage_len,car,cfg,&next,&len);
  if(rc==ST_OK){free(m->session_garage);m->session_garage=next;m->session_garage_len=len;}
  return rc;
 }
 if(m->career_garage&&m->career_parts_save)return m->career_parts_save(m->career_save_user,car,request);
 int rc=fem_persist_profile(m);
 return rc==ST_OK?garage_save(m->profile->root,m->profile->value.name,car,cfg):rc;
}

/* ---- creation --------------------------------------------------------------------------------- */

FeMenu *fem_create(const char *dataroot, const struct GameCatalog *cat, int allow_quit) {
    FeMenu *m = calloc(1, sizeof *m);
    if (!m) return NULL;
    snprintf(m->dataroot, sizeof m->dataroot, "%s", dataroot ? dataroot : "");
    m->cat = cat;
    m->garage=feg_create(dataroot);
    feg_set_save(m->garage,save_garage,m);
    m->car_setup=-1;
    m->choice.cat=cat;m->choice.laps=3;m->choice.difficulty=1;m->choice.kind=1;m->choice.rules=rr_options_default();
    m->allow_quit = allow_quit;
    m->mouse_x = m->mouse_y = -1000;
    m->main_enabled = FE_M1_MAIN_ENABLED;
    m->main_focus = FE_MAIN_QUICK_RACE;
    m->mode_focus = FE_MODE_CIRCUIT;
    m->loading_event = -1;
    st_gfx_defaults(&m->graphics);st_gfx_caps_full(&m->caps,1);
    m->store_open=st_reg_open_default(&m->store)==ST_OK;
    if(m->store_open)st_gfx_load(&m->store,&m->graphics);
    st_gfx_unset_values(&m->graphics);
#ifdef N2_IOS
    m->name_keyboard_page=1;
#endif
    m->profile=fep_create(NULL,m->store_open?&m->store:NULL);
    if(m->profile && m->profile->valid && m->profile->persisted)m->apply_flags|=FEM_APPLY_PROFILE;
    ug_cv_init(&m->canvas);
    ug_ctx_init(&m->ui);
    m->assets.main_face = -1;
    m->assets_open = ug_assets_open(&m->assets, dataroot, NULL, m->res_status, sizeof m->res_status);
    if (m->assets_open) {
        ug_skin_resolve(&m->skin, &m->assets);
        const UgFace *face = ug_assets_main_face(&m->assets);
        m->compatible = face && face->tex > 0;
        if (!m->compatible) snprintf(m->res_status, sizeof m->res_status, "required genuine PC font unavailable");
        else {
            m->gl = ug_gl_create();
            if (m->gl) ug_gl_set_texlib(m->gl, &m->assets.tex); else snprintf(m->res_status, sizeof m->res_status, "UI renderer unavailable");
        }
    }
    if (!m->compatible || !m->gl)
        fprintf(stderr, "fem: front-end resources unavailable; authored presentation omitted (%s)\n", m->res_status);
    return m;
}

void fem_destroy(FeMenu *m) {
    if (!m) return;
    drop_view(m);
    gv_screen_free(&m->gauges);
    gv_screen_free(&m->help_sms);
    gv_screen_free(&m->rating);
    if (m->help.loaded) gv_screen_free(&m->help);
    ug_gl_destroy(m->sms_gl);
    ug_gl_destroy(m->gl);
    ug_cv_free(&m->canvas);
    ug_assets_close(&m->sms_assets);
    ug_assets_close(&m->assets);
    fet_free(&m->choice);
    fwm_destroy(&m->world_map);
    feg_destroy(m->garage);
    free(m->session_garage);
    fep_destroy(m->profile);if(m->store_open)st_reg_close(&m->store);
    if(m->editing)SDL_StopTextInput();
    free(m);
}

static void options_entered(FeMenu *m);
void fem_open(FeMenu *m, FemScreen screen) {
    if(m&&screen!=FEM_SCR_GARAGE&&feg_busy(m->garage))return;
    if (!m) return;
    memset(&m->prof_create, 0, sizeof m->prof_create);
    if (screen != FEM_SCR_QR_CAR) m->choice.owned_filter = NULL;
    if (screen != FEM_SCR_QR_CAR && screen != FEM_SCR_GARAGE) m->choice.customize = 0;
    if (screen != FEM_SCR_QR_CAR) m->choice.split = 0;
    if (screen == FEM_SCR_MAIN || screen == FEM_SCR_CAREER) {m->split = 0; m->car_setup=-1;}
    if(screen==FEM_SCR_CAREER_LOT || screen==FEM_SCR_CAREER_PERF || screen==FEM_SCR_CAREER_PAINT ||
       screen==FEM_SCR_CAREER_VINYL || screen==FEM_SCR_CRIB || (screen==FEM_SCR_GARAGE && m->career_garage))m->car_setup=-1;
    if (screen == FEM_SCR_MAIN || screen == FEM_SCR_LAN || screen == FEM_SCR_LAN_ROOM) m->lan_step = 0;
    m->choice.network = m->lan_step != 0; m->choice.lan_create = m->lan_step == 1;
    m->choice.split_session = m->split;
    if (screen == FEM_SCR_NONE) { fem_close(m); return; }
    m->pending_input=0;m->pressed=0;
    memset(m->dyno.repeat, 0, sizeof m->dyno.repeat);
    m->qr_customize_pending=0;
    m->showroom_drawn=0;
    m->qr_garage=screen==FEM_SCR_GARAGE && m->screen==FEM_SCR_QR_CAR;
    if(screen!=FEM_SCR_GARAGE)m->career_garage=0;
    if(m->editing && screen!=FEM_SCR_PROFILE){m->editing=0;SDL_StopTextInput();}
    /* Pause uses a separate store handle; reload its keys before any FE write. */
    if(screen==FEM_SCR_GARAGE&&!m->career_garage)feg_shop(m->garage,-1,~0u);
    int from_roam=screen==FEM_SCR_GARAGE && m->career_garage && !m->open;   /* career Garage: pause may have written */
    if((screen==FEM_SCR_OPTIONS || screen==FEM_SCR_PROFILE || screen==FEM_SCR_GARAGE) && (m->screen==FEM_SCR_MAIN || m->choice.customize || from_roam)) {
        StRegStore fresh={0};
        int rc=m->config_path[0]?st_reg_open_ini(&fresh,m->config_path):st_reg_open_default(&fresh);
        if(rc==ST_OK) {
            if(m->store_open)st_reg_close(&m->store);
            m->store=fresh;m->store_open=1;
            if(m->profile)m->profile->store=&m->store;
        } else {
            /* Fail closed on writes rather than overwrite keys from a stale snapshot. */
            snprintf(m->status,sizeof m->status,"%s",gv_text(&m->assets,0xc1ed97cfu,"Load Failed"));
            m->screen=screen;m->open=1;drop_view(m);return;
        }
    }
    /* Pause Controls may have updated this container. Keep the active QR
       selection across the settings refresh so the next save can write it. */
    if ((screen == FEM_SCR_OPTIONS || screen == FEM_SCR_PROFILE || screen == FEM_SCR_GARAGE) &&
        (m->screen == FEM_SCR_MAIN || m->choice.customize || from_roam) && m->profile && m->profile->persisted && !m->profile->unsaved) {
        uint8_t qr_block[0x17c];
        memcpy(qr_block, m->profile->value.raw + 0xc5a7, sizeof qr_block);
        if (fep_load(m->profile, m->profile->value.name) == ST_OK)
            memcpy(m->profile->value.raw + 0xc5a7, qr_block, sizeof qr_block);
    }
    if(screen==FEM_SCR_OPTIONS && (!om_is_open(&m->options) || m->screen!=FEM_SCR_OPTIONS)) {
        if (m->camera_option && m->profile && m->profile->valid && *m->camera_option >= 0 && *m->camera_option <= 4)
            m->profile->value.player[0].camera = (uint32_t)*m->camera_option;
        OmConfig cfg;om_config_default(&cfg,OM_CTX_FRONTEND);cfg.unset_level=5;
        cfg.resolution=m->resolution;cfg.profile=m->profile && m->profile->valid?&m->profile->value:NULL;
        om_open_hub(&m->options,&cfg,&m->graphics,&m->caps,m->store_open?&m->store:NULL);
        options_entered(m);
    }
    fe_trace("open screen=%s", screen_name(screen));
    m->screen = screen;
    m->open = 1;
    fprintf(stderr, "fem: screen %s\n", screen_name(screen));
    build_screen(m);
    ensure_logic(m);
    if (!m->visual && m->status[0]) fprintf(stderr, "fem: %s; screen not drawn (no native fallback)\n", m->status);
    views_update(m, 0);
}

/* Owner device feedback item 17: loading -> complete Main once -> FE music.
 * Packages bind synchronously. Finish their entry scripts before the render host
 * replaces the last presented loading frame; showroom preparation is synchronous
 * in that same frame. Never dispatch input while settling the new view. */
int fem_prepare_main(FeMenu *m) {
    if (!m || fem_screen(m) != FEM_SCR_LOADING) return 0;
    GvScreen loading = m->scr;
    int loading_visual = m->visual;
    memset(&m->scr, 0, sizeof m->scr); /* retain the loader until preparation succeeds */
    fem_open(m, FEM_SCR_MAIN);
    if (m->visual && !m->help_tried) {
        m->help_tried = 1;
        gv_screen_load(&m->help, &m->assets, "UI_PC_Help_Bar.fng");
        if (m->help.loaded) m->help.scene.hide_hint_text = 0;
    }
    for (int i = 0; i < 60 && m->visual; ++i) {
        views_update(m, 1000.0f / 30.0f);
        if (m->scr.enter_done && m->has_carousel && m->boot_fade &&
            m->fes.car.fade && gv_carousel_idle(&m->car_v) && m->help.loaded) {
            /* Enter-complete invalidates the slot-alpha cache. Commit that rewrite
             * before the very first visible frame, not on the following update. */
            views_update(m, 0);
            gv_screen_free(&loading);
            fe_trace("return prepared carousel=1 help=1");
            return 1;
        }
    }
    drop_view(m);
    m->scr = loading;
    m->screen = FEM_SCR_LOADING;
    m->visual = loading_visual;
    fe_trace("return preparation failed");
    return 0;
}

void fem_close(FeMenu *m) {
    if (!m || !m->open || feg_busy(m->garage)) return;
    if(m->editing){m->editing=0;SDL_StopTextInput();}
    om_close(&m->options);
    if(m->screen==FEM_SCR_GARAGE)feg_input(m->garage,FES_IN_BACK);
    memset(&m->prof_create,0,sizeof m->prof_create);
    m->open = 0;
    m->screen = FEM_SCR_NONE;
    m->choice.owned_filter = NULL;
    m->career_garage = 0;
    m->visual_return_paint = 0;
    m->vinyl_from_paint = 0;
    drop_view(m);
    fprintf(stderr, "fem: closed\n");
}
int fem_is_open(const FeMenu *m) { return m && m->open; }
int fem_browse(const FeMenu *m) {
    if (!fem_is_open(m) || m->locked || m->editing || m->lan_text || m->crib_save_open ||
        m->map_confirm.open || m->map_confirm.closing || m->prof_create.open ||
        m->prof_del.open || m->prof_del.closing || m->prof_del_v.open || m->prof_del_wait ||
        m->boot_prompt || om_dialog_is_open(&m->options) || om_controls_capturing(&m->options)) return 0;
    switch (m->screen) {
    case FEM_SCR_MAIN: case FEM_SCR_QR_MODE: case FEM_SCR_QR_TRACK:
    case FEM_SCR_QR_OPTIONS: case FEM_SCR_QR_CAR: case FEM_SCR_PROFILE:
    case FEM_SCR_CAREER: case FEM_SCR_GARAGE: case FEM_SCR_CRIB: case FEM_SCR_WORLD_MAP:
    case FEM_SCR_CRIB_REWARDS: return 1;
    case FEM_SCR_CAREER_LOT: return !m->lot.purchase.open && !m->lot.purchase.closing;
    case FEM_SCR_CAREER_PAINT: return !m->paint.confirm;
    case FEM_SCR_CAREER_PERF: return !m->perf.confirm;
    case FEM_SCR_CAREER_VINYL: return !m->vinyl.confirm;
    case FEM_SCR_OPTIONS: return 1;
    case FEM_SCR_SMS: return !fe_sms_showing(&m->sms);
    default: return 0;
    }
}

int fem_input_locked(const FeMenu *m) { return m && m->locked; }
static const CrUniqueChoice *award_choice(const FeMenu *m)
{
    if (fem_screen(m) != FEM_SCR_AWARD || m->award_page != CR_AWARD_CHOOSE || !m->award_count)
        return NULL;
    return &m->award_choices[m->award_choice];
}

/* These screens keep the assembled Main car as well as the room
   (0x630e40 -> 0x620ae0). Car Select supplies its own preview. */
int fem_uses_main_preview(FemScreen screen) {
    return screen == FEM_SCR_MAIN || screen == FEM_SCR_CAREER ||
           screen == FEM_SCR_QR_MODE || screen == FEM_SCR_QR_TRACK || screen == FEM_SCR_QR_OPTIONS ||
           screen == FEM_SCR_OPTIONS || screen == FEM_SCR_PROFILE;
}

int fem_uses_showroom(const FeMenu *m) {
    FemScreen screen = fem_screen(m);
    const CrUniqueChoice *choice = award_choice(m);
    return fem_uses_main_preview(screen) || screen == FEM_SCR_QR_CAR ||
           screen == FEM_SCR_CAREER_PAINT || screen == FEM_SCR_CAREER_VINYL ||
           screen == FEM_SCR_LAN || screen == FEM_SCR_LAN_ROOM || (choice && choice->key);
}
int fem_in_career_shop(const FeMenu *m) {
    FemScreen s = fem_screen(m);
    return s == FEM_SCR_CAREER_PAINT || s == FEM_SCR_CAREER_VINYL ||
           s == FEM_SCR_CAREER_PERF || s == FEM_SCR_CRIB || s == FEM_SCR_CRIB_REWARDS ||
           (s == FEM_SCR_GARAGE && m->career_garage);
}
/* The title/loading picture is a backdrop only where no scene is shown. */
int fem_wants_picture(const FeMenu *m) {
    FemScreen s = fem_screen(m);
    if (s == FEM_SCR_NONE || s == FEM_SCR_TITLE) return 0;   /* the title package is its own picture */
    if (s == FEM_SCR_LOADING) return 1;
    if (fem_uses_showroom(m) || s == FEM_SCR_QR_CAR || s == FEM_SCR_CAREER || s == FEM_SCR_GARAGE ||
        s == FEM_SCR_CAREER_LOT || s == FEM_SCR_CAREER_PAINT || s == FEM_SCR_CAREER_PERF ||
        s == FEM_SCR_CAREER_VINYL || s == FEM_SCR_AWARD) return 0;
    return 1;
}
int fem_showroom_car_ready(const FeMenu *m, const char *car) {
    FemScreen s = fem_screen(m);
    return s != FEM_SCR_QR_CAR ||
        (m->choice.ncars && !strcmp(m->choice.cat->car[m->choice.car_index].name, car));
}
void fem_set_showroom(FeMenu *m, int drawn) { if (m) m->showroom_drawn = drawn; }
FemScreen fem_screen(const FeMenu *m) { return m && m->open ? m->screen : FEM_SCR_NONE; }

void fem_set_current(FeMenu *m, const char *car, const char *track) {
    if (!m) return;
    if (car) {
        snprintf(m->cur_car, sizeof m->cur_car, "%s", car);
        if(m->screen!=FEM_SCR_QR_CAR && m->cat)for(int i=0;i<m->cat->ncar;i++)
            if(!strcmp(car,m->cat->car[i].name))m->choice.car_index=i;
    }
    if (track) snprintf(m->cur_track, sizeof m->cur_track, "%s", track);
}
void fem_set_loading(FeMenu *m, int event_id) {
    if (!m) return;
    m->loading_event = event_id;
    fem_open(m, FEM_SCR_LOADING);
}

void fem_show_error(FeMenu *m, const char *message) {
    if (!m) return;
    fem_open(m, FEM_SCR_QR_TRACK);
    snprintf(m->status, sizeof m->status, "%s", message ? message : "launch failed");
}

int fem_lot_confirming(const FeMenu *m) {
    return fem_screen(m) == FEM_SCR_CAREER_LOT && m->lot.purchase.open;
}

const char *fem_preview_car(const FeMenu *m) {
    if(m && m->open && m->screen==FEM_SCR_CAREER_LOT)return m->locked ? "" : m->lot.preview;
    return m && m->screen==FEM_SCR_QR_CAR ? m->choice.preview : "";
}
int fem_visual_available(const FeMenu *m) { return m && m->open && m->visual && m->compatible && m->gl; }
const char *fem_status(const FeMenu *m) {
    if(!m)return "front-end menu allocation unavailable";
    if(m->status[0])return m->status;
    if(m->screen==FEM_SCR_OPTIONS && m->options.last_write_status!=ST_OK)return "options: graphics settings could not be persisted";
    if((m->screen==FEM_SCR_PROFILE || m->screen==FEM_SCR_OPTIONS) && m->profile && m->profile->status[0])return m->profile->status;
    if(m->screen==FEM_SCR_GARAGE)return feg_status(m->garage);
    if(m->screen==FEM_SCR_QR_TRACK)return m->choice.track_status;
    if(m->screen==FEM_SCR_QR_CAR)return m->choice.car_status;
    if(m->screen==FEM_SCR_CAREER_LOT)return m->lot.status;
    if(m->screen==FEM_SCR_CAREER_PAINT)return m->paint.status;
    if(m->screen==FEM_SCR_CAREER_VINYL)return m->vinyl.status;
    if(m->screen==FEM_SCR_CAREER_PERF)return m->perf.status;
    return m->status;
}

/* ---- input ------------------------------------------------------------------------------------- */

/* [inferred] Platform adaptation: a release-inside Back target in 640x480 space.
 * Use the same retail pill kit as pause, kept below the screen content. */
static int back_hit(float x, float y) { return x >= 24 && x <= 170 && y >= 440 && y <= 472; }
static int qr_has_bar(const FeMenu *m) {
    return (m->screen==FEM_SCR_QR_CAR || m->screen==FEM_SCR_QR_MODE || m->screen==FEM_SCR_QR_TRACK || m->screen==FEM_SCR_QR_OPTIONS) && m->help.loaded;
}
static int choice_hit(FeMenu *m,float x,float y,int select_row) {
    if(((m->screen==FEM_SCR_QR_CAR && !m->choice.owned_filter) || m->screen==FEM_SCR_CAREER_VINYL ||
        m->screen==FEM_SCR_CAREER_PAINT) && m->visual) {
        static const uint32_t arrow[]={0xcf6f0439u,0xaba93d3fu};
        for(int i=0;i<2;i++) {int n=ug_scene_find_name(&m->scr.scene,arrow[i]);
            if(n>=0 && !m->scr.scene.nodes[n].app_hidden && fabsf(x-320-m->scr.scene.nodes[n].we)<=14 &&
               fabsf(y-240-m->scr.scene.nodes[n].wf)<=14)
                return m->screen!=FEM_SCR_QR_CAR?(i?FVT_IN_NEXT_TAB:FVT_IN_PREV_TAB):i?6:5;
        }
    }
    if(m->visual && !strcmp(m->scr.name,"UI_Paint.fng") && x>=336 && x<=620 && y>=380 && y<=428) {
        /* The palette's swatches in reading order, 14 by 13 units apart. */
        int best=-1,rank=0;float reach=7.5f;
        for(int i=0;i<m->scr.scene.n;i++) {
            const UgNode *n=&m->scr.scene.nodes[i];
            if(n->obj->parent_guid!=0x000df227u || n->obj->size[0]!=16 || n->app_hidden)continue;
            float away=fmaxf(fabsf(x-320-n->we),fabsf(y-240-n->wf));
            if(away<=reach){reach=away;best=i;}
        }
        if(best<0)return 0;
        const UgNode *hit=&m->scr.scene.nodes[best];
        for(int i=0;i<m->scr.scene.n;i++) {
            const UgNode *n=&m->scr.scene.nodes[i];
            if(n->obj->parent_guid!=0x000df227u || n->obj->size[0]!=16)continue;
            if(n->wf<hit->wf-1 || (fabsf(n->wf-hit->wf)<=1 && n->we<hit->we-1))rank++;
        }
        int vinyl=m->screen==FEM_SCR_CAREER_VINYL;
        /* The first tap chooses the colour, a tap on the chosen one accepts it. */
        if(select_row)return (vinyl?fvt_pick(&m->vinyl,rank):fpt_pick(&m->paint,rank))==1?FES_IN_ACCEPT:0;
        return rank==(vinyl?m->vinyl.colour_sel[m->vinyl.channel]:m->paint.sel)?FES_IN_ACCEPT:0;
    }
    if (m->screen == FEM_SCR_CAREER_LOT && m->help.loaded &&
        x >= 471 && x <= 615 && y > 455 && y <= 478) return 0;
    if (qr_has_bar(m) && y >= 431) {
        if (y <= 455) {
            if (m->screen == FEM_SCR_QR_CAR && m->choice.customize && m->choice.car_filter==FEM_CAR_CUSTOM && x >= 176 && x <= 320) return FEM_IN_DELETE;
            if (m->screen == FEM_SCR_QR_CAR && !m->choice.customize && !m->choice.split && !m->lan_step && x >= 176 && x <= 320) return FEM_IN_CUSTOMIZE;
            if (x >= 324 && x <= 468) return FES_IN_BACK;
            if (x >= 471 && x <= 615) return FES_IN_ACCEPT;
        } else if (y <= 478 && x >= 471 && x <= 615 && m->allow_quit) {
            return FEM_IN_QUIT;
        }
        return 0;
    }
    if (m->screen == FEM_SCR_LAN || m->screen == FEM_SCR_LAN_ROOM) return select_row ? fln_tap(&m->lan, x - 320, y - 240) : m->pressed;
    if (m->screen == FEM_SCR_AWARD) {
        if (m->award_page == CR_AWARD_CONFIRM) {
            /* The authored Accept and Decline row is centred at y = 157. */
            if (y < 380 || y > 414) return 0;
            return x < 320 ? FES_IN_ACCEPT : FES_IN_BACK;
        }
        if (m->award_page == CR_AWARD_CHOOSE)
            return x < 180 ? FES_IN_LEFT : x > 460 ? FES_IN_RIGHT : FES_IN_ACCEPT;
        return FES_IN_ACCEPT;
    }
    if(m->screen==FEM_SCR_SPONSOR && m->sponsor.page) {
        /* The vertical rail lies inside the generic Accept area. Resolve it
         * first on both press and release so a scroll cannot sign a contract. */
        if(!m->visual || !m->scr.loaded)return 0;
        UgScene *scene=&m->scr.scene;
        int a=ug_scene_find_name(scene,ug_hash_upper("SideScroll_Arrow_1"));
        int b=ug_scene_find_name(scene,ug_hash_upper("SideScroll_Arrow_2"));
        if(a>=0 && b>=0) {
            const UgNode *top=&scene->nodes[a],*bottom=&scene->nodes[b];
            if(top->wf>bottom->wf){const UgNode *swap=top;top=bottom;bottom=swap;}
            float dx=x-320,dy=y-240;
            if(dx>=fminf(top->we,bottom->we)-16 && dx<=fmaxf(top->we,bottom->we)+16 &&
               dy>=top->wf-16 && dy<=bottom->wf+16) {
                if(!top->app_hidden && fabsf(dy-top->wf)<=16)return 5;
                if(!bottom->app_hidden && fabsf(dy-bottom->wf)<=16)return 6;
                return 0;
            }
        }
    }
    if(m->screen==FEM_SCR_SPONSOR && m->sponsor.page!=1) {
        /* The popup's authored Select lies to the right of the choice-page browse zone. */
        if(m->sponsor.page==0 && x>=380 && x<=465 && y>=285 && y<=320)return FES_IN_BACK;
        return FES_IN_ACCEPT;
    }
    if(m->screen==FEM_SCR_SMS) {
        if(fe_sms_showing(&m->sms)) {
            if(fabsf(y-240-SMS_PILL_Y)<=13) {
                if(fabsf(x-320-SMS_CONTINUE_X)<=72)return FES_IN_ACCEPT;
                if(fabsf(x-320-SMS_BACK_X)<=72)return FES_IN_BACK;
            }
            /* [data] the package's arrow nodes at (271,-106) and (271,169) */
            if(fabsf(x-591)<=20 && fabsf(y-134)<=20)return 5;
            if(fabsf(x-591)<=20 && fabsf(y-409)<=20)return 6;
            return 0;
        }
        for(int i=0;i<m->scr.scene.n;i++) {
            const UgNode *node=&m->scr.scene.nodes[i];
            if(node->app_hidden || !node->text_override ||
               (node->obj->name_hash!=0x9a3674c8u &&
                (node->obj->name_hash<0x0c6e4198u || node->obj->name_hash>0x0c6e41a0u)))continue;
            if(x>=40 && x<=600 && fabsf(y-240-node->wf)<=14) {
                for(int row=0;row<m->sms.n;row++)
                    if(node->text_override==m->sms.item[row].subject || node->text_override==m->sms.item[row].name) {
                        if(select_row)m->sms.sel=row;
                        return FES_IN_ACCEPT;
                    }
            }
        }
        return x<180?FES_IN_LEFT:x>460?FES_IN_RIGHT:FES_IN_ACCEPT;
    }
    if(m->screen==FEM_SCR_QR_OPTIONS)for(int row=0;row<fet_row_count(&m->choice);row++) {
        if(!fet_row_enabled(&m->choice,row))continue;
        float top=gl_row_top(&m->choice.list.anchors,row);
        if(y-240>=top-12 && y-240<=top+28) {
            if(select_row)m->choice.option=row;
            return x<440?FES_IN_LEFT:FES_IN_RIGHT;
        }
    }
    if(((m->screen==FEM_SCR_GARAGE && feg_side_list(m->garage)) ||
        (m->screen==FEM_SCR_CAREER_VINYL && m->vinyl.page==FVT_PAGE_DESIGN)) && x>=16 && x<=76 && y>=160 && y<=420)
        return fabsf(y-288)<=16?FES_IN_ACCEPT:y<288?5:6;           /* the side list of the parts page */
    return x<180?FES_IN_LEFT:x>460?FES_IN_RIGHT:FES_IN_ACCEPT;
}
/* [inferred] The authored Select Event caption is a touch Accept target. */
/* Main menu: the retail PC help-bar pills replace the touch Back (package centres x 223, y 203/226,
 * 144x24; +320/+240 into 640x480). Continue = Accept, Quit Game = Back (the main-menu quit flow). */
static void fem_ask_quit(FeMenu *m);
/* [data] Button words of the exe's screen table (name, factory, id, mask; 0x7f8638 region), read by the
 * screen base constructor 0x551de0 and shown by 0x54e6e0. A screen whose word is 0 leaves the bar
 * as it is (0x551f43), hence the status pages and the magazine view carry their parent's. */
static unsigned bar_mask(const FeMenu *m) {
    static const struct { const char *package; unsigned mask; } table[]={
        {"UI_SMS_Mailbox.fng",0x1a500}, {"UI_CareerWorldMap.fng",0x8401}, {"UI_InGame_WorldMap.fng",0x18400}, {"UI_ProfileManager.fng",0x405},
        {"PC_OL_Lobby.fng",0x405}, {"PC_OL_GameRoom.fng",0x405},
        {"UI_OptionsMain.fng",0x405}, {"UI_Options.fng",0x401}, {"UI_PC_Customize_Options.fng",0x401},
        {"UI_Options_PC_Controller.fng",0xc01}, {"EA_Trax_Jukebox.fng",0x401}, {"Credits.fng",0x401}, {"UI_CareerCrib.fng",0x405}, {"UI_CribRewardOptionsMain.fng",0x405},
        {"UI_Status_Master.fng",0x18400}, {"UI_Status_Career.fng",0x18400}, {"UI_Status_Region.fng",0x18400},
        {"UI_Status_DVD.fng",0x18400}, {"UI_MagazineSelect.fng",0x405}, {"UI_MagazineView.fng",0x405},
        {"UI_RewardsSponsor.fng",0x401}, {"UI_SponsorPopup.fng",0x400}, {"UI_Sponsorship_new.fng",0x400},
        {"UI_ChooseCustomizeCategory.fng",0x405}, {"UI_ChoosePaintCategory.fng",0x605}, {"UI_Paint.fng",0x405},
        {"UI_ChoosePerformanceCategory.fng",0x405}, {"UI_ChoosePerformancePackage.fng",0x441},
        {"UI_BuyPerformanceParts.fng",0x409}, {"UI_ChooseVinylLayer.fng",0x405}, {"UI_GenericParts_Browser.fng",0x405},
        {"UI_DecalMain.fng",0x405}, {"UI_ChooseCustomHUD.fng",0x405}, {"UI_ChooseRimBrand.fng",0x405},
        {"UI_Rims_Browser.fng",0x405}, {"UI_ChooseSpinner.fng",0x405}, {"UI_ChooseUniquePart.fng",0x409},
        {"UI_CustomNeonMain.fng",0x405}, {"UI_ICEMAIN.fng",0x405},
    };
    if(!m->visual || !m->scr.loaded || (m->screen==FEM_SCR_PROFILE && m->editing) || m->screen==FEM_SCR_AWARD)return 0;
    for(size_t i=0;i<sizeof table/sizeof *table;i++)if(!strcmp(m->scr.name,table[i].package))
        /* The map offers GPS alongside Back. */
        return table[i].mask | (m->screen==FEM_SCR_WORLD_MAP ?
            (m->map_guidance ? GV_BAR_DEACTIVATE_GPS : GV_BAR_ACTIVATE_GPS) : 0u);
    return 0;
}
/* UI_Menu_Asset_Reputation: whole stars in the number, the fraction in the bar. The bar, number and star turn
 * green when the part on show raises the rating and orange when it lowers it (0x54b000, 0x540e90). */
static int shop_rating(const FeMenu *m,float *fitted,float *shown) {
    if(m->screen==FEM_SCR_GARAGE)return feg_rating(m->garage,fitted,shown);
    const FePaintColor *paint=m->screen==FEM_SCR_CAREER_PAINT?fpt_selected(&m->paint):NULL;
    const FeVinylDesign *vinyl=m->screen==FEM_SCR_CAREER_VINYL?fvt_selected(&m->vinyl):NULL;
    if(!m->visual_state || !m->visual_data || (!paint && !vinyl))return 0;
    int now=cr_visual_points(m->visual_state,m->visual_data);
    int slot=paint?cr_paint_slot(paint->paint.group):-1;
    int with=vinyl?cr_visual_points_vinyl(m->visual_state,m->visual_data,m->vinyl.shop.layer,vinyl->token,vinyl->full):
        slot>=0 && paint->paint.group!=CD_PAINT_VINYL?cr_visual_points_paint(m->visual_state,m->visual_data,slot,paint->paint.key):now;
    *fitted=(float)now/CR_STAR_POINTS;*shown=(float)with/CR_STAR_POINTS;
    return 1;
}
static void rating_draw(FeMenu *m,UgCanvas *cv) {
    float fitted,shown;
    if(!m->visual || !shop_rating(m,&fitted,&shown))return;
    GvScreen *s=&m->rating;
    if(!m->rating_tried) {
        m->rating_tried=1;
        if(!gv_screen_load(s,&m->assets,"UI_Menu_Asset_Reputation.fng"))fprintf(stderr,"fem: rating bar: %s\n",s->status);
    }
    if(!s->loaded)return;
    UgScene *sc=&s->scene;
    int base=ug_scene_find_name(sc,ug_hash_upper("vr_base")),fill=ug_scene_find_name(sc,ug_hash_upper("vr_handle"));
    int tab=ug_scene_find_name(sc,ug_hash_upper("vr_slider")),number=ug_scene_find_name(sc,0x171d00cbu);
    int star=ug_scene_find_name(sc,0x6ec2f0deu);
    if(base<0 || fill<0 || tab<0 || number<0 || star<0)return;
    gv_set_hidden(s,ug_hash_upper("vr_beg"),1);
    gv_set_hidden(s,ug_hash_upper("vr_end"),1);
    snprintf(m->rating_text,sizeof m->rating_text,"%.2f",shown);
    sc->nodes[number].text_override=m->rating_text;
    const UgFngObject *track=sc->nodes[base].obj;
    float part=shown-floorf(shown),length=track->size[0]-88,bottom=track->pos[1]+length*.5f,reach=part*length*.95f;
    float size[2]={sc->nodes[fill].obj->size[0],reach};
    size[0]=reach;size[1]=sc->nodes[fill].obj->size[1];     /* authored a quarter turn round */
    float y=bottom-reach*.5f-7,tab_y=bottom-reach-(part>0?7:0);
    float tint[3]={202,244,138};
    if(shown>fitted){tint[0]=128;tint[1]=255;tint[2]=0;}
    else if(shown<fitted){tint[0]=207;tint[1]=128;tint[2]=48;}
    ug_scene_app_write(sc,fill,UG_P_SIZE,2,size);
    ug_scene_app_write(sc,fill,UG_P_POS+1,1,&y);
    ug_scene_app_write(sc,tab,UG_P_POS+1,1,&tab_y);
    const int coloured[]={fill,number,star};
    for(int i=0;i<3;i++)ug_scene_app_write(sc,coloured[i],UG_P_COLOR,3,tint);
    gv_screen_update(s,m->rating_ms);m->rating_ms=0;
    gv_screen_draw(s,&m->ui,cv);
}
/* Draws the current screen's bar and records its pills for the pointer. */
static int bar_draw(FeMenu *m,UgCanvas *cv,const UgAssets *assets) {
    unsigned mask=bar_mask(m);
    if(!mask)return 0;
    int ingame=assets==&m->sms_assets;
    GvScreen *bar=ingame?&m->help_sms:&m->help;
    int *tried=ingame?&m->help_sms_tried:&m->help_tried;
    if(!*tried) {
        *tried=1;
        if(!gv_screen_load(bar,assets,"UI_PC_Help_Bar.fng"))fprintf(stderr,"fem: help bar: %s\n",bar->status);
        else bar->scene.hide_hint_text=0;
    }
    if(!bar->loaded)return 0;
    /* Only what the menu can act on: no cancel-changes pill, Delete only for a listed message. */
    unsigned shown=GV_BAR_RESET_KEYS|GV_BAR_CONTINUE|GV_BAR_PART|GV_BAR_PACKAGE|GV_BAR_READ|GV_BAR_BACK|GV_BAR_ACTIVATE_GPS|GV_BAR_DEACTIVATE_GPS|(m->allow_quit?GV_BAR_QUIT:0u)|
        (m->screen==FEM_SCR_SMS && m->sms.n && m->sms_delete && !fe_sms_showing(&m->sms)?GV_BAR_DELETE:0u);
    const char *name=NULL;
    if(!(mask&GV_BAR_NO_PANEL))
        name=(m->profile && m->profile->valid && m->profile->current>=0 && m->profile->current<m->profile->count)?
            m->profile->names[m->profile->current]:gv_text(assets,0xcf4f80c2u,"No Profile");
    /* The career's shops show the money where other pages show the player's name (0x566574). */
    const char *cash=NULL;
    if(name && m->visual_state && ((m->screen==FEM_SCR_GARAGE && m->career_garage) ||
                                   m->screen==FEM_SCR_CAREER_PAINT || m->screen==FEM_SCR_CAREER_VINYL)) {
        snprintf(m->shop_cash,sizeof m->shop_cash,"$%lld",(long long)m->visual_state->bank);
        cash=m->shop_cash;name=NULL;
    }
    gv_helpbar_mask(bar,assets,mask,shown,name,cash);
    if(!m->map_confirm.open)gv_helpbar_hover(bar,m->mouse_x-320,m->mouse_y-240);
    gv_screen_update(bar,0);
    if(!gv_screen_draw(bar,&m->ui,cv))return 0;
    m->bar_n=gv_helpbar_pills(bar,mask,shown,m->bar_bit,m->bar_x,m->bar_y);
    return m->bar_n>0;
}
int fem_bar_point(const FeMenu *m,unsigned bit,float *x,float *y) {
    for(int i=0;m && i<m->bar_n;i++)if(m->bar_bit[i]==bit){*x=320+m->bar_x[i];*y=240+m->bar_y[i];return 1;}
    return 0;
}
/* The pill under (x,y) in 640x480, as its button bit; 0 for none. */
static int bar_at(const FeMenu *m,float x,float y) {
    for(int i=0;i<m->bar_n;i++)
        if(fabsf(x-320-m->bar_x[i])<=72 && fabsf(y-240-m->bar_y[i])<=11.5f)return (int)m->bar_bit[i];
    return 0;
}
static int main_continue_hit(float x,float y){ return x>=471 && x<=615 && y>=431 && y<=455; }
static int main_quit_hit(float x,float y){ return x>=471 && x<=615 && y>=454 && y<=478; }
static int pc_back_hit(float x,float y){ return x>=324 && x<=468 && y>=431 && y<=455; }
static int uses_helpbar(const FeMenu *m){ return (m->screen==FEM_SCR_MAIN || m->screen==FEM_SCR_QR_MODE || m->screen==FEM_SCR_CAREER || m->screen==FEM_SCR_CAREER_LOT) && m->help.loaded; }
static int screen_back_hit(const FeMenu *m,float x,float y) {
    if(m->screen==FEM_SCR_MAIN && m->help.loaded)return m->allow_quit && main_quit_hit(x,y);
    if((m->screen==FEM_SCR_CAREER || m->screen==FEM_SCR_CAREER_LOT || m->screen==FEM_SCR_QR_MODE) && m->help.loaded)return pc_back_hit(x,y);
    if(qr_has_bar(m) || m->bar_n)return 0;
    if(m->screen==FEM_SCR_SMS && m->visual && fe_sms_showing(&m->sms))return 0;
    return back_hit(x,y);
}
static int map_accept_hit(float x,float y) { return x>=180 && x<=430 && y>=430 && y<=472; }
static void pointer_press(FeMenu *m, float x, float y) {
    m->bar_down = m->locked ? 0 : bar_at(m,x,y);
    if (m->bar_down) { m->quit_pressed = m->back_pressed = m->accept_pressed = 0; m->pressed = 0; return; }
    m->quit_pressed = !m->locked && m->allow_quit &&
                      (m->screen == FEM_SCR_CAREER || m->screen == FEM_SCR_CAREER_LOT || m->screen == FEM_SCR_QR_MODE) &&
                      m->help.loaded && main_quit_hit(x,y) && !main_continue_hit(x,y);
    if (m->quit_pressed) return;
    m->back_pressed = !m->locked && screen_back_hit(m, x, y);
    if (m->back_pressed) return;
    m->accept_pressed = !m->locked && uses_helpbar(m) && main_continue_hit(x, y);
    if (m->accept_pressed) return;
    if(m->screen==FEM_SCR_WORLD_MAP) {
        m->map_pressed=map_accept_hit(x,y)?-2:m->visual?fwm_hit(&m->world_map,x-320,y-240,12): -1;
        return;
    }
    if(!is_logic_screen(m)) {
        m->pressed=choice_hit(m,x,y,1);return;
    }
    if (m->locked) return;
    if (x < 0 || x >= 640 || y < 0 || y >= 480) return;
    fes_pointer_press(&m->fes, x - 320, y - 240);
}
static void pointer_release(FeMenu *m, float x, float y) {
    if (m->bar_down) {
        int bit = m->bar_down;
        m->bar_down = 0;
        if (m->locked || bar_at(m,x,y) != bit) return;
        if (bit == GV_BAR_QUIT) { if (!fem_lot_confirming(m)) fem_ask_quit(m); }
        else menu_input(m, bit == GV_BAR_BACK ? FES_IN_BACK : bit == GV_BAR_DELETE ? FEM_IN_DELETE : FES_IN_ACCEPT);
        return;
    }
    if (m->quit_pressed) {
        m->quit_pressed = 0;
        if (!m->locked && main_quit_hit(x,y) && !main_continue_hit(x,y)) m->pending_input = FEM_IN_QUIT;
        return;
    }
    int back = m->back_pressed && screen_back_hit(m, x, y);
    int accept = m->accept_pressed && main_continue_hit(x, y);
    int was_accept = m->accept_pressed;
    m->back_pressed = 0; m->accept_pressed = 0;
    if (back && !m->locked) { menu_input(m,FES_IN_BACK); return; }
    if (accept && !m->locked) { menu_input(m,FES_IN_ACCEPT); return; }
    if (was_accept) return;
    if(m->screen==FEM_SCR_WORLD_MAP) {
        if(!m->locked && m->map_pressed==-2 && map_accept_hit(x,y))menu_input(m,FES_IN_ACCEPT);
        else {
            int hit=m->visual?fwm_hit(&m->world_map,x-320,y-240,12): -1;
            if(!m->locked && hit>=0 && hit==m->map_pressed)
                fwm_touch_select(&m->world_map,x-320,y-240,12);
        }
        m->map_pressed=-1;
        return;
    }
    if(!is_logic_screen(m)) {
        int hit=choice_hit(m,x,y,0);
        if(m->pressed==hit)menu_input(m,hit);
        m->pressed=0;return;
    }
    if (m->locked || !is_logic_screen(m)) return;
    int armed = m->fes.ptr.armed, exiting = m->fes.exiting;
    fes_pointer_release(&m->fes, x - 320, y - 240);
    if (armed && !exiting && gc_slot_hit(&m->fes.car, x - 320, y - 240))
        gv_nav_notify(m->fes.exiting ? GV_NAV_ACCEPT : GV_NAV_ERROR);
}

static void edit_append(FeMenu *m,const char *text) {
    size_t have=strlen(m->edit_name),add=strlen(text);
    if(have+add<=(m->lan_text?(m->lan_text>=4?LAN_CHAT-1:12):ST_NAME_MAX) && (!m->lan_text || lan_text_valid(text,LAN_CHAT-1))){memcpy(m->edit_name+have,text,add+1);m->delete_confirm=0;if(m->profile)m->profile->status[0]=0;}
}
static void edit_backspace(FeMenu *m) {
    size_t n=strlen(m->edit_name);if(n){do{n--;}while(n && ((unsigned char)m->edit_name[n]&0xc0)==0x80);m->edit_name[n]=0;}m->delete_confirm=0;
}
static int prof_del_open(FeMenu *m) {
    if (!m->prof_del_run) return 0;
    /* [data] The retail question names the active profile; edit_name only carries
     * a typed name on the keyboard-page path, where a delete is not possible. */
    const char *name = m->profile->value.name;
    if (!name[0]) return 0;
    /* [fix AT2] dialog_bind binds the message node through gv_text(key, message), which prefers
     * the loaded language table over spec.message - so the retail string (key 0x2c8ec31d, whose
     * English text carries a literal "%s") shadowed the substituted fallback and the question
     * showed "...profile named %s?" (Task AT2). The table entry itself carries the literal, so it
     * is never shown raw: the substitution happens here on the string the view will actually draw
     * - take the table text when present and replace the first "%s" with the name, which keeps
     * every other language's wording - and the spec binds with message_key 0, because a caller
     * cannot pre-substitute what gv_text resolves ahead of the fallback. */
    const char *base = gv_text(&m->assets, 0x2c8ec31du,
                               "Are you sure you want to delete^the profile named %s?");
    const char *mark = strstr(base, "%s");
    if (mark) {
        size_t pre = (size_t)(mark - base);
        if (pre > sizeof m->delete_message - 1) pre = sizeof m->delete_message - 1;
        memcpy(m->delete_message, base, pre);
        snprintf(m->delete_message + pre, sizeof m->delete_message - pre, "%s?", name);
    } else {
        snprintf(m->delete_message, sizeof m->delete_message, "%s", base);
    }
    GdSpec spec;
    gd_spec(&spec, GD_DELETE_PROFILE, NULL);
    spec.message = m->delete_message;
    spec.message_key = 0;   /* the message is already substituted; the table entry carries a literal %s */
    gd_open(&m->prof_del, &spec);
    m->prof_del_click = 0;             /* the list press that opened the question is over; a new click may answer the sheet */
    m->prof_del_answer = GD_RES_NONE;  /* a fresh question */
    m->locked = 1;                       /* the dialog owns input until the question is answered */
    return 1;
}
/* The result of a profile write on the save manager's own sheet: Save complete / Unable to save, Continue
 * (0x6fd031-0x6fd072). An automatic save says nothing when it worked. */
static void save_result(FeMenu *m, int ok, int automatic) {
    if (ok && automatic) return;
    if (!ok) fprintf(stderr, "fem: the profile could not be saved\n");
    m->crib_save = (FeCribSave){.page = FCS_RESULT, .success = ok};
    fcsv_open(&m->crib_save_v, &m->assets, m->profile->value.name);
    if (m->visual && !m->crib_save_v.scr.loaded) { fcsv_close(&m->crib_save_v); m->crib_save.page = FCS_CLOSED; return; }
    m->crib_save_open = 1;                   /* owns input until Continue */
    fcsv_sync(&m->crib_save_v, &m->assets, &m->crib_save, 0);
}
/* Entering the options hub: what its Back compares with (0x4aece0-0x4aed20). */
static void options_entered(FeMenu *m) {
    m->options_entry_valid = m->profile && m->profile->valid;
    if (!m->options_entry_valid) return;
    st_profile_pack_payload(&m->profile->value, m->options_entry);
    m->options_entry_mode = st_save_mode(&m->profile->value);
}
/* Leaving it (0x4b6010): Off never saves; otherwise a changed profile or save setting is saved, after a question unless Autosave
 * is on. Runs on the main menu, over which the question stands. */
static void options_left(FeMenu *m) {
    uint8_t now[ST_PAYLOAD_SIZE];
    if (!m->options_entry_valid || !m->profile || !m->profile->valid) return;
    m->options_entry_valid = 0;
    st_profile_pack_payload(&m->profile->value, now);
    int mode = st_save_mode(&m->profile->value), changed = memcmp(now, m->options_entry, sizeof now) != 0;
    if (!changed && (mode == ST_SAVE_OFF || (mode != ST_SAVE_OFF) == (m->options_entry_mode != ST_SAVE_OFF))) return;
    m->profile->unsaved = 1;                 /* until a save succeeds */
    if (mode == ST_SAVE_OFF) return;
    if (mode == ST_SAVE_AUTOSAVE) { save_result(m, fep_save(m->profile) == ST_OK, 1); return; }
    if (!m->profile->value.name[0]) return;  /* no named profile: the operation ends (0x4f35fc) */
    GdSpec spec;
    gv_save_question(&spec, &m->assets, m->profile->value.name, m->delete_message, sizeof m->delete_message);
    gd_open(&m->prof_del, &spec);
    m->save_ask = 1; m->prof_del_click = 0; m->locked = 1;
}
static void customize_delete(FeMenu *m) {
    if(!m->cat || m->choice.car_index<0 || m->choice.car_index>=m->cat->ncar)return;
    int index=m->choice.car_index;const char *car=m->cat->car[index].name;int rc;
    if(!m->profile || !m->profile->valid) {
        uint8_t *next=NULL;size_t len=0;
        rc=m->session_garage ? garage_store_remove(m->session_garage,m->session_garage_len,car,&next,&len) : ST_E_NOTFOUND;
        if(rc==ST_OK){free(m->session_garage);m->session_garage=next;m->session_garage_len=len;}
    } else rc=garage_remove(m->profile->root,m->profile->value.name,car);
    if(rc!=ST_OK){snprintf(m->status,sizeof m->status,"Could not delete customized car (%d)",rc);return;}
    m->choice.custom_cars[index]=0;
    if(!fec_filter(&m->choice,FEM_CAR_CUSTOM))fec_filter(&m->choice,FEM_CAR_STOCK);
    m->car_setup=m->choice.car_filter;m->car_reload=1;
}
static FemRequest prof_del_poll(FeMenu *m) {
    FemRequest req;
    memset(&req, 0, sizeof req);
    /* [data] gd_update delivers an answer by setting `delivered` on the very
     * frame it clears `open`/`closing`, so gd_poll must run only on that frame:
     * while the sheet is up it drains nothing, and after it the answer is gone. */
    if (m->prof_del.open || m->prof_del.closing) return req;
    GdResult r = gd_poll(&m->prof_del);
    if (r == GD_RES_NONE) return req;
    if (m->save_ask) {           /* Yes saves; No and Back keep the changes for this session */
        int ask = m->save_ask;
        m->save_ask = 0; gv_dialog_close(&m->prof_del_v);
        m->locked = 0; m->pressed = 0; m->back_pressed = 0;
        if (ask == 2 && r == GD_RES_FIRST) { lan_search(m->lan.net, LAN_PORT); fem_open(m, FEM_SCR_LAN); }
        if (ask == 4 && r == GD_RES_SECOND) lan_text_open(m,5,FEM_SCR_LAN_ROOM);
        if (ask == 4 && r == GD_RES_FIRST) lan_kick(m->lan.net, m->lan.kick_slot, m->lan.kick_id);
        if (ask == 5 && r == GD_RES_FIRST) lan_edit_event(m);
        if (ask == FLN_ROOM_OPTIONS && r == GD_RES_FIRST) lan_edit_event(m);
        if (ask == FLN_ROOM_OPTIONS && r == GD_RES_SECOND) lan_pin_sheet(m, 1);
        if (ask == FLN_COMPARE_PIN) {
            if (r != GD_RES_FIRST || lan_state(m->lan.net) != LAN_JOINING ||
                lan_join_step(m->lan.net) != LAN_COMPARE || !lan_confirm_pin(m->lan.net,m->lan_pin)) {
                lan_search(m->lan.net,LAN_PORT); fem_open(m,FEM_SCR_LAN);
            }
            memset(m->lan_pin,0,sizeof m->lan_pin);
        }
        if (ask == 1 && r == GD_RES_FIRST) save_result(m, fep_save(m->profile) == ST_OK, 0);
        if (ask == 6 && r == GD_RES_FIRST) customize_delete(m);
        return req;
    }
    m->prof_del_answer = r;      /* the last answer, for fem_profile_delete_answer */
    /* The exit has completed and the answer is in hand: drop the view and hand
     * input back to the list (a No/Cancel answer lands right back on it). */
    gv_dialog_close(&m->prof_del_v);
    m->locked = 0;
    m->pressed = 0; m->back_pressed = 0;   /* the answering click's release must find a clean list */
    char name[ST_NAME_MAX + 1];
    snprintf(name, sizeof name, "%.*s", ST_NAME_MAX, m->profile->value.name);

    /* [data] Retail Delete row semantics. The authored sheet (GenericDialog_ThreeButton.fng,
     * reports/parity/dlghelp/dump_3button.txt) binds Delete to the sheet's first button, No to the
     * second, Cancel to the third; ACCEPT maps focus 0/1/2 to FIRST/SECOND/THIRD, and Escape/Back
     * answers CANCEL (tools/dialog_retail_test.c: a click on the third button answers THIRD = the
     * Cancel row; Down then Return answers FIRST = the Delete row). Only FIRST deletes; No, Cancel
     * and CANCEL all return to the profile manager untouched. */
    if (r == GD_RES_FIRST && m->prof_del_run) {   /* the host hook performs the delete synchronously */
        snprintf(req.car, sizeof req.car, "%s", name);
        req.kind = FEM_REQ_PROFILE_DELETE;
        int rc = m->prof_del_run(m, name);

        fem_profile_delete_result(m, rc, rc == ST_OK ? NULL : "delete failed");
        return req;
    }
    if (r != GD_RES_FIRST) return req;       /* No / Cancel (row or Back): back to the profile manager */
    /* Without a host hook the request goes out and the menu waits for
     * fem_profile_delete_result, which reopens the manager; the modal state
     * (m->locked, m->prof_del_wait) stays until then. */
    req.kind = FEM_REQ_PROFILE_DELETE;
    snprintf(req.car, sizeof req.car, "%s", name);
    m->prof_del_wait = 1;
    m->locked = 1;
    return req;
}
static void edit_commit(FeMenu *m) {
    if(m->lan_text){lan_text_done(m,1);return;}
    if(!m->profile)return;
    if(m->profile_action==3 && m->prof_del_run)
        { m->editing=0;SDL_StopTextInput();if(prof_del_open(m))return; }   /* the retail question when the host can delete */
    if(m->profile_action==3 && !m->delete_confirm){m->delete_confirm=1;return;}
    int rc=m->profile_action==0?fep_new(m->profile,m->edit_name):m->profile_action==1?fep_rename(m->profile,m->edit_name):m->profile_action==2?fep_load(m->profile,m->edit_name):fep_delete(m->profile,m->edit_name);
    if(rc==ST_OK){
        m->apply_flags|=FEM_APPLY_PROFILE;
        if (m->profile_action == 0 || m->profile_action == 2 || m->profile_action == 3)
            m->apply_flags |= FEM_APPLY_PREVIEW;
        m->editing = 0;
        SDL_StopTextInput();
        if (m->boot_create_return && m->profile_action == 0) { m->boot_create_return = 0; fem_open(m, FEM_SCR_MAIN); }
        else fem_open(m, FEM_SCR_PROFILE);
    }
}
static void keyboard_activate(FeMenu *m,int key) {
    if(key<0 || key>=m->nkeys)return;
    const char *text=m->scr.scene.nodes[m->key_nodes[key]].obj->text;
    if(!strcmp(text,"DONE")){edit_commit(m);return;}
    if(!strcmp(text,"BACK")){edit_backspace(m);return;}
    if(!strcmp(text,"CAPS") || !strcmp(text,"SHIFT")){m->caps_lock=!m->caps_lock;return;}
    if(!strcmp(text,"SPACE")){edit_append(m," ");return;}
    if(strlen(text)==1){char ch[2]={text[0],0};if(m->caps_lock)ch[0]=(char)tolower((unsigned char)ch[0]);edit_append(m,ch);}
}
static void keyboard_tap(FeMenu *m, float x, float y) {
    float best=2000;int found=-1;
    for(int k=0;k<m->nkeys;k++){
        UgNode *n=&m->scr.scene.nodes[m->key_nodes[k]];float dx=x-n->we,dy=y-n->wf,d=dx*dx+dy*dy;
        if(fabsf(dx)<35 && fabsf(dy)<25 && d<best){best=d;found=k;}
    }
    if(found>=0){m->key_focus=found;keyboard_activate(m,found);}
}
/* A dialog only commits an accept/back once it begins its exit. */
static void menu_dialog_input(GuiDialog *d, GdInput in) {
    int closing = d->closing;
    gd_input(d, in);
    if (!closing && d->closing && (in == GD_IN_ACCEPT || in == GD_IN_BACK))
        gv_nav_notify(in == GD_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
}
static int menu_dialog_click(GuiDialog *d, float x, float y) {
    int closing = d->closing;
    int hit = gd_pointer_click(d, x, y);
    if (!closing && d->closing) gv_nav_notify(GV_NAV_ACCEPT);
    return hit;
}
static void advanced_event(FeMenu *m,const SDL_Event *e,SDL_Window *win) {
    int edit=m->screen==FEM_SCR_PROFILE;
    if(e->type==SDL_TEXTINPUT && edit){if(m->prof_create.closing)return;edit_append(m,e->text.text);return;}
    if (m->prof_create.open) {
        if (m->prof_create.closing) return;
        if (e->type==SDL_MOUSEBUTTONDOWN && e->button.button==SDL_BUTTON_LEFT) {
            int w=0,h=0; float x=-1,y=-1;
            if (win) SDL_GetWindowSize(win,&w,&h);
            if (w>0 && h>0) pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);
            if (x>=24 && x<170 && y>=440 && y<472) menu_dialog_input(&m->prof_create,GD_IN_BACK);   /* the sheet's Back caption, as drawn */
            return;
        }
        if (e->type==SDL_KEYDOWN && !e->key.repeat) {
            switch(e->key.keysym.sym) {
            case SDLK_BACKSPACE: edit_backspace(m); break;
            case SDLK_RETURN: case SDLK_KP_ENTER: menu_dialog_input(&m->prof_create,GD_IN_ACCEPT); break;
            case SDLK_ESCAPE: menu_dialog_input(&m->prof_create,GD_IN_BACK); break;
            default: break;
            }
        }
        return;
    }
    int input=0;
    if(e->type==SDL_KEYDOWN && !e->key.repeat) {
        if(!edit && om_controls_capturing(&m->options)){om_key_down(&m->options,(int)e->key.keysym.scancode);return;}
        if(!edit && m->options.screen==OM_SCREEN_TRAX && !m->options.exiting && e->key.keysym.scancode==SDL_SCANCODE_C) {
            ftx_grab(&m->trax); return; /* 0x56b2da: BUTTON1 toggles grab */
        }
        switch(e->key.keysym.sym){case SDLK_DELETE:if(!edit)input=OM_IN_RESET;break;case SDLK_LEFT:input=OM_IN_LEFT;break;case SDLK_RIGHT:input=OM_IN_RIGHT;break;case SDLK_UP:input=OM_IN_UP;break;case SDLK_DOWN:input=OM_IN_DOWN;break;case SDLK_RETURN:case SDLK_KP_ENTER:input=OM_IN_ACCEPT;break;case SDLK_ESCAPE:input=OM_IN_BACK;break;case SDLK_BACKSPACE:if(edit)edit_backspace(m);break;
        case SDLK_PAGEUP:case SDLK_PAGEDOWN:if(!edit && m->options.screen==OM_SCREEN_TRAX && !m->options.exiting)ftx_order(&m->trax);break;default:break;}
    } else if(e->type==SDL_CONTROLLERBUTTONDOWN) {
        if(!edit && m->options.screen==OM_SCREEN_TRAX && !m->options.exiting && e->cbutton.button==SDL_CONTROLLER_BUTTON_X) {
            ftx_grab(&m->trax); return;
        }
        switch(e->cbutton.button){case SDL_CONTROLLER_BUTTON_DPAD_LEFT:input=OM_IN_LEFT;break;case SDL_CONTROLLER_BUTTON_DPAD_RIGHT:input=OM_IN_RIGHT;break;case SDL_CONTROLLER_BUTTON_DPAD_UP:input=OM_IN_UP;break;case SDL_CONTROLLER_BUTTON_DPAD_DOWN:input=OM_IN_DOWN;break;case SDL_CONTROLLER_BUTTON_A:if(edit){keyboard_activate(m,m->key_focus);return;}input=OM_IN_ACCEPT;break;case SDL_CONTROLLER_BUTTON_START:if(edit){edit_commit(m);return;}break;case SDL_CONTROLLER_BUTTON_B:input=OM_IN_BACK;break;case SDL_CONTROLLER_BUTTON_X:if(edit)edit_backspace(m);break;case SDL_CONTROLLER_BUTTON_Y:if(!edit)input=OM_IN_RESET;break;default:break;}
        if(!edit && m->options.screen==OM_SCREEN_TRAX && !m->options.exiting &&     /* the triggers of 0x56b321 */
           (e->cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER || e->cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER))ftx_order(&m->trax);
    } else if(e->type==SDL_MOUSEWHEEL)input=e->wheel.y>0?OM_IN_UP:OM_IN_DOWN;
    else if(win && (e->type==SDL_MOUSEBUTTONDOWN || e->type==SDL_MOUSEBUTTONUP) && e->button.button==SDL_BUTTON_LEFT) {
        int w,h;float x,y;SDL_GetWindowSize(win,&w,&h);if(w<=0 || h<=0)return;
        pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);
        if(e->type==SDL_MOUSEBUTTONDOWN){
            m->bar_down=m->options.dialog.open?0:bar_at(m,x,y);
            m->back_pressed=!m->bar_n && back_hit(x,y);m->pressed=1;return;
        }
        if(!m->pressed)return;
        m->pressed=0;
        if(m->bar_down) {
            int bit=m->bar_down;m->bar_down=0;
            if(bar_at(m,x,y)!=bit)return;
            if(bit==GV_BAR_QUIT){fem_ask_quit(m);return;}
            input=bit==GV_BAR_BACK?OM_IN_BACK:bit==GV_BAR_RESET_KEYS?OM_IN_RESET:OM_IN_ACCEPT;
        }
        else if(m->back_pressed && !m->bar_n && back_hit(x,y))input=OM_IN_BACK;
        else if(!m->back_pressed) {
            x-=320;y-=240;
            if(edit) {
                keyboard_tap(m,x,y);
            } else if(m->options.dialog.open) {
                om_pointer_click(&m->options,x,y);
            } else if(m->options.screen==OM_SCREEN_HUB) {
                const UgNode *left=&m->scr.scene.nodes[m->car_v.arrow_l],*right=&m->scr.scene.nodes[m->car_v.arrow_r];
                if(fabsf(x-left->we)<28 && fabsf(y-left->wf)<28)input=OM_IN_LEFT;
                else if(fabsf(x-right->we)<28 && fabsf(y-right->wf)<28)input=OM_IN_RIGHT;
                else if(gc_slot_hit(&m->options.hub,x,y))input=OM_IN_ACCEPT;
            } else if(m->options.screen==OM_SCREEN_TRAX) {
                if(ftx_tap(&m->trax,x,y)==2)input=OM_IN_ACCEPT;
            } else if(m->options.screen==OM_SCREEN_CONTROLS) {
                om_pointer_click(&m->options,x,y);
            } else if(m->options.screen!=OM_SCREEN_CREDITS) {
                GvList *v=&m->opt_list;
                int arrows[]={v->arrow1,v->arrow2};
                for(int k=0;k<2;k++)if(arrows[k]>=0){const UgNode *n=&m->scr.scene.nodes[arrows[k]];if(fabsf(x-n->we)<22 && fabsf(y-n->wf)<22)input=k?OM_IN_DOWN:OM_IN_UP;}
                if(!input) {
                    for(int row=0;row<OM_VISIBLE_ROWS;row++){int i=m->options.list.top+row;float top=gl_row_top(&v->anchors,row);if(i<m->options.nrows && y>=top-10 && y<=top+28)m->options.list.focus=i;}
                    om_pointer_click(&m->options,x,y);
                }
            }
        }
        m->back_pressed=0;
    }
    if(!input)return;
    if(!edit && m->options.screen==OM_SCREEN_TRAX && !m->options.exiting) {
        if(input==OM_IN_UP || input==OM_IN_DOWN)ftx_move(&m->trax,input==OM_IN_UP?-1:1);
        else if(input==OM_IN_LEFT || input==OM_IN_RIGHT)ftx_mode(&m->trax,input==OM_IN_LEFT?-1:1);
        else if(input==OM_IN_ACCEPT)m->song_wanted=ftx_song(&m->trax)+1;
        else if(input==OM_IN_BACK && m->profile && ftx_commit(&m->trax,&m->profile->value))m->options.profile_requested=1;
    }
    if(!edit) {
        unsigned exit = m->options.exit_serial;
        int closing = m->options.dialog.closing;
        om_input(&m->options,(OmInput)input);
        if (input == OM_IN_BACK && (exit != m->options.exit_serial || (!closing && m->options.dialog.closing)))
            gv_nav_notify(GV_NAV_BACK);
        return;
    }
    if(input==OM_IN_BACK && m->lan_text){lan_text_done(m,0);return;}
    if(input==OM_IN_BACK){m->editing=0;SDL_StopTextInput();fem_open(m,FEM_SCR_PROFILE);}
    else if(input==OM_IN_ACCEPT)edit_commit(m);
    else if(m->nkeys){int delta=input==OM_IN_LEFT?-1:input==OM_IN_RIGHT?1:input==OM_IN_UP?-10:10;m->key_focus=(m->key_focus+delta+m->nkeys)%m->nkeys;}
}
/* Dialog input of the profile-delete question: the same routing the options dialog uses
 * (options_menu.c dialog_input_of); Up/Down walk the three rows, Left/Right do nothing. */
static GdInput prof_del_input_of(int om_in) {
    switch (om_in) {
    case OM_IN_UP: return GD_IN_UP;
    case OM_IN_DOWN: return GD_IN_DOWN;
    case OM_IN_ACCEPT: return GD_IN_ACCEPT;
    case OM_IN_BACK: return GD_IN_BACK;
    default: return GD_IN_NONE;
    }
}
void fem_event(FeMenu *m, const SDL_Event *e, SDL_Window *win) {
    if (!fem_is_open(m) || m->screen==FEM_SCR_LOADING) return;
    int portable = e->type==SDL_FINGERDOWN ||
        (e->type==SDL_MOUSEBUTTONDOWN && e->button.which==SDL_TOUCH_MOUSEID) ||
        (e->type==SDL_MOUSEMOTION && e->motion.which==SDL_TOUCH_MOUSEID) ||
        e->type==SDL_CONTROLLERBUTTONDOWN ||
        (e->type==SDL_CONTROLLERAXISMOTION && abs(e->caxis.value)>16000); /* [assumed] intentional stick threshold */
    if (portable) m->name_keyboard_page=1;
    else if (e->type==SDL_KEYDOWN || e->type==SDL_TEXTINPUT) m->name_keyboard_page=0;
    if (m->name_tap) {
        const int pointer = e->type==SDL_FINGERDOWN || e->type==SDL_FINGERMOTION || e->type==SDL_FINGERUP ||
            e->type==SDL_MOUSEBUTTONDOWN || e->type==SDL_MOUSEMOTION || e->type==SDL_MOUSEBUTTONUP;
        if (!pointer || e->type==SDL_FINGERUP || e->type==SDL_MOUSEBUTTONUP) m->name_tap=0;
        if (pointer) return;
    }
    if (portable && m->prof_create.open && !m->prof_create.closing) {
        m->name_tap=e->type!=SDL_CONTROLLERBUTTONDOWN && e->type!=SDL_CONTROLLERAXISMOTION;
        memset(&m->prof_create,0,sizeof m->prof_create);
#ifdef N2_IOS
        SDL_StopTextInput();
#endif
        build_screen(m);                         /* edit_name survives; switching gesture is consumed */
        return;
    }
    if (m->crib_save_open) {
        int left = 0, right = 0, accept = 0;
        if (e->type == SDL_KEYDOWN && !e->key.repeat) {
            left = e->key.keysym.sym == SDLK_LEFT;
            right = e->key.keysym.sym == SDLK_RIGHT;
            accept = e->key.keysym.sym == SDLK_RETURN || e->key.keysym.sym == SDLK_KP_ENTER;
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
            left = e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT;
            right = e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT;
            accept = e->cbutton.button == SDL_CONTROLLER_BUTTON_A || e->cbutton.button == SDL_CONTROLLER_BUTTON_START;
        } else if (win && e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
            int w, h; float x, y; SDL_GetWindowSize(win, &w, &h);
            if (w > 0 && h > 0) {
                pause_menu_to_virtual(pause_menu_transform(w,h), e->button.x, e->button.y, &x, &y);
                int hit = fcsv_hit(&m->crib_save, x - 320, y - 240);
                if (hit == 0) left = accept = 1;
                else if (hit == 1) right = accept = 1;
                else if (hit == 2) accept = 1;
            }
        }
        if (left) fcs_direction(&m->crib_save, 0);
        if (right) fcs_direction(&m->crib_save, 1);
        if (accept) fcs_accept(&m->crib_save);
        return;
    }
    if (m->screen == FEM_SCR_DYNO) {
        int dir = -1, down = 0;
        unsigned source = 0;
        if ((e->type == SDL_KEYDOWN && !e->key.repeat) || e->type == SDL_KEYUP) {
            if (e->key.keysym.sym == SDLK_LEFT) dir = 0;
            if (e->key.keysym.sym == SDLK_RIGHT) dir = 1;
            if (e->key.keysym.sym == SDLK_UP) dir = 2;
            if (e->key.keysym.sym == SDLK_DOWN) dir = 3;
            source = 1; down = e->type == SDL_KEYDOWN;
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN || e->type == SDL_CONTROLLERBUTTONUP) {
            if (e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_LEFT) dir = 0;
            if (e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_RIGHT) dir = 1;
            if (e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_UP) dir = 2;
            if (e->cbutton.button == SDL_CONTROLLER_BUTTON_DPAD_DOWN) dir = 3;
            source = 2; down = e->type == SDL_CONTROLLERBUTTONDOWN;
        }
        if (dir >= 0) {
            if (down && m->dyno.page == 3 && !m->locked) {
                if (!m->dyno.repeat[dir].held) m->dyno.repeat[dir].fresh = 1;
                m->dyno.repeat[dir].held |= source;
            } else if (!down) {
                m->dyno.repeat[dir].held &= ~source;
                if (!m->dyno.repeat[dir].held)
                    memset(&m->dyno.repeat[dir], 0, sizeof m->dyno.repeat[dir]);
            }
        }
        if (e->type == SDL_WINDOWEVENT && (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
            e->window.event == SDL_WINDOWEVENT_HIDDEN))
            memset(m->dyno.repeat, 0, sizeof m->dyno.repeat);
        if (e->type == SDL_CONTROLLERDEVICEREMOVED) {
            for (int i = 0; i < 4; i++) {
                m->dyno.repeat[i].held &= ~2u;
                if (!m->dyno.repeat[i].held)
                    memset(&m->dyno.repeat[i], 0, sizeof m->dyno.repeat[i]);
            }
        }
    }
    if (m->screen == FEM_SCR_CAREER_LOT && m->lot.purchase.open) {
        /* Do not queue Back behind a pointer release from the same poll. */
        int w = 0, h = 0;
        if (win && m->lot_purchase.open) SDL_GetWindowSize(win, &w, &h);
        GdInput answer = fel_dialog_event(&m->lot, e, w, h);
        if (answer == GD_IN_ACCEPT || answer == GD_IN_BACK)
            gv_nav_notify(answer == GD_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
        return;
    }
    if (m->map_confirm.open || m->map_confirm.closing) {
        GdInput in = GD_IN_NONE;
        if (e->type == SDL_KEYDOWN && !e->key.repeat) {
            switch (e->key.keysym.sym) {
            case SDLK_LEFT: in=GD_IN_LEFT; break; case SDLK_RIGHT: in=GD_IN_RIGHT; break;
            case SDLK_RETURN: case SDLK_KP_ENTER: in=GD_IN_ACCEPT; break;
            case SDLK_ESCAPE: in=GD_IN_BACK; break; default: break;
            }
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
            switch (e->cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: in=GD_IN_LEFT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: in=GD_IN_RIGHT; break;
            case SDL_CONTROLLER_BUTTON_A: in=GD_IN_ACCEPT; break;
            case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: in=GD_IN_BACK; break;
            default: break;
            }
        } else if (win && e->type==SDL_MOUSEBUTTONDOWN && e->button.button==SDL_BUTTON_LEFT) {
            int w,h; float x,y; SDL_GetWindowSize(win,&w,&h);
            if(w>0 && h>0) { pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y); menu_dialog_click(&m->map_confirm,x-320,y-240); }
        } else if (win && e->type==SDL_FINGERDOWN) {
            int w,h; float x,y; SDL_GetWindowSize(win,&w,&h);
            if(w>0 && h>0) {
                pause_menu_to_virtual(pause_menu_transform(w,h),e->tfinger.x*w,e->tfinger.y*h,&x,&y);
                menu_dialog_click(&m->map_confirm,x-320,y-240);
            }
        } else if (e->type==SDL_MOUSEBUTTONDOWN && e->button.button==SDL_BUTTON_RIGHT) in=GD_IN_BACK;
        if(in) menu_dialog_input(&m->map_confirm,in);
        return;
    }
    if (m->prof_del.open || m->prof_del.closing || m->prof_del_v.open ||   /* the question is modal, exit animation included */
        m->prof_del_wait) {                          /* and while a no-hook delete waits on the host */
        /* mouse: 1 = a left press, 2 = a left release. */
        if ((m->save_ask == FLN_COMPARE_PIN || m->save_ask == FLN_SHOW_PIN || m->save_ask == FLN_ROOM_OPTIONS) &&
            (e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) &&
            e->button.which == SDL_TOUCH_MOUSEID) return;
        int mouse = e->button.button == SDL_BUTTON_LEFT
                  ? (e->type == SDL_MOUSEBUTTONDOWN ? 1 : e->type == SDL_MOUSEBUTTONUP ? 2 : 0) : 0;
        /* Retail dialogs answer presses, keys and pad - never releases. A release
         * must therefore never reach the list below either: the carousel resolves
         * a release against the press that opened this question (the Delete row)
         * and would fire a fresh Accept, re-arming the sheet. So the click that
         * answers the sheet is latched (prof_del_click, armed by the press or by a
         * fresh question opening): its release - whenever it lands, even after the
         * sheet settled - completes the gesture here and nothing else. */
        {
        }
        if (mouse) {
            /* The press of a click over the sheet answers it (mapped below) and arms the
             * latch; every mouse event after that - the release, or a stray press,
             * wherever it lands (the sheet may already have settled by then) - is the
             * same gesture's tail and must stay out of the list below, whose carousel
             * resolves a release against the press that opened this question. */
            int tail = m->prof_del_click;
            if (mouse == 1 && m->prof_del.open && !m->prof_del.closing) m->prof_del_click = 1;
            else if (mouse == 2 && !m->prof_del.open && !m->prof_del.closing && !m->prof_del_wait)
                m->prof_del_click = 0;                 /* the sheet is gone: this release ends the gesture */
            if (tail || mouse == 2) {                  /* never the dialog's; the list must not see it either */
                m->pressed = 0; m->back_pressed = 0;   /* drain the answering click's list bookkeeping */
                return;
            }
        }
        int in = 0;
        if (e->type == SDL_KEYDOWN && !e->key.repeat) {
            switch (e->key.keysym.sym) {
            case SDLK_UP: in = OM_IN_UP; break;
            case SDLK_LEFT: in = OM_IN_LEFT; break;      /* the two-button save question only */
            case SDLK_RIGHT: in = OM_IN_RIGHT; break;
            case SDLK_DOWN: in = OM_IN_DOWN; break;
            case SDLK_RETURN: case SDLK_KP_ENTER: in = OM_IN_ACCEPT; break;
            case SDLK_ESCAPE: in = OM_IN_BACK; break;
            default: break;
            }
        } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
            switch (e->cbutton.button) {
            case SDL_CONTROLLER_BUTTON_DPAD_UP: in = OM_IN_UP; break;
            case SDL_CONTROLLER_BUTTON_DPAD_LEFT: in = OM_IN_LEFT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: in = OM_IN_RIGHT; break;
            case SDL_CONTROLLER_BUTTON_DPAD_DOWN: in = OM_IN_DOWN; break;
            case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: in = OM_IN_ACCEPT; break;
            case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: in = OM_IN_BACK; break;
            default: break;
            }
        } else if (win && e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_LEFT) {
            int w,h;float x,y;
            SDL_GetWindowSize(win,&w,&h);
            if(w>0 && h>0) {
                pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);
                if (x>=0 && x<640 && y>=0 && y<480 && menu_dialog_click(&m->prof_del,x-320,y-240)) in = 0;
                else in = OM_IN_BACK;             /* a tap outside the sheet cancels, like retail Back */
            }
        } else if (win && e->type == SDL_FINGERDOWN &&
                   (m->save_ask == FLN_COMPARE_PIN || m->save_ask == FLN_SHOW_PIN || m->save_ask == FLN_ROOM_OPTIONS)) {
            int w,h; float x,y; SDL_GetWindowSize(win,&w,&h);
            m->name_tap=1;
            if(w>0 && h>0) {
                pause_menu_to_virtual(pause_menu_transform(w,h),e->tfinger.x*w,e->tfinger.y*h,&x,&y);
                if (!(x>=0 && x<640 && y>=0 && y<480 && menu_dialog_click(&m->prof_del,x-320,y-240)))
                    in=OM_IN_BACK;
            }
        } else if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_RIGHT) in = OM_IN_BACK;
        if (in) menu_dialog_input(&m->prof_del, m->save_ask && in==OM_IN_LEFT?GD_IN_LEFT:m->save_ask && in==OM_IN_RIGHT?GD_IN_RIGHT:prof_del_input_of(in));
        return;
    }
    if (m->locked) return;
    if(m->screen==FEM_SCR_CAREER_LOT) {
        /* A pending purchase question owns the rest of this poll. Unused
         * vertical directions must not overwrite it or swallow a browse. */
        if(m->pending_input)return;
        if(e->type==SDL_KEYDOWN && (e->key.keysym.sym==SDLK_UP || e->key.keysym.sym==SDLK_DOWN))return;
        if(e->type==SDL_CONTROLLERBUTTONDOWN &&
           (e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_UP || e->cbutton.button==SDL_CONTROLLER_BUTTON_DPAD_DOWN))return;
    }
    if(m->screen==FEM_SCR_OPTIONS && !m->visual) {   /* options without art: Back only - the hub state machine needs its package */
        int back=(e->type==SDL_KEYDOWN && e->key.keysym.sym==SDLK_ESCAPE) ||
            (e->type==SDL_CONTROLLERBUTTONDOWN && e->cbutton.button==SDL_CONTROLLER_BUTTON_B);
        if(win && e->type==SDL_MOUSEBUTTONUP && e->button.button==SDL_BUTTON_LEFT) {
            int w,h;float x,y;SDL_GetWindowSize(win,&w,&h);
            if(w>0 && h>0){pause_menu_to_virtual(pause_menu_transform(w,h),e->button.x,e->button.y,&x,&y);back=back_hit(x,y);}
        }
        if(back){om_close(&m->options);fem_open(m,FEM_SCR_MAIN);options_left(m);}return;
    }
    /* A profile manager without art stays input-live: the logic carousel (rows, the
     * historic Delete confirm) works package-free, and a three-button question is a
     * GuiDialog state machine that renders nothing until a sheet binds (Task AT). */
    if (e->type == SDL_WINDOWEVENT && (e->window.event == SDL_WINDOWEVENT_FOCUS_LOST ||
        e->window.event == SDL_WINDOWEVENT_HIDDEN)) { m->bar_down = m->back_pressed = m->accept_pressed = m->quit_pressed = m->pressed = 0; m->map_pressed=-1; return; }
    if(m->screen==FEM_SCR_OPTIONS || (m->screen==FEM_SCR_PROFILE && m->editing)){advanced_event(m,e,win);return;}
    if(e->type==SDL_KEYDOWN && (e->key.keysym.sym==SDLK_PAGEUP || e->key.keysym.sym==SDLK_PAGEDOWN) &&
       (m->screen==FEM_SCR_CAREER_VINYL || m->screen==FEM_SCR_CAREER_PAINT)) {
        if(!m->locked)m->pending_input=e->key.keysym.sym==SDLK_PAGEUP?FVT_IN_PREV_TAB:FVT_IN_NEXT_TAB;
        return;
    }
    if(m->screen==FEM_SCR_WORLD_MAP) {
        if(e->type==SDL_KEYDOWN && !e->key.repeat && e->key.keysym.sym==SDLK_TAB) {
            m->pending_input=(e->key.keysym.mod&KMOD_SHIFT)?FWM_IN_PREVIOUS:FWM_IN_NEXT;return;
        }
        if(e->type==SDL_CONTROLLERBUTTONDOWN &&
           (e->cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER || e->cbutton.button==SDL_CONTROLLER_BUTTON_RIGHTSHOULDER)) {
            m->pending_input=e->cbutton.button==SDL_CONTROLLER_BUTTON_LEFTSHOULDER?FWM_IN_PREVIOUS:FWM_IN_NEXT;return;
        }
    }
    int in = 0;
    if (e->type == SDL_KEYDOWN && !e->key.repeat) {
        switch (e->key.keysym.sym) {
        case SDLK_UP: if(!is_logic_screen(m)){m->pending_input=5;return;} break;
        case SDLK_DOWN: if(!is_logic_screen(m)){m->pending_input=6;return;} break;
        case SDLK_DELETE: if(m->screen==FEM_SCR_SMS) in=FEM_IN_DELETE; else if(m->screen==FEM_SCR_QR_CAR && m->choice.customize && !m->choice.owned_filter && m->choice.car_filter==FEM_CAR_CUSTOM)in=FEM_IN_DELETE; break;
        case SDLK_LEFT: in = FES_IN_LEFT; break;
        case SDLK_RIGHT: in = FES_IN_RIGHT; break;
        case SDLK_RETURN: case SDLK_KP_ENTER: in = FES_IN_ACCEPT; break;
        case SDLK_ESCAPE: in = FES_IN_BACK; break;
        default: break;
        }
    } else if (e->type == SDL_CONTROLLERBUTTONDOWN) {
        switch (e->cbutton.button) {
        case SDL_CONTROLLER_BUTTON_LEFTSHOULDER: if(m->screen==FEM_SCR_CAREER_VINYL || m->screen==FEM_SCR_CAREER_PAINT)m->pending_input=FVT_IN_PREV_TAB;return;
        case SDL_CONTROLLER_BUTTON_RIGHTSHOULDER: if(m->screen==FEM_SCR_CAREER_VINYL || m->screen==FEM_SCR_CAREER_PAINT)m->pending_input=FVT_IN_NEXT_TAB;return;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: m->pending_input=5;return;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: m->pending_input=6;return;
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: in = FES_IN_LEFT; break;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: in = FES_IN_RIGHT; break;
        case SDL_CONTROLLER_BUTTON_A: case SDL_CONTROLLER_BUTTON_START: in = FES_IN_ACCEPT; break;
        case SDL_CONTROLLER_BUTTON_B: case SDL_CONTROLLER_BUTTON_BACK: in = FES_IN_BACK; break;
        case SDL_CONTROLLER_BUTTON_X: if(m->screen==FEM_SCR_SMS) in=FEM_IN_DELETE; else if(m->screen==FEM_SCR_QR_CAR && !m->choice.split && !m->lan_step)in=FEM_IN_CUSTOMIZE; break;
        default: break;
        }
    } else if (e->type == SDL_MOUSEBUTTONDOWN && e->button.button == SDL_BUTTON_RIGHT) in = FES_IN_BACK;
    else if (e->type == SDL_MOUSEMOTION && win) {
        int w, h;
        SDL_GetWindowSize(win, &w, &h);
        m->mouse_x = m->mouse_y = -1000;
        if (w > 0 && h > 0 && e->motion.which != SDL_TOUCH_MOUSEID)
            pause_menu_to_virtual(pause_menu_transform(w, h), e->motion.x, e->motion.y, &m->mouse_x, &m->mouse_y);
        return;
    }
    else if (e->type == SDL_MOUSEWHEEL && e->wheel.y) {
        int d = e->wheel.direction == SDL_MOUSEWHEEL_FLIPPED ? -e->wheel.y : e->wheel.y;
        in = d > 0 ? FES_IN_LEFT : FES_IN_RIGHT;
    } else if ((e->type == SDL_MOUSEBUTTONDOWN || e->type == SDL_MOUSEBUTTONUP) && e->button.button == SDL_BUTTON_LEFT && win) {
        int w, h;
        SDL_GetWindowSize(win, &w, &h);                      /* also the path of touch taps (SDL_TOUCH_MOUSEID) */
        if (w <= 0 || h <= 0) return;
        float x, y;
        pause_menu_to_virtual(pause_menu_transform(w, h), e->button.x, e->button.y, &x, &y);
        if (e->type == SDL_MOUSEBUTTONDOWN) pointer_press(m, x, y); else pointer_release(m, x, y);
        return;
    }
    if (in) menu_input(m,in);
}

/* ---- update ----------------------------------------------------------------------------------- */

static FemRequest mode_request(FeMenu *m, int mode) {
    FemRequest r;
    memset(&r, 0, sizeof r);
    int kind = fe_mode_race_kind(mode);
    if (kind < 0) {
        r.kind = FEM_REQ_FREE_RUN;
        snprintf(r.track, sizeof r.track, "STREAML4RA");
        snprintf(r.car, sizeof r.car, "%s", m->cur_car);
        return r;
    }
    int i=m->choice.event_index;
    if(!m->cat || i<0 || i>=m->cat->nev)return r;
    const GcEvent *ev = &m->cat->ev[i];
    r.kind = FEM_REQ_QUICK_RACE;
    r.event_id = ev->id;
    snprintf(r.car,sizeof r.car,"%s",m->cat->car[m->choice.car_index].name);
    r.laps=m->choice.laps;r.difficulty=m->choice.difficulty;r.rules=fet_race_options(m->choice.rules,ev->kind,ev->id,ev->downhill,ev->allows_reverse);
    for (int k = 0; k < m->cat->nregion; k++)
        if (!strcmp(m->cat->region[k].stem, ev->region)) { snprintf(r.track, sizeof r.track, "%s", m->cat->region[k].track); break; }
    return r;
}

/* ---- network game ---- */
static const char *lan_own_name(const FeMenu *m) { return m->profile && m->profile->valid && m->profile->value.name[0] ? m->profile->value.name : "PLAYER"; }   /* 0x4a2ff0 */
/* ask 2: leave the room (OK, Cancel); ask 3: a message with OK; ask 4: Kick Player / Cancel. The sheet is the one of the save question. */
static void lan_ask_sheet(FeMenu *m, int ask, uint32_t key, const char *message) {
    GdSpec spec;
    fln_sheet(&spec,ask,key,message);
    gd_open(&m->prof_del, &spec);
    m->save_ask = ask; m->prof_del_click = 0; m->locked = 1;
}
static void lan_say(FeMenu *m, uint32_t key, const char *message) { lan_ask_sheet(m, 3, key, message); }
static void lan_pin_sheet(FeMenu *m, int host) {
    if (!lan_room_pin(m->lan.net,m->lan_pin) ||
        !fln_pin_text(m->lan_pin_text,sizeof m->lan_pin_text,m->lan_pin,host)) {
        if (!host) { lan_search(m->lan.net,LAN_PORT); fem_open(m,FEM_SCR_LAN); }
        lan_say(m,0,"The room fingerprint is unavailable.");
        return;
    }
    lan_ask_sheet(m,host ? FLN_SHOW_PIN : FLN_COMPARE_PIN,0,m->lan_pin_text);
}
/* Reuse the profile's authored keyboard and input, with a separate bounded destination.
 * Device-independent entry avoids a second pad/touch keyboard implementation. */
static void lan_text_open(FeMenu *m, int purpose, FemScreen back) {
    m->lan_text=purpose;m->lan_text_return=back;m->lan_text_step=m->lan_step;
    m->editing=1;m->edit_name[0]=0;m->profile_action=-1;
    fem_open(m,FEM_SCR_PROFILE);SDL_StartTextInput();
}
static void lan_text_done(FeMenu *m, int accept) {
    int purpose=m->lan_text,step=m->lan_text_step;FemScreen back=m->lan_text_return;
    if(purpose==3 && accept && strlen(m->edit_name)<3 && lan_join_step(m->lan.net)==LAN_NEED_PASSWORD) {
        lan_say(m,0,"Use 3 to 12 characters for the password.");return;
    }
    if(accept && purpose<3)snprintf(purpose==1?m->choice.password:m->choice.confirmation,LAN_PASSWORD,"%.*s",LAN_PASSWORD-1,m->edit_name);
    if (purpose==3 && accept &&
        (lan_state(m->lan.net)!=LAN_JOINING || lan_join_step(m->lan.net)!=LAN_NEED_PASSWORD ||
         !lan_submit_password(m->lan.net,m->edit_name))) accept=0;
    if(accept && purpose>=4){
        int sent=purpose==5?lan_chat_private(m->lan.net,m->lan.private_slot,m->lan.private_roster,m->edit_name):lan_chat_send(m->lan.net,-1,m->edit_name);
        if(!sent){
            if(!m->edit_name[0])return;
            if(purpose==5 && m->lan.private_roster!=lan_roster(m->lan.net)){
                lan_text_done(m,0);lan_say(m,0x42e57a0du,"Not Available");return;
            }
            lan_say(m,0xdf834843u,"The message was entered too quickly to be processed. Please try again.");return;
        }
        m->lan.chat_scroll=0;
    }
    memset(m->edit_name,0,sizeof m->edit_name);memset(m->lan_mask,0,sizeof m->lan_mask);
    m->lan_text=0;m->editing=0;SDL_StopTextInput();m->lan_step=step;
    if (purpose==3) {
        if (!accept) lan_search(m->lan.net,LAN_PORT);
        fem_open(m,FEM_SCR_LAN); return;
    }
    fem_open(m,back);
}
static void lan_password_notice(FeMenu *m) {
    if(strlen(m->choice.password)>=3){lan_say(m,0xff99d845u,"Entered passwords do not match.");return;}
    const char *format=gv_text(&m->assets,0xd29a1a18u,"Invalid password length.^Password must be between %lu and %lu characters.");
    const char *first=strstr(format,"%lu"),*second=first?strstr(first+3,"%lu"):NULL;
    if(first && second && !memchr(format,'%',(size_t)(first-format)) &&
        !memchr(first+3,'%',(size_t)(second-first-3)) && !strchr(second+3,'%'))
        snprintf(m->lan_notice_text,sizeof m->lan_notice_text,"%.*s3%.*s12%s",(int)(first-format),format,(int)(second-first-3),first+3,second+3);
    else snprintf(m->lan_notice_text,sizeof m->lan_notice_text,"Invalid password length. Password must be between 3 and 12 characters.");
    lan_say(m,0,m->lan_notice_text);
}
static void lan_car_chosen(FeMenu *m) {
    Lan *net = m->lan.net; const char *car = m->cat->car[m->choice.car_index].name;
    if (m->lan_step == 1 && m->choice.event_index >= 0 && m->choice.event_index < m->cat->nev && lan_host(net, lan_own_name(m), car, LAN_PORT)) {
        const GcEvent *e = &m->cat->ev[m->choice.event_index];
        lan_set_race(net, &(LanRace){.event = (uint32_t)e->id, .kind = (uint8_t)m->choice.kind, .target=m->choice.outrun_target,.minutes=m->choice.outrun_minutes, .seed = SDL_GetTicks() | 1u, .laps = e->circuit ? (uint8_t)m->choice.laps : 1,
                                     .reverse = (uint8_t)(m->choice.rules.reverse && e->allows_reverse)});
        lan_outrun_units(net,!m->choice.metric);
        lan_set_password(net, m->choice.password_on ? m->choice.password : "");
        memset(m->choice.password,0,sizeof m->choice.password);memset(m->choice.confirmation,0,sizeof m->choice.confirmation);
        lan_set_ready(net, 1);
        fem_open(m, FEM_SCR_LAN_ROOM);
        lan_pin_sheet(m,1);
        return;
    }
    int joining = m->lan_step == 2 && lan_join(net, &m->lan_wanted, lan_own_name(m), car);
    int changed = !joining && lan_why(net)==LAN_WHY_ROOM;
    if (!joining) lan_search(net, LAN_PORT);
    fem_open(m, FEM_SCR_LAN);                /* the room opens when the host has answered */
    if (changed) lan_say(m,0,"This room changed or closed. Choose a room again.");
    else if (!joining) lan_say(m, 0xa392d977u, "The network is not available.");
}
static void lan_edit_event(FeMenu *m) {
    int index = fln_event(&m->lan);
    if (!fln_can_edit(&m->lan) || index < 0) return;
    const GcEvent *e = &m->cat->ev[index]; const LanRace *race = lan_race(m->lan.net);
    m->lan_step = 3; m->choice.kind = race->kind; m->choice.network_event=e->id;
    m->choice.laps = race->laps; m->choice.rules.reverse = race->reverse; m->choice.option = 0;
    m->choice.outrun_target=race->target;m->choice.outrun_minutes=race->minutes;
    fem_open(m, FEM_SCR_QR_MODE);
}
static void race_mode_chosen(FeMenu *m,int id) {
    m->choice.kind=m->lan_step && id==FE_MODE_OUTRUN?LAN_RACE_OUTRUN:fe_mode_race_kind(id);
    m->choice.rules.reverse=0;m->choice.rules.opponents=-1;m->choice.selected=0;
    if(m->choice.kind==LAN_RACE_OUTRUN){
        m->choice.outrun_seed=SDL_GetTicks()|1u;m->choice.laps=1;m->choice.option=0;
        fem_open(m,FEM_SCR_QR_OPTIONS); /* 0x4b2aa7..0x4b2ace: no track page */
    } else fem_open(m,FEM_SCR_QR_TRACK);
}
static void lan_event_chosen(FeMenu *m) {
    if (fln_can_edit(&m->lan) && m->choice.event_index >= 0 && m->choice.event_index < m->cat->nev) {
        const GcEvent *e = &m->cat->ev[m->choice.event_index];
        LanRace race = *lan_race(m->lan.net);
        race.event = (uint32_t)e->id; race.kind = (uint8_t)m->choice.kind;
        race.target=m->choice.outrun_target;race.minutes=m->choice.outrun_minutes; race.laps = e->circuit ? (uint8_t)m->choice.laps : 1;
        race.reverse = (uint8_t)(m->choice.rules.reverse && e->allows_reverse);
        if (!lan_set_race(m->lan.net, &race)) {
            fem_open(m, FEM_SCR_LAN_ROOM);
            lan_say(m, 0, "This course has fewer places than players in the room.");
            return;
        }
    }
    fem_open(m, FEM_SCR_LAN_ROOM);
}
/* Main, the list and the room: follows the state of the game as well as the player's input. */
static void lan_pages(FeMenu *m, int in, FemRequest *req) {
    Lan *net = m->lan.net; int state = net ? lan_state(net) : LAN_OFF;
    if (!net || m->locked) return;
    if (state == LAN_LOST) {
        static const struct { int why; uint32_t key; const char *text; } say[] = {
            {LAN_WHY_PASSWORD, 0xb5eaa702u, "The password is incorrect."}, {LAN_WHY_FULL, 0xd155595au, "The game is full."}, {LAN_WHY_RACING, 0x1c098ddfu, "The game has already started."},
            {LAN_WHY_KICKED, 0x7d162708u, "The host has removed you from the game."},
            {LAN_WHY_VERSION, 0, "The other player has a different version of this game."},
            {LAN_WHY_ROOM, 0, "The room could not be verified."}, {LAN_WHY_NONE, 0x4b5c9721u, "This game session is no longer available."}};
        int why = lan_why(net), k = 0;
        while (say[k].why != why && say[k].why != LAN_WHY_NONE) k++;
        lan_search(net, LAN_PORT); fem_open(m, FEM_SCR_LAN); lan_say(m, fln_notice_key(why) ? fln_notice_key(why) : say[k].key, say[k].text);
        return;
    }
    if (state == LAN_RESULTS && lan_is_host(net)) { lan_lobby(net); lan_set_ready(net, 1); state = lan_state(net); }     /* the next round, same event */
    if (m->screen != FEM_SCR_LAN_ROOM && state >= LAN_LOBBY) { fem_open(m, FEM_SCR_LAN_ROOM); return; }
    if (m->screen == FEM_SCR_MAIN) { if (state == LAN_SEARCHING) fem_open(m, FEM_SCR_LAN); return; }     /* after a race that was left */
    if (m->screen == FEM_SCR_LAN && state == LAN_JOINING) {
        if (in == FLN_IN_BACK) { lan_search(net,LAN_PORT); fem_open(m,FEM_SCR_LAN); }
        else if (lan_join_step(net)==LAN_COMPARE) lan_pin_sheet(m,0);
        else if (lan_join_step(net)==LAN_NEED_PASSWORD) lan_text_open(m,3,FEM_SCR_LAN);
        return;
    }
    int action = in ? fln_input(&m->lan, in) : FLN_NONE;
    if (m->screen == FEM_SCR_LAN) {
        if(action==FLN_FILTER || action==FLN_FILTER_DONE){build_screen(m);return;}
        if (action == FLN_BACK) { lan_leave(net); fem_open(m, FEM_SCR_MAIN); }
        else if (action == FLN_CREATE) { m->lan_step = 1; m->choice.outrun_target=10;m->choice.outrun_minutes=0;m->choice.password_on=0;memset(m->choice.password,0,sizeof m->choice.password);memset(m->choice.confirmation,0,sizeof m->choice.confirmation); if (m->choice.laps < 2) m->choice.laps = 2; fem_open(m, FEM_SCR_QR_MODE); }
        else if (action == FLN_JOIN) { m->lan_wanted = m->lan.game[m->lan.row]; m->lan_step = 2;fem_open(m, FEM_SCR_QR_CAR); }
        return;
    }
    if(lan_chat_failed(net)){lan_say(m,0x42e57a0du,"Not Available");return;}
    int start_failure=lan_start_failed(net);
    if (start_failure) {
        lan_say(m, fln_notice_key(start_failure), start_failure==LAN_WHY_TIMEOUT ?
            "The race took too long to load." : "There are not enough players to start the game.");
        return;
    }
    if(action==FLN_CHAT || action==FLN_PRIVATE){lan_text_open(m,action==FLN_PRIVATE?5:4,FEM_SCR_LAN_ROOM);return;}
    if (action == FLN_EDIT) { lan_ask_sheet(m, FLN_ROOM_OPTIONS, 0, "Room options"); return; }
    if (action == FLN_KICK) {
        const LanPlayer *p = lan_player(net, m->lan.kick_slot);
        if (p) lan_ask_sheet(m, 4, 0, m->lan.kick_name); /* Host Options subset, 0x4e5386–0x4e5446 */
        return;
    }
    if (action == FLN_BACK) {
        int host = lan_is_host(net);
        lan_ask_sheet(m, 2, host ? 0xc304fa53u : 0xa632eeadu, host ? "Do you want to end this game?" : "Do you want to leave this game?");
        return;
    }
    if (action == FLN_START) { LanRace race = *lan_race(net); race.seed = SDL_GetTicks() | 1u; lan_start(net, &race); state = lan_state(net); }
    if (state != LAN_LOADING) return;
    int event = fln_event(&m->lan); const LanPlayer *me = lan_player(net, lan_slot(net)); const LanRace *race = lan_race(net);
    if (event < 0 || !me) { lan_search(net, LAN_PORT); fem_open(m, FEM_SCR_LAN); lan_say(m, 0, "Your copy of the game does not have this course."); return; }
    const GcEvent *e = &m->cat->ev[event];
    memset(req, 0, sizeof *req);
    req->kind = FEM_REQ_QUICK_RACE; req->event_id = e->id; req->laps = race->laps < 1 ? 1 : race->laps > 10 ? 10 : race->laps;
    snprintf(req->car, sizeof req->car, "%s", me->car);
    RrOptions rules = {.opponents = 0, .reverse = race->reverse != 0};
    req->rules = fet_race_options(rules, e->kind, e->id, e->downhill, e->allows_reverse);
    for (int k = 0; k < m->cat->nregion; k++) if (!strcmp(m->cat->region[k].stem, e->region)) snprintf(req->track, sizeof req->track, "%s", m->cat->region[k].track);
    m->locked = 1;
}

/* Retail category and parameter IDs: docs/parity/CRIB-DYNO.md. */
static const int dyno_rows[] = {9, 7, 2, 3, 9, 9, 2};
static int dyno_param(int cat, int row) {
    static const int suspension[] = {3, 7, 0, 4, 1, 5, 2, 6, 8};
    static const int drivetrain[] = {10, 11, 12, 13, 14, 15, 9};
    static const int tires[] = {19, 20, 18};
    static const int base[] = {0, 9, 21, 18, 23, 24, 16};
    if (cat == 0) return suspension[row];
    if (cat == 1) return drivetrain[row];
    if (cat == 3) return tires[row];
    /* The fallback lists torque (17) and depletion (16); input edits depletion. */
    if (cat == 6) return 17 - row;
    return base[cat] + (cat == 4 || cat == 5 ? 0 : row);
}
static int dyno_offset(int cat, int row) {
    int id = dyno_param(cat, row);
    return id < 23 ? id : (id == 23 ? 23 : 32) + row;
}
static int dyno_row_available(const FeMenu *m, int cat, int row) {
    return (m->dyno.available >> dyno_param(cat, row)) & 1u;
}
static int dyno_category_available(const FeMenu *m, int cat) {
    for (int i = 0; i < dyno_rows[cat]; ++i)
        if (dyno_row_available(m, cat, i)) return 1;
    return 0;
}
static void dyno_draw_nos(FeMenu *m, UgCanvas *cv) {
    FeDynoNosGraph g;
    const FeDynoNos *n=&m->dyno.nos;
    const uint8_t *record=m->dyno.records[m->dyno.slot];
    if (!fe_dyno_nos_graph(n,record[16],record[17],&g)) return;
    const UgColor guide={204,244,138,160}, range={26,149,175,255}, text={225,225,225,255};
    ug_cv_line(cv,g.x0,g.y0,g.x1,g.y1,3,range);
    ug_cv_flat_rect(cv,(UgRect){g.x-1.5f,g.y,3,122.f-g.y},guide);
    ug_cv_flat_rect(cv,(UgRect){-148.f,g.y-1.5f,g.x+148.f,3},guide);
    int icon=ug_scene_find_name(&m->scr.scene,0x9c90d375u);
    if (icon>=0 && m->scr.scene.nodes[icon].tex)
        ug_cv_image_rect(cv,(UgRect){g.x-8,g.y-8,16,16},m->scr.scene.nodes[icon].tex,UG_RGBA(255,255,255,255));
    for (int i=0;i<10;i++) {
        float value=(float)(i*2), x=-148.f+315.f*value/g.car_high[0];
        if (x>167.f) break;
        char label[16]; snprintf(label,sizeof label,"%d",i*2);
        ug_text_draw(cv,label,x,128.f,.55f,text,0,0,0,UG_GLYPHS_MOUSE);
    }
    float scaled_max=g.car_high[1]*100.f;
    int scale_int=scaled_max>1000000000.f?1000000000:(int)scaled_max;
    int tick=scale_int/50<=4?50:scale_int/100<=4?100:200;
    for (int i=1;i<=5;i++) {
        int value=tick*i;
        if (value*182.f>scaled_max*198.f) break;
        float y=122.f-(float)value/scaled_max*182.f;
        char label[16]; snprintf(label,sizeof label,"%d",value);
        ug_text_draw(cv,label,-156.f,y,.55f,text,UG_J_RIGHT,0,0,UG_GLYPHS_MOUSE);
    }
    FeDynoNosView view;
    float left, right, offset;
    if (!fe_dyno_nos_view(n,record[16],record[17],&view) ||
        !fe_dyno_slider_fill(m->dyno.slider[m->dyno.slot][16], view.input_low,
                             view.input_high, view.display_low, view.display_high,
                             &left, &right, &offset)) return;
    float first=offset, current=offset+left, last=current+right;
    int base=ug_scene_find_name(&m->scr.scene,0x654668ecu);
    if (base<0 || !m->scr.scene.nodes[base].tex)
        ug_cv_line(cv,-118.f,176.f,138.f,176.f,2.f,UG_RGBA(180,180,180,255));
    ug_cv_flat_rect(cv,(UgRect){-114.f+248.f*first,173.f,248.f*(current-first),6.f},UG_RGBA(99,178,34,255));
    ug_cv_flat_rect(cv,(UgRect){-114.f+248.f*current,173.f,248.f*(last-current),6.f},UG_RGBA(99,0,0,255));
    int tab=ug_scene_find_name(&m->scr.scene,0x7b2dd6dbu);
    if (tab>=0 && m->scr.scene.nodes[tab].tex)
        ug_cv_image_rect(cv,(UgRect){-122.f+248.f*current,171.f,16,16},m->scr.scene.nodes[tab].tex,UG_RGBA(255,255,255,255));
    else ug_cv_line(cv,-114.f+248.f*current,168.f,-114.f+248.f*current,184.f,3.f,UG_RGBA(255,255,255,255));
}
/* Host presentation until the retail editor widgets and units are decoded. */
static void dyno_draw_editor(FeMenu *m, UgCanvas *cv) {
    static const char *names[] = {
        "Front springs", "Front shocks", "Front sway bar", "Front lowering",
        "Rear springs", "Rear shocks", "Rear sway bar", "Rear lowering",
        "Steering ratio", "Final drive", "First gear", "Second gear",
        "Third gear", "Fourth gear", "Fifth gear", "Sixth gear",
        "Nitrous depletion", "Nitrous torque", "Brake bias", "Front tire grip",
        "Rear tire grip", "Front downforce", "Rear downforce", "ECU", "Turbo"
    };
    int cat = m->dyno.category;
    unsigned available = 0;
    for (int i = 0; i < dyno_rows[cat]; ++i)
        if (dyno_row_available(m, cat, i)) available |= 1u << i;
    int total=0;
    for (int i=0;i<dyno_rows[cat];i++) if (available & (1u<<i)) total++;
    int visible=cat==1?7:6;
    if (cat<=3)
        m->dyno.first=fe_dyno_window(m->dyno.first,fe_dyno_row_rank(available,m->dyno.row),total,visible);
    float row_y=-165.f, row_step=36.f, name_x=-250.f;
    if (cat<=3) fe_dyno_row_anchor(&m->scr.title_master,&name_x,&row_y,&row_step);
    for (int i = 0; i < dyno_rows[cat]; i++) {
        if (!dyno_row_available(m, cat, i)) continue;
        int visual_row = fe_dyno_row_rank(available, i);
        int widget_row = visual_row;
        if (cat<=3) {
            visual_row-=m->dyno.first;
            if (visual_row<0 || visual_row>=visible) continue;
        }
        int id = dyno_param(cat, i);
        uint32_t low_key=0, high_key=0;
        int captions=fe_dyno_endpoint_keys(id,&low_key,&high_key);
        FeDynoRowLayout layout={0};
        int positioned=0;
        if (cat<=3) {
            int arrow=ug_scene_find_name(&m->scr.scene,0x7bcd6704u+widget_row);
            int base=ug_scene_find_name(&m->scr.scene,0x654668ecu+widget_row);
            float aw=arrow>=0?fabsf(m->scr.scene.nodes[arrow].obj->size[0]):18.f;
            float bh=base>=0?fabsf(m->scr.scene.nodes[base].obj->size[1]):16.f;
            positioned=fe_dyno_row_layout(&m->scr.title_master,&m->scr.data_master,aw,bh,
                                           visual_row,captions,id==9?10.f:0.f,&layout);
        }
        int value = m->dyno.records[m->dyno.slot][dyno_offset(cat, i)] - 100;
        char label[80], number[24];
        const char *name=gv_text(&m->assets,fe_dyno_name_key(id),names[id]);
        if (cat == 4 || cat == 5) snprintf(label, sizeof label, "%s %d", name, i + 1);
        else snprintf(label, sizeof label, "%s", name);
        float displayed = 0;
        int gear_display = id >= 10 && id <= 15 &&
            fe_dyno_gear_display(&m->dyno.gear[m->dyno.slot], id-10,
                                 m->dyno.records[m->dyno.slot][id], dyno_imperial(m), &displayed);
        int scalar_display = id < 23 && !gear_display &&
            fe_dyno_scalar_display(&m->dyno.scalar[id], id, dyno_imperial(m),
                                   m->dyno.records[m->dyno.slot][id], &displayed);
        if (gear_display) snprintf(number, sizeof number, "%.1f", displayed);
        else if (scalar_display)
            snprintf(number, sizeof number, "%.2f", displayed);
        else snprintf(number, sizeof number, "%+d%%", value);
        if ((scalar_display && (id == 3 || id == 7)) || (gear_display && id == 10)) {
            int imperial = dyno_imperial(m);
            uint32_t key = id == 10 ? (imperial ? 0x8569ab44u : 0xcbbc8bf8u) :
                                      (imperial ? 0x6382ece0u : 0x5e1f61eeu);
            const char *fallback = id == 10 ? (imperial ? "MPH" : "KM/H") :
                                              (imperial ? "in" : "cm");
            snprintf(label, sizeof label, "%s (%s)", name, gv_text(&m->assets, key, fallback));
        }
        UgColor color = i == m->dyno.row ? (UgColor){255,220,80,255} : (UgColor){255,255,255,255};
        float y = positioned ? layout.name_y : row_y + visual_row * row_step;
        ug_text_draw(cv, label, positioned?layout.name_x:name_x, y, .7f, color, 0, 0, 0, UG_GLYPHS_MOUSE);
        /* Sliders package objects 0x654668ec and 0x7b2dd6db; authored
         * positions and final tab position remain UNVERIFIED (CRIB-DYNO.md). */
        int bg = ug_scene_find_name(&m->scr.scene, 0x654668ecu + widget_row);
        int tab = ug_scene_find_name(&m->scr.scene, 0x7b2dd6dbu + widget_row);
        float left, right, offset;
        float v = m->dyno.slider[m->dyno.slot][dyno_offset(cat, i)];
        float input_low=0, input_high=200, display_low=0, display_high=200;
        int gear_slider = id >= 10 && id <= 15 &&
            fe_dyno_gear_slider(&m->dyno.gear[m->dyno.slot], id-10,
                                m->dyno.records[m->dyno.slot][id], &v,
                                &input_low, &input_high, &display_low, &display_high);
        if (!gear_slider && id < 23)
            fe_dyno_scalar_slider_bounds(&m->dyno.scalar[id], &input_low, &input_high,
                                         &display_low, &display_high);
        /* 0x5273a7-0x5273c2 handles a degenerate display interval before
         * division. The exact exceptional-value behavior is still untraced;
         * use an empty track when the host cannot form the fractions. */
        if (!fe_dyno_slider_fill(v, input_low, input_high, display_low, display_high,
                                 &left, &right, &offset))
            left = right = offset = 0;
        float bx=positioned?layout.base_x:35.f, by=positioned?layout.base_y:y+1.f;
        float bw=positioned?layout.base_w:180.f, track=positioned?bw-8.f:bw, start=positioned?bx+4.f:bx;
        if (bg >= 0 && m->scr.scene.nodes[bg].tex)
            ug_cv_image_rect(cv,(UgRect){bx,by,bw,16},m->scr.scene.nodes[bg].tex,
                             positioned?m->scr.scene.nodes[bg].obj->color:UG_RGBA(255,255,255,255));
        else ug_cv_line(cv,bx,by+8,bx+bw,by+8,2,color);
        if (positioned) {
            ug_cv_flat_rect(cv,(UgRect){start+offset*track,by+5,left*track,5.75f},UG_RGBA(99,178,34,255));
            ug_cv_flat_rect(cv,(UgRect){start+(offset+left)*track,by+5,right*track,5.75f},UG_RGBA(99,0,0,255));
        } else ug_cv_flat_rect(cv,(UgRect){start+offset*track,by+6,left*track,4},color);
        if (tab >= 0 && m->scr.scene.nodes[tab].tex)
            ug_cv_image_rect(cv,(UgRect){start+(offset+left)*track-8,by,16,16},m->scr.scene.nodes[tab].tex,UG_RGBA(255,255,255,255));
        else ug_cv_line(cv,start+(offset+left)*track,by+3,start+(offset+left)*track,by+13,3,color);
        if (positioned && captions) {
            const char *lo=gv_text(&m->assets,low_key,"");
            const char *hi=gv_text(&m->assets,high_key,"");
            ug_text_draw(cv,lo,layout.left_x,layout.caption_y,.5f,color,0,0,0,UG_GLYPHS_MOUSE);
            ug_text_draw(cv,hi,m->scr.data_master.x+m->scr.data_master.w*.5f,
                         layout.caption_y,.5f,color,UG_J_RIGHT,0,0,UG_GLYPHS_MOUSE);
        }
        if (positioned) {
            int left_tex=gv_texture(&m->assets,id==18?0x9943d584u:0x374f6465u);
            int right_tex=gv_texture(&m->assets,id==18?0x9943d584u:0x760bdc9du);
            float aw=m->scr.data_master.w-(layout.right_x-layout.left_x);
            if (left_tex) ug_cv_image_rect(cv,(UgRect){layout.left_x,layout.arrow_y,aw,aw},left_tex,UG_RGBA(255,255,255,150));
            if (right_tex) ug_cv_image_rect(cv,(UgRect){layout.right_x,layout.arrow_y,aw,aw},right_tex,UG_RGBA(255,255,255,150));
        }
        ug_text_draw(cv,number,positioned?layout.value_x:230.f,positioned?layout.value_y:y,
                     positioned?.65f:.7f,color,0,0,0,UG_GLYPHS_MOUSE);
    }
}
static void dyno_page(FeMenu *m, int page) {
    memset(m->dyno.repeat, 0, sizeof m->dyno.repeat);
    if (page == 3) m->dyno.first=0;
    m->dyno.page = page; m->dyno.selected = 0;
    build_screen(m);
}
/* Frontend input repeat: 0x54dc74-0x54dd60 and 0x558cf0-0x558d7c.
 * One event is produced per update; the elapsed excess is retained. */
/* Retail asks before Quit Game. */
static void fem_ask_quit(FeMenu *m) {
    GdSpec spec; gd_spec(&spec,GD_FE_QUIT,NULL);
    m->back_pressed = m->accept_pressed = m->quit_pressed = m->pressed = 0;
    gd_open(&m->map_confirm,&spec);
}
static int dyno_repeat(FeMenu *m, float seconds, int pending) {
    if (m->screen != FEM_SCR_DYNO || m->dyno.page != 3 || m->locked) return pending;
    unsigned delta = 0;
    if (seconds > 0 && isfinite(seconds)) {
        double frame = floor((double)seconds * 1800.0 + 0.5);
        double elapsed = frame * (2.0 / 3.0);
        delta = elapsed >= UINT_MAX ? UINT_MAX : (unsigned)elapsed;
    }
    for (int i = 0; i < 4; i++) {
        if (!m->dyno.repeat[i].held) continue;
        if (m->dyno.repeat[i].fresh) { m->dyno.repeat[i].fresh = 0; continue; }
        unsigned *ticks = &m->dyno.repeat[i].ticks;
        *ticks = delta > UINT_MAX - *ticks ? UINT_MAX : *ticks + delta;
        unsigned threshold = m->dyno.repeat[i].repeated ? 120u : 320u;
        if (m->dyno.repeat[i].ticks >= threshold) {
            m->dyno.repeat[i].ticks -= threshold;
            m->dyno.repeat[i].repeated = 1;
            if (!pending) pending = i == 0 ? FES_IN_LEFT : i == 1 ? FES_IN_RIGHT : i == 2 ? 5 : 6;
        }
    }
    return pending;
}
static void dyno_run(FeMenu *m) {
    float curve[9];
    m->dyno.nprevious = m->dyno.npoints;
    memcpy(m->dyno.previous, m->dyno.points, sizeof m->dyno.previous);
    int ok = m->dyno.curve_source &&
             m->dyno.curve_source(m->dyno.user, m->dyno.records[m->dyno.slot], curve);
    if (ok) for (int i=0;i<9;i++) if (!isfinite(curve[i])) { ok=0; break; }
    if (!ok) fe_dyno_apply_ecu(m->dyno.base, &m->dyno.records[m->dyno.slot][23], curve);
    memcpy(m->dyno.curve, curve, sizeof curve);
    m->dyno.elapsed = 0;
    m->dyno.npoints = fe_dyno_chart_points(curve, m->dyno.rpm_min, m->dyno.rpm_max,
                                          dyno_imperial(m), m->dyno.points, 32);
}
static void dyno_input(FeMenu *m, int in) {
    int page = m->dyno.page;
    if (in == FES_IN_BACK) {
        if (page == 0) {
            if (m->dyno.save && m->dyno.save(m->dyno.user, &m->dyno.records[0][0]) != 0) {
                set_status(m, "%s", "Could not save tuning"); return;
            }
            fem_open_crib(m);
        } else if (page == 1 || page == 4) dyno_page(m, 0);
        else if (page == 2) dyno_page(m, 1);
        else if (page == 3) dyno_page(m, 2);
        else dyno_page(m, 4);
        return;
    }
    if (page == 3 && (m->dyno.category == 4 || m->dyno.category == 5)) {
        if (in == FES_IN_LEFT || in == FES_IN_RIGHT) {
            int delta = in == FES_IN_LEFT ? -1 : 1;
            m->dyno.row = (m->dyno.row + delta + 9) % 9; /* 0x522eb0 wraps the graph list */
        } else if (in == 5 || in == 6) {
            int offset = dyno_offset(m->dyno.category, m->dyno.row);
            uint8_t *v = &m->dyno.records[m->dyno.slot][offset];
            FeDynoGraph *graph = &m->dyno.graph[m->dyno.slot][m->dyno.category - 4];
            if (graph->valid) {
                int start = dyno_offset(m->dyno.category, 0);
                fe_dyno_graph_step(graph, m->dyno.row, in == 5 ? 1 : -1,
                                   &m->dyno.records[m->dyno.slot][start]);
                for (int i = 0; i < 9; ++i)
                    m->dyno.slider[m->dyno.slot][start+i] = m->dyno.records[m->dyno.slot][start+i];
            } else {
                if (in == 5 && *v < 200) ++*v;
                if (in == 6 && *v > 0) --*v;
                m->dyno.slider[m->dyno.slot][offset] = *v;
            }
        }
        return;
    }
    if (page == 3 && m->dyno.category == 6) {
        if ((in == FES_IN_LEFT || in == FES_IN_RIGHT) && (m->dyno.available & (1u << 16))) {
            uint8_t *v = &m->dyno.records[m->dyno.slot][16];
            if (m->dyno.nos.valid) {
                fe_dyno_nos_step(&m->dyno.nos, &m->dyno.slider[m->dyno.slot][16],
                                 v, &m->dyno.records[m->dyno.slot][17],
                                 in == FES_IN_LEFT ? -1 : 1);
            } else {
                if (in == FES_IN_LEFT && *v > 0) --*v;
                if (in == FES_IN_RIGHT && *v < 200) ++*v;
                m->dyno.slider[m->dyno.slot][16] = *v;
            }
        }
        return;
    }
    if (page == 3 && (in == FES_IN_LEFT || in == FES_IN_RIGHT)) {
        int offset = dyno_offset(m->dyno.category, m->dyno.row);
        uint8_t *v = &m->dyno.records[m->dyno.slot][offset];
        if (m->dyno.category <= 3) {
            FeDynoGear *gear = &m->dyno.gear[m->dyno.slot];
            if (offset >= 10 && offset <= 15 && gear->valid) {
                if (fe_dyno_gear_step(gear, gear->final_drive, offset-10,
                                      in == FES_IN_LEFT ? -1 : 1,
                                      &m->dyno.records[m->dyno.slot][10]))
                    for (int i=0;i<6;i++) m->dyno.slider[m->dyno.slot][10+i] = m->dyno.records[m->dyno.slot][10+i];
                return;
            }
            float *value = &m->dyno.slider[m->dyno.slot][offset];
            FeDynoScalar *scalar = &m->dyno.scalar[dyno_param(m->dyno.category, m->dyno.row)];
            if (scalar->valid) {
                float raw = fmaxf(scalar->low, fminf(scalar->high, *value +
                    (in == FES_IN_LEFT ? -1.f : 1.f) * (100.f*0.03333333507180214f)));
                if (fe_dyno_scalar_step(scalar, value, v, in == FES_IN_LEFT ? -1 : 1) && offset == 9)
                    gear->final_drive = scalar->base + (raw-100.f)*.01f*scalar->width;
            } else {
                /* Fallback when the physical interval or display conversion is unknown. */
                *value = fe_dyno_slider_move(*value, fe_dyno_slider_step(0, 200), 0, 200,
                                             in == FES_IN_LEFT ? -1 : 1);
                *v = (uint8_t)(*value + 0.5f);
                *value = *v;
                if (offset == 9) gear->valid = 0;
            }
        }
        return;
    }
    if (in == FES_IN_LEFT || in == FES_IN_RIGHT || in == 5 || in == 6) {
        int direction = (in == FES_IN_LEFT || in == 5) ? -1 : 1;
        int count = page == 0 ? 2 : page == 1 ? 5 : page == 2 ? 7 : page == 3 ? dyno_rows[m->dyno.category] : 1;
        int *selected = page == 3 ? &m->dyno.row : &m->dyno.selected;
        int next = *selected + direction;
        if (page == 3) while (next >= 0 && next < count && !dyno_row_available(m, m->dyno.category, next)) next += direction;
        if (next >= 0 && next < count) *selected = next;
        return;
    }
    if (in != FES_IN_ACCEPT) return;
    if (page == 0) { if (m->dyno.selected) dyno_run(m); dyno_page(m, m->dyno.selected ? 4 : 1); }
    else if (page == 1) { m->dyno.slot = m->dyno.selected; dyno_page(m, 2); }
    else if (page == 2 && dyno_category_available(m, m->dyno.selected)) {
        m->dyno.category = m->dyno.selected; m->dyno.row = 0;
        while (!dyno_row_available(m, m->dyno.category, m->dyno.row)) ++m->dyno.row;
        if (m->dyno.category == 6 && (m->dyno.available & (1u << 16))) m->dyno.row = 1;
        dyno_page(m, 3);
    }
}

/* Both boot and Profile Manager enter here. Keyboard users get the retail PC
 * name dialog (0x556490); touch/pad retain UI_VirtualKeyboard [assumed device policy]. */
static void profile_create(FeMenu *m, int boot) {
    m->profile_action=0;m->editing=1;m->delete_confirm=0;m->edit_name[0]=0;
    m->boot_create_return=boot;
    if (!m->name_keyboard_page) {
        GdSpec spec; gd_spec(&spec, GD_CREATE_PROFILE, NULL); spec.entry=m->edit_name;
        gd_open(&m->prof_create, &spec);
    }
    build_screen(m);
#ifdef N2_IOS
    if (m->prof_create.open)                     /* a physical keyboard; the keyboard page must not raise the system's own */
#endif
    SDL_StartTextInput();
}
static void boot_create(FeMenu *m) {
    fem_open(m,FEM_SCR_PROFILE);
    profile_create(m,1);
    if(!m->visual){memset(&m->prof_create,0,sizeof m->prof_create);m->editing=0;m->profile_action=-1;m->boot_create_return=0;SDL_StopTextInput();fem_open(m,FEM_SCR_MAIN);}
}

static void perf_request(FeMenu *m, FemRequest *req) {
    req->kind = FEM_REQ_PERF_BUY;
    req->perf_cat = m->perf.buy_cat; req->perf_lvl = m->perf.buy_lvl; req->perf_comp = m->perf.buy_comp;
    m->locked = 1;
}
/* The Performance Shop's question and refusals (0x558790, 0x558430). Without the dialog art they stay in the header. */
static void perf_dialog(FeMenu *m) {
    uint32_t notice = fpr_notice(&m->perf);
    int question = m->perf.confirm && m->perf.msg == FEP_MSG_CONFIRM;
    if (!m->visual || m->locked || m->perf.asked || (!question && !notice)) return;
    GdSpec spec;
    gd_spec(&spec, question ? GD_LOT_PURCHASE : GD_NOTICE, NULL);
    spec.message_key = question ? fpr_question(&m->perf) : notice;
    spec.message = gv_text(&m->assets, spec.message_key, "");
    gd_spec_fit(&spec, GD_FAM_GENERIC);
    gd_open(&m->map_confirm, &spec);
    if (gv_dialog_open(&m->map_confirm_v, &m->assets, &m->map_confirm)) { m->perf.asked = 1; gv_screen_dim(&m->scr, 1); }
    else memset(&m->map_confirm, 0, sizeof m->map_confirm);
}

/* A shop's question (Yes / No, for a `layer` Change / Remove) or a message with one button, over the shop's screen. */
static int shop_box(FeMenu *m, uint32_t key, int question, int layer) {
    GdSpec spec;
    gd_spec(&spec, question ? GD_LOT_PURCHASE : GD_NOTICE, NULL);
    spec.message_key = key;
    spec.message = gv_text(&m->assets, key, "");
    if (layer) {
        spec.label_key[0] = 0x548b4385u; spec.label[0] = "Change";
        spec.label_key[1] = 0x7758f62du; spec.label[1] = "Remove";
        spec.initial_focus = 0;
        spec.back_cancels = 1;
    }
    gd_spec_fit(&spec, GD_FAM_GENERIC);
    gd_open(&m->map_confirm, &spec);
    if (gv_dialog_open(&m->map_confirm_v, &m->assets, &m->map_confirm)) { gv_screen_dim(&m->scr, 1); return 1; }
    memset(&m->map_confirm, 0, sizeof m->map_confirm);
    return 0;
}
static void paint_dialog(FeMenu *m) {
    int question = m->paint.confirm && m->paint.msg == FPT_MSG_CONFIRM;
    uint32_t key = question ? 0x44b7167fu : m->paint.msg == FPT_MSG_NO_FUNDS ? 0xd1ac60beu : m->paint.msg == FPT_MSG_OWNED ? 0xda15d7e5u : 0;
    if (m->visual && !m->locked && !m->paint.asked && key) m->paint.asked = shop_box(m, key, question, 0);
}
static void garage_dialog(FeMenu *m) {
    int notice;
    uint32_t key = feg_question(m->garage, &notice);
    if (m->visual && !m->garage_asked && key) feg_asked(m->garage, m->garage_asked = shop_box(m, key, !notice, 0));
}

/* The vinyl shop's questions and refusals: Yes / No, or Change / Remove on a layer that wears one (0x563100). */
static void vinyl_dialog(FeMenu *m) {
    uint32_t question = fvt_question(&m->vinyl), key = question ? question : fvt_notice(&m->vinyl);
    if (m->visual && !m->locked && !m->vinyl.asked && key)
        m->vinyl.asked = shop_box(m, key, question != 0, question && m->vinyl.page == FVT_PAGE_LAYER);
}
static void vinyl_request(FeMenu *m, FemRequest *req) {
    req->kind = FEM_REQ_VINYL_BUY; req->vinyl = m->vinyl.req;
    fvt_settle(&m->vinyl); m->locked = 1;
}

FemRequest fem_update(FeMenu *m, float seconds) {
    FemRequest req;
    memset(&req, 0, sizeof req);
    if (!fem_is_open(m)) return req;
    if(m->lan_text>=4 && lan_state(m->lan.net)!=LAN_LOBBY)lan_text_done(m,0);
    if(m->lan_text==3 && (lan_state(m->lan.net)!=LAN_JOINING ||
       lan_join_step(m->lan.net)!=LAN_NEED_PASSWORD)) {
        lan_text_done(m,0); lan_say(m,0,"The room is no longer available.");
    }
    if(m->save_ask==FLN_COMPARE_PIN && (lan_state(m->lan.net)!=LAN_JOINING ||
       lan_join_step(m->lan.net)!=LAN_COMPARE) && m->prof_del.open && !m->prof_del.closing)
        gd_input(&m->prof_del,GD_IN_BACK);
    float ms = seconds > 0 ? seconds * 1000.0f : 0.0f;
    if (m->screen == FEM_SCR_DYNO && m->dyno.page == 4 && seconds > 0) m->dyno.elapsed += seconds;
    m->ui_ms += ms;
    m->ui.time_ms = m->ui_ms;
    if (m->crib_save_open) {
        if (m->crib_save.page == FCS_CLOSED) {
            fcsv_close(&m->crib_save_v);
            m->crib_save_open = 0;
        } else {
            if (fcs_take_write(&m->crib_save)) req.kind = FEM_REQ_CRIB_SAVE_WRITE;
            fcsv_sync(&m->crib_save_v, &m->assets, &m->crib_save, ms);
        }
        views_update(m, ms);
        return req;
    }
    if (m->prof_create.open) {
        gd_update(&m->prof_create, seconds);
        GdResult answer=gd_poll(&m->prof_create);
        if (answer != GD_RES_NONE) {
            gv_dialog_close(&m->prof_create_v);
            if (answer == GD_RES_FIRST) {
                edit_commit(m);
                if (m->editing) {                 /* invalid/duplicate: keep the name editable */
                    GdSpec spec; gd_spec(&spec,GD_CREATE_PROFILE,NULL); spec.entry=m->edit_name;
                    gd_open(&m->prof_create,&spec);
                }
            } else {
                int boot=m->boot_create_return;
                m->boot_create_return=0;m->editing=0;SDL_StopTextInput();
                fem_open(m,boot?FEM_SCR_MAIN:FEM_SCR_PROFILE);
            }
        }
        views_update(m,ms);
        return req;
    }
    /* The profile-delete modal runs its own loop: the retail question (all input
     * through gd_*) and its exit animation, then the answer is polled out here.
     * m->locked keeps every other consumer away while the question is up or a
     * no-hook delete waits on the host. */
    if (m->prof_del.open || m->prof_del.closing || m->prof_del_v.open || m->prof_del_wait) {
        gd_update(&m->prof_del,seconds);
        /* The answer frame is the one gd_update ends the exit on (delivered set,
         * open/closing cleared): prof_del_poll consumes it there, so the caller
         * sees the request in the same update and a later frame can never drain
         * `delivered` first. A settled state with the view still up (an exit that
         * never armed) hands the list its input back. */
        if (!m->prof_del.open && !m->prof_del.closing) {
            FemRequest dr=prof_del_poll(m);
            if(dr.kind!=FEM_REQ_NONE)req=dr;
        }
        views_update(m,ms);
        return req;
    }
    if (m->map_confirm.open || m->map_confirm.closing) {
        gd_update(&m->map_confirm,seconds);
        if (!m->map_confirm.open && !m->map_confirm.closing) {
            int boot=m->map_confirm.spec.kind==GD_NEW_PROFILE, quit=m->map_confirm.spec.kind==GD_FE_QUIT;
            GdResult answer=gd_poll(&m->map_confirm);
            gv_dialog_close(&m->map_confirm_v);
            if(m->screen==FEM_SCR_CAREER_PERF && m->perf.asked) {
                m->perf.asked=0; gv_screen_dim(&m->scr,0);
                if(m->map_confirm.spec.kind!=GD_LOT_PURCHASE) m->perf.msg=FEP_MSG_NONE;
                else if(fpr_input(&m->perf,answer==GD_RES_FIRST?FES_IN_ACCEPT:FES_IN_BACK)==FEP_EV_BUY) perf_request(m,&req);
            } else if(m->screen==FEM_SCR_CAREER_PAINT && m->paint.asked) {
                m->paint.asked=0; gv_screen_dim(&m->scr,0);
                if(m->map_confirm.spec.kind!=GD_LOT_PURCHASE) m->paint.msg=FPT_MSG_NONE;
                else if(fpt_input(&m->paint,answer==GD_RES_FIRST?FES_IN_ACCEPT:FES_IN_BACK)==FPT_EV_BUY) {
                    req.kind=FEM_REQ_PAINT_BUY; req.paint_index=m->paint.buy_index; m->locked=1;
                }
            } else if(m->screen==FEM_SCR_GARAGE && m->garage_asked) {
                m->garage_asked=0; feg_asked(m->garage,0); gv_screen_dim(&m->scr,0);
                if(m->map_confirm.spec.kind!=GD_LOT_PURCHASE) feg_seen(m->garage);
                else if(feg_input(m->garage,answer==GD_RES_FIRST?FES_IN_ACCEPT:FES_IN_BACK)==1) build_screen(m);
            } else if(m->screen==FEM_SCR_CAREER_VINYL && m->vinyl.asked) {
                m->vinyl.asked=0; gv_screen_dim(&m->scr,0);
                if(m->map_confirm.spec.kind!=GD_LOT_PURCHASE) m->vinyl.msg=FVT_MSG_NONE;
                else if(m->vinyl.page==FVT_PAGE_LAYER && answer==GD_RES_FIRST) { fvt_change(&m->vinyl); build_screen(m); }
                else {
                    int yes=answer==(m->vinyl.page==FVT_PAGE_LAYER?GD_RES_SECOND:GD_RES_FIRST);
                    FvtEvent ev=FVT_EV_NONE;
                    if(yes)ev=fvt_input(&m->vinyl,FES_IN_ACCEPT);
                    else fvt_decline(&m->vinyl);
                    if(ev==FVT_EV_BUY || ev==FVT_EV_REMOVE) vinyl_request(m,&req);
                }
            } else if(m->map_confirm.spec.kind==GD_SMS_DELETE) {
                if(answer==GD_RES_FIRST && m->sms.n && m->sms_delete) {
                    const FeSmsItem *item=fe_sms_text(&m->sms);
                    uint32_t hash=cd_hash(item->name);
                    if(m->sms_delete(m->sms_user,hash)) {
                        int old=m->sms.sel;
                        if(m->sms.item[old].unread && m->sms.unread_total>0) m->sms.unread_total--;
                        memmove(&m->sms.item[old],&m->sms.item[old+1],(size_t)(m->sms.n-old-1)*sizeof m->sms.item[0]);
                        m->sms.n--; m->sms.sel=0;
                        for(int i=0;i<m->sms.n;i++) if(cd_hash(m->sms.item[i].name)==m->sms_last_opened) { m->sms.sel=i; break; }
                    } else snprintf(m->status,sizeof m->status,"SMS deletion could not be saved");
                }
            } else if(quit) {
                if(answer==GD_RES_FIRST) { req.kind=FEM_REQ_QUIT; m->locked=1; }
                else if(m->screen==FEM_SCR_MAIN) fem_open(m,FEM_SCR_MAIN);   /* its carousel took the Back */
            } else if(m->map_confirm.spec.kind==GD_CAREER_OVERWRITE) {
                if(answer==GD_RES_FIRST) {
                    req.kind=FEM_REQ_CAREER; req.event_id=1;
                    snprintf(req.car,sizeof req.car,"%s",m->cur_car); m->locked=1;
                } else fem_open(m,FEM_SCR_CAREER);
            } else if(boot) {
                m->boot_prompt=0;
                if(answer==GD_RES_FIRST) {   /* Yes: the profile Create flow, then back to Main */
                    if(m->screen==FEM_SCR_TITLE)m->boot_want_create=1;   /* the showroom loads first */
                    else boot_create(m);
                }
            } else if(answer==GD_RES_FIRST) {
                if(m->map_confirm.spec.kind==GD_MAP_GPS_OFF) req.kind=FEM_REQ_CLEAR_DESTINATION;
                else { req.kind=FEM_REQ_SET_DESTINATION; req.destination=m->map_pending; }
            }
        } else if(m->map_confirm_v.open) gv_dialog_sync(&m->map_confirm_v,&m->map_confirm,ms);
        views_update(m,ms);
        return req;
    }
    if(m->screen==FEM_SCR_OPTIONS) {
        if(m->controls.sample && om_controls_capturing(&m->options)) {      /* a pad capture reads the device each frame */
            int pad=m->options.cm.dev[m->options.cm.cur].pad;
            CbPadSample sample;
            if(pad>=0){m->controls.sample(m->controls.user,pad,&sample);om_pad_frame(&m->options,&sample);}
        }
        om_update(&m->options,seconds);
        if(om_take_apply_request(&m->options))m->apply_flags|=FEM_APPLY_GRAPHICS;
        if(om_take_reinit_request(&m->options))m->apply_flags|=FEM_APPLY_REINIT;
        if(om_take_profile_request(&m->options))m->apply_flags|=FEM_APPLY_PROFILE;   /* the hub decides about the file */
        OmEvent event;while((event=om_poll_event(&m->options))!=OM_EV_NONE) {
            if(event==OM_EV_CONTROLS_CHANGED) {
                if(m->controls.bindings && m->profile && m->profile->valid) {
                    cs_pads_store(&m->profile->value, m->controls.bindings);
                    m->apply_flags |= FEM_APPLY_PROFILE;
                }
                if(m->controls.save && m->controls.save(m->controls.user))set_status(m,"%s","could not save the bindings");
                continue;
            }
            if(event==OM_EV_LEAVE_TO_PAUSE || event==OM_EV_RESUME_GAME){fem_open(m,FEM_SCR_MAIN);options_left(m);break;}
            if(event==OM_EV_LEAVE_TO_HUB){OmConfig cfg;om_config_default(&cfg,OM_CTX_FRONTEND);cfg.unset_level=5;cfg.resolution=m->resolution;cfg.profile=m->profile && m->profile->valid?&m->profile->value:NULL;om_open_hub(&m->options,&cfg,&m->graphics,&m->caps,m->store_open?&m->store:NULL);}
        }
        if(m->screen==FEM_SCR_OPTIONS && m->opt_shown!=om_screen(&m->options))build_screen(m);
    }
    int in=m->pending_input;m->pending_input=0;
    in = dyno_repeat(m, seconds, in);
    if(m->screen==FEM_SCR_SMS && in && !m->locked) {
        if(in==FEM_IN_DELETE) {
            if(!fe_sms_showing(&m->sms) && m->sms.n && m->sms_delete) {
                GdSpec spec; gd_spec(&spec,GD_SMS_DELETE,NULL); gd_open(&m->map_confirm,&spec);
                if(m->visual && !gv_dialog_open(&m->map_confirm_v,&m->assets,&m->map_confirm)) {
                    snprintf(m->status,sizeof m->status,"SMS confirmation unavailable");
                    memset(&m->map_confirm,0,sizeof m->map_confirm);
                }
            }
        } else if(in==FES_IN_BACK) {
            gv_nav_notify(GV_NAV_BACK);
            if(fe_sms_showing(&m->sms)){fe_sms_close(&m->sms);build_screen(m);}
            else {req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        } else if(in==FES_IN_ACCEPT) {
            if(fe_sms_showing(&m->sms)){gv_nav_notify(GV_NAV_ACCEPT);req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
            else if(m->sms.n) {
                const FeSmsItem *it=fe_sms_text(&m->sms);
                if(m->sms_read && m->sms_read(m->sms_user,cd_hash(it->name))) {
                    gv_nav_notify(GV_NAV_ACCEPT);m->sms_last_opened=cd_hash(it->name);fe_sms_open(&m->sms);m->sms_scroll=0;
                    char key[64];snprintf(key,sizeof key,"%s_BODY",it->name);
                    snprintf(m->sms_body,sizeof m->sms_body,"%s",gv_text(&m->assets,ug_hash_upper(key),it->body));
                    snprintf(m->sms_subject,sizeof m->sms_subject,"%s",it->subject);
                    int at=cd_find_sms(m->sms_cd,cd_hash(it->name));
                    snprintf(m->sms_sender,sizeof m->sms_sender,"%s",at>=0?gv_text(&m->assets,m->sms_cd->sms[at].sender,""):"");
                    build_screen(m);
                } else snprintf(m->status,sizeof m->status,"SMS read could not be saved");
            }
        } else if(!fe_sms_showing(&m->sms))fe_sms_select(&m->sms,in==FES_IN_LEFT || in==5?-1:1);
        else {
            int next=m->sms_scroll+(in==FES_IN_LEFT || in==5?-1:1);
            if(next>=0 && next<=m->sms_lines-SMS_VISIBLE)m->sms_scroll=next;
        }
    }
    if(m->screen==FEM_SCR_WORLD_MAP && in && !m->locked) {
        int deactivate=m->visual && m->map_guidance && in==FES_IN_ACCEPT;
        int event=deactivate?FWM_EV_CONFIRM:
            (m->visual || in==FES_IN_BACK)?fwm_input(&m->world_map,in,&req.destination):FWM_EV_NONE;
        if(event==FWM_EV_CONFIRM){
            gv_nav_notify(GV_NAV_ACCEPT);
            GdSpec spec; m->map_pending=req.destination; gd_spec(&spec,deactivate?GD_MAP_GPS_OFF:GD_MAP_GPS,NULL);
            gd_open(&m->map_confirm,&spec);
            if(m->visual && !gv_dialog_open(&m->map_confirm_v,&m->assets,&m->map_confirm)) {
                snprintf(m->status,sizeof m->status,"world map confirmation unavailable");
                memset(&m->map_confirm,0,sizeof m->map_confirm);
            }
        }
        else if(event==FWM_EV_LEAVE){gv_nav_notify(GV_NAV_BACK);req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
    }
    if(m->screen==FEM_SCR_GARAGE) {
        int event=in&&(m->visual||in==FES_IN_BACK)?feg_input(m->garage,in):0;
        if (in == FES_IN_ACCEPT && feg_locked(m->garage)) gv_nav_notify(GV_NAV_ERROR);
        if (event && (in == FES_IN_BACK || in == FES_IN_ACCEPT))
            gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
        if(event==2 && m->visual_return_paint) {
            m->visual_return_paint=0;
            m->paint.shop.bank=m->visual_state->bank;
            fem_open(m,FEM_SCR_CAREER_PAINT);
            in=0;
        }
        else if(event==2 && m->career_garage){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}   /* M6: back to roam, not Main */
        else if (event == 2) {
            fem_open(m, m->qr_garage ? FEM_SCR_QR_CAR : FEM_SCR_MAIN);
            in = 0;
        }
        else if(event==1||feg_advance(m->garage,seconds))build_screen(m);
        if(m->screen==FEM_SCR_GARAGE && event!=2)garage_dialog(m);
    }
    /* Task AS: Status family and magazine covers. Both are page-enum flows whose state machine emits
     * one "leave the family" event (FSTAT_EV_BACK from Status master / FMAG_EV_BACK from Magazine
     * select); the host answers with FEM_REQ_CAREER_ROAM like the other career sub-screens. A page
     * change (tab open on Status, cover open on Magazine) is the cue to reload the package.
     * These two screens are entirely state-machine-driven -- every input (tabs, cover open/close,
     * leave) has a plain-logic meaning, not an authored-art gesture -- so they take input whenever
     * the screen is up; the m->visual test in the neighbouring screens gates art-only behaviour. */
    if(m->screen==FEM_SCR_CAREER_STATUS && in && !m->locked) {
        FstatPage before=fstat_page(&m->status_scr);
        int confirmed = m->status_scr.confirm_quit;
        FstatEvent ev=fstat_input(&m->status_scr,in);
        if ((in == FES_IN_BACK || in == FES_IN_ACCEPT) &&
            (ev == FSTAT_EV_BACK || before != fstat_page(&m->status_scr) || confirmed != m->status_scr.confirm_quit))
            gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
        if(ev==FSTAT_EV_BACK){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        /* A page switch reloads the package (its filename encodes the page). The MASTER tab
         * highlight is a visual state inside that package, so it needs an explicit rebuild; the
         * sub-pages keep their highlight-free chrome and sync writes values each frame. */
        else if(fstat_page(&m->status_scr)!=before || in==FES_IN_LEFT || in==FES_IN_RIGHT)build_screen(m);
    }
    if (m->screen == FEM_SCR_AWARD && in && !m->locked) {
        if (in == FES_IN_BACK || (in == FES_IN_ACCEPT && m->award_page == CR_AWARD_REWARD)) {
            gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
            req.kind = FEM_REQ_AWARD_CLOSE;
        } else if (in == FES_IN_ACCEPT && (m->award_page != CR_AWARD_CHOOSE || m->award_count)) {
            gv_nav_notify(GV_NAV_ACCEPT);
            req.kind = FEM_REQ_AWARD_CONFIRM;
            req.event_id = m->award_choice;
        } else if (m->award_page == CR_AWARD_CHOOSE && m->award_count &&
                   (in == FES_IN_LEFT || in == FES_IN_RIGHT || in == 5 || in == 6)) {
            int delta = (in == FES_IN_LEFT || in == 5) ? -1 : 1;
            m->award_choice = (m->award_choice + delta + m->award_count) % m->award_count;
            if (m->visual) award_text(&m->scr, 0x5e7b09c9u, m->award_choices[m->award_choice].name);
        }
    }
    if(m->screen==FEM_SCR_MAGAZINE && in && !m->locked) {
        FmagPage before=fmag_page(&m->magazine);
        FmagEvent ev=fmag_input(&m->magazine,in);
        if ((in == FES_IN_BACK || in == FES_IN_ACCEPT) && (ev == FMAG_EV_BACK || before != fmag_page(&m->magazine)))
            gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
        if(ev==FMAG_EV_BACK){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        else if(fmag_page(&m->magazine)!=before || in==FES_IN_LEFT || in==FES_IN_RIGHT)build_screen(m);
    }

    if ((m->screen == FEM_SCR_CAREER || m->screen == FEM_SCR_QR_CAR || m->screen == FEM_SCR_QR_MODE || m->screen == FEM_SCR_QR_TRACK || m->screen == FEM_SCR_QR_OPTIONS || m->screen == FEM_SCR_CAREER_LOT) &&
        in == FEM_IN_QUIT && m->allow_quit && !m->locked && !fem_lot_confirming(m)) {
        fem_ask_quit(m);
        in = 0;
    }
    if (m->screen==FEM_SCR_QR_CAR && in==FEM_IN_DELETE && !m->locked && m->choice.customize &&
        !m->choice.owned_filter && m->choice.car_filter==FEM_CAR_CUSTOM) {
        GdSpec spec;gd_spec(&spec,GD_DEFAULTS,NULL);
        spec.message_key=0x367161f5u;spec.message="Would you like to delete this customized car?";
        gd_open(&m->prof_del,&spec);m->save_ask=6;m->prof_del_click=0;m->locked=1;in=0;
    }
    if (m->screen == FEM_SCR_QR_CAR && !m->choice.owned_filter && !m->locked) {
        if (in == FES_IN_ACCEPT && m->choice.customize) in = FEM_IN_CUSTOMIZE;
        if (in) m->qr_customize_pending = in == FEM_IN_CUSTOMIZE && m->visual;
        if (m->qr_customize_pending && fem_showroom_car_ready(m, m->cur_car)) {
            fem_open(m, FEM_SCR_GARAGE);
            in = 0;
        }
    }
    if (m->lan_step == 3 && !fln_can_edit(&m->lan)) { fem_open(m, FEM_SCR_LAN_ROOM); in = 0; }
    if(m->screen>=FEM_SCR_QR_TRACK && m->screen<=FEM_SCR_QR_CAR && in) {
        if(in==FES_IN_BACK) {
            gv_nav_notify(GV_NAV_BACK);
            if(m->screen==FEM_SCR_QR_CAR && m->choice.customize)fem_open(m,FEM_SCR_MAIN);
            else if(m->screen==FEM_SCR_QR_CAR && m->choice.split==2) {
                m->choice.split=1;m->choice.car_index=m->split_car;m->choice.car_filter=m->split_setup;m->car_setup=m->split_setup;fem_open(m,FEM_SCR_QR_CAR);
            }
            else if(m->screen==FEM_SCR_QR_CAR && m->choice.owned_filter) { req.kind=FEM_REQ_CRIB_CAR; m->locked=1; }
            else if(m->lan_step==3 && m->screen==FEM_SCR_QR_TRACK)fem_open(m,FEM_SCR_LAN_ROOM);
            else if(m->screen==FEM_SCR_QR_OPTIONS && m->choice.kind==LAN_RACE_OUTRUN)fem_open(m,FEM_SCR_QR_MODE);
            else if(m->screen==FEM_SCR_QR_CAR && m->lan_step==2)fem_open(m,FEM_SCR_LAN);
            else fem_open(m,m->screen==FEM_SCR_QR_TRACK?FEM_SCR_QR_MODE:m->screen==FEM_SCR_QR_OPTIONS?FEM_SCR_QR_TRACK:FEM_SCR_QR_OPTIONS);
        }
        else if(in==FES_IN_ACCEPT && m->visual) {
            if(m->screen==FEM_SCR_QR_CAR && m->choice.owned_filter){gv_nav_notify(GV_NAV_ACCEPT);req.kind=FEM_REQ_CRIB_CAR;snprintf(req.car,sizeof req.car,"%s",m->choice.cat->car[m->choice.car_index].name);m->locked=1;}
            else if(m->screen==FEM_SCR_QR_CAR && m->choice.split==1) {
                gv_nav_notify(GV_NAV_ACCEPT);m->split_car=m->choice.car_index;m->split_setup=m->car_setup;m->choice.split=2;m->choice.car_filter=FEM_CAR_STOCK;m->car_setup=FEM_CAR_STOCK;m->choice.filter_ready=1;fem_open(m,FEM_SCR_QR_CAR);
            }
            else if(m->screen==FEM_SCR_QR_CAR && m->lan_step){gv_nav_notify(GV_NAV_ACCEPT);lan_car_chosen(m);}
            else if(m->screen==FEM_SCR_QR_CAR) {
                char second[32]="";
                FemCarAuxSnapshot second_aux={0};
                if(m->choice.split==2) {
                    snprintf(second,sizeof second,"%s",m->cat->car[m->choice.car_index].name);
                    const CareerState *state=fem_car_career(m);
                    const GarageConfig *config=state?cr_car_config(state):NULL;
                    if(config) {
                        second_aux.career=1;
                        second_aux.config=*config;
                        if(m->choice.track_career_data)cr_visual_config(state,m->choice.track_career_data,&second_aux.config);
                        for(int i=0;i<3;i++)second_aux.paint[i]=cr_paint_installed(state,i+2);
                        memcpy(second_aux.decal_layout,state->decal_layout[state->active],sizeof second_aux.decal_layout);
                        memcpy(second_aux.decal_part,state->extra_visual[state->active]+CR_DECAL_FIRST,sizeof second_aux.decal_part);
                        memcpy(second_aux.decal_colour,state->decal_colour[state->active],sizeof second_aux.decal_colour);
                    }
                    m->choice.car_index=m->split_car;m->choice.car_filter=m->split_setup;m->car_setup=m->split_setup;
                }
                req=mode_request(m,m->mode_focus);m->locked=req.kind!=0;
                if (m->locked) gv_nav_notify(GV_NAV_ACCEPT);
                memcpy(req.car2,second,sizeof req.car2);
                req.car2_aux=second_aux;
            }
            else if(m->screen==FEM_SCR_QR_TRACK){
                if(fet_selected_unlocked(&m->choice)){gv_nav_notify(GV_NAV_ACCEPT);m->choice.option=0;fem_open(m,FEM_SCR_QR_OPTIONS);}
                else gv_nav_notify(GV_NAV_ERROR);
            }
            else if(m->screen==FEM_SCR_QR_OPTIONS && m->lan_step==1 && fet_password_entry(&m->choice))lan_text_open(m,fet_password_entry(&m->choice),FEM_SCR_QR_OPTIONS);
            else if(m->screen==FEM_SCR_QR_OPTIONS && m->lan_step==1 && !fet_password_valid(&m->choice))lan_password_notice(m);
            else if(m->lan_step==3)lan_event_chosen(m);
            else {gv_nav_notify(GV_NAV_ACCEPT);m->choice.split=m->split;fem_open(m,FEM_SCR_QR_CAR);}
        } else if(in==FES_IN_LEFT || in==FES_IN_RIGHT || in==5 || in==6) {
            int dir=in==FES_IN_LEFT || in==5?-1:1;
            if(m->screen==FEM_SCR_QR_CAR) {
                if(in>=5 && !m->choice.owned_filter) {
                    for(int k=1;k<3;k++) {
                        int filter=(m->choice.car_filter+(dir<0?3-k:k))%3;
                        if(m->choice.split==2 && filter==FEM_CAR_CUSTOM)continue;
                        if(fec_filter(&m->choice,filter)) {
                            m->choice.filter_ready=1;m->car_setup=m->choice.car_filter;m->car_reload=1;break;
                        }
                    }
                } else if(in<5) fec_move(&m->choice,dir);
            }
            else if(m->screen==FEM_SCR_QR_OPTIONS && m->lan_step==1 && in<5 && fet_password_entry(&m->choice))lan_text_open(m,fet_password_entry(&m->choice),FEM_SCR_QR_OPTIONS);
            else {
                fet_move(&m->choice,dir,in>=5,m->screen==FEM_SCR_QR_OPTIONS);
                if(m->screen==FEM_SCR_QR_TRACK)track_remember(m);
            }
        }
    }
    if(m->screen==FEM_SCR_MAIN || m->screen==FEM_SCR_LAN || m->screen==FEM_SCR_LAN_ROOM)lan_pages(m,in,&req);
    if(m->screen==FEM_SCR_CAREER_LOT) {
        int was_open = m->lot.purchase.open, was_closing = m->lot.purchase.closing;
        FelEvent ev = FEL_EV_NONE;
        if (in && !m->locked) {
            /* Owned and unaffordable rows retain their own feedback. */
            int eligible=m->lot.n>0 && !m->lot.car[m->lot.sel].owned &&
                         m->lot.car[m->lot.sel].price<=m->lot.bank;
            if (!was_open && in==FES_IN_ACCEPT && eligible &&
                strcmp(m->cur_car,fel_selected(&m->lot)))
                fel_preview_retry(&m->lot);
            else ev=fel_input(&m->lot,in);
        }
        if (in && !m->locked) {
            if (was_open && !was_closing && m->lot.purchase.closing && (in == FES_IN_ACCEPT || in == FES_IN_BACK))
                gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
            else if (!was_open && in == FES_IN_ACCEPT && m->lot.purchase.open) gv_nav_notify(GV_NAV_ACCEPT);
            else if (!was_open && in == FES_IN_BACK && ev == FEL_EV_LEAVE) gv_nav_notify(GV_NAV_BACK);
            else if (!was_open && ((in == FES_IN_ACCEPT && (m->lot.msg == FEL_MSG_SAME_CAR || m->lot.msg == FEL_MSG_NO_FUNDS)) ||
                                  (in == FES_IN_BACK && m->lot.msg == FEL_MSG_MUST_BUY))) gv_nav_notify(GV_NAV_ERROR);
        }
        if (!was_open && m->lot.purchase.open) {
            m->back_pressed = m->accept_pressed = m->quit_pressed = m->pressed = 0;
            fel_purchase_text(&m->lot, &m->assets);
            if (m->visual && gv_dialog_open(&m->lot_purchase, &m->assets, &m->lot.purchase))
                gv_screen_dim(&m->scr, 1);
            else if (m->visual || m->cat) {
                /* The live host always supplies its catalogue. Only the
                 * catalogue-free logic harness can answer without a view. */
                if (m->visual) fprintf(stderr, "fem: %s\n", m->lot_purchase.scr.status);
                gd_input(&m->lot.purchase, GD_IN_BACK);
            }
        }
        if (m->lot_purchase.open) gv_dialog_sync(&m->lot_purchase, &m->lot.purchase, ms);
        if (fel_advance(&m->lot, seconds) == FEL_EV_BUY) ev = FEL_EV_BUY;
        if (was_open && !m->lot.purchase.open) {
            gv_dialog_close(&m->lot_purchase);
            gv_screen_dim(&m->scr, 0);
        }
        if(ev==FEL_EV_BUY){
            const char *selected=fel_selected(&m->lot);
            if(!selected[0] || strcmp(m->cur_car,selected))
                fel_buy_failed(&m->lot,selected,0);
            else {req.kind=FEM_REQ_LOT_BUY;snprintf(req.car,sizeof req.car,"%s",selected);m->locked=1;}
        }
        else if(ev==FEL_EV_LEAVE){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
    }
    if(m->screen==FEM_SCR_CAREER_PAINT) {
        int was_confirm = m->paint.confirm;
        FptEvent ev=in && !m->locked?fpt_input(&m->paint,in):FPT_EV_NONE;
        if (in && !m->locked && (in == FES_IN_ACCEPT || in == FES_IN_BACK)) {
            if (ev != FPT_EV_NONE || m->paint.msg == FPT_MSG_CONFIRM || (in == FES_IN_BACK && was_confirm && !m->paint.confirm))
                gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
            else if (in == FES_IN_ACCEPT && (m->paint.msg == FPT_MSG_LOCKED || m->paint.msg == FPT_MSG_OWNED || m->paint.msg == FPT_MSG_NO_FUNDS)) gv_nav_notify(GV_NAV_ERROR);
        }
        if(ev==FPT_EV_VISUAL && m->visual_state && m->visual_buy) {
            int target=fpt_visual_target(&m->paint);
            int group=target<0?CR_VIS_DECALS:CR_VIS_COLOURS;
            if(feg_shop(m->garage,CD_SHOP_PAINT,0)) {
                feg_visual_shop(m->garage,m->visual_state,m->visual_data,group,m->visual_buy,m->visual_user);
                if(target<0 || feg_visual_target(m->garage,target)) {
                    m->visual_return_paint=1;
                    fem_open_career_garage(m);
                }
            }
        }
        else if(ev==FPT_EV_VINYL){m->vinyl_from_paint=1;req.kind=FEM_REQ_PAINT_BUY;m->locked=1;}
        else if(ev==FPT_EV_BUY){req.kind=FEM_REQ_PAINT_BUY;req.paint_index=m->paint.buy_index;m->locked=1;}
        else if(ev==FPT_EV_LEAVE){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        else if(ev==FPT_EV_PAGE){fprintf(stderr,"fem: paint shop page %s\n",fpt_package(&m->paint));build_screen(m);}
        if(m->screen==FEM_SCR_CAREER_PAINT)paint_dialog(m);
    }
    if(m->screen==FEM_SCR_SPONSOR) {
        int ev=in && !m->locked?fsp_input(&m->sponsor,in):FSP_NONE;
        if (ev != FSP_NONE && (in == FES_IN_BACK || in == FES_IN_ACCEPT))
            gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
        if(ev==FSP_PAGE)build_screen(m);
        else if(ev==FSP_SIGN){req.kind=FEM_REQ_SPONSOR_SIGN;req.sponsor_index=m->sponsor.index[m->sponsor.sel];m->locked=1;}
        else if(ev==FSP_LEAVE){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
    }
    if(m->screen==FEM_SCR_CAREER_VINYL) {
        FvtEvent ev=in && !m->locked?fvt_input(&m->vinyl,in):FVT_EV_NONE;
        if (in && !m->locked && (in == FES_IN_ACCEPT || in == FES_IN_BACK)) {
            if (ev != FVT_EV_NONE || m->vinyl.msg == FVT_MSG_CONFIRM)
                gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
            else if (in == FES_IN_ACCEPT && (m->vinyl.msg == FVT_MSG_LOCKED || m->vinyl.msg == FVT_MSG_OWNED || m->vinyl.msg == FVT_MSG_NO_FUNDS)) gv_nav_notify(GV_NAV_ERROR);
        }
        if(ev==FVT_EV_BUY || ev==FVT_EV_REMOVE)vinyl_request(m,&req);
        else if(ev==FVT_EV_LEAVE){
            if(m->vinyl_from_paint) {
                m->vinyl_from_paint=0;
                if(m->visual_state)m->paint.shop.bank=m->visual_state->bank;
                fem_open(m,FEM_SCR_CAREER_PAINT);
            } else {req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        }
        else if(ev==FVT_EV_PAGE){fprintf(stderr,"fem: vinyl shop page %d\n",m->vinyl.page);build_screen(m);}
        vinyl_dialog(m);
    }
    if (m->screen == FEM_SCR_DYNO && in && !m->locked) dyno_input(m, in);
    if(m->screen==FEM_SCR_CAREER_PERF) {
        int was_confirm = m->perf.confirm;
        FepEvent ev=in && !m->locked?fpr_input(&m->perf,in):FEP_EV_NONE;
        if (in && !m->locked && (in == FES_IN_ACCEPT || in == FES_IN_BACK)) {
            if (ev != FEP_EV_NONE || m->perf.msg == FEP_MSG_CONFIRM || (in == FES_IN_BACK && was_confirm && !m->perf.confirm))
                gv_nav_notify(in == FES_IN_BACK ? GV_NAV_BACK : GV_NAV_ACCEPT);
            else if (in == FES_IN_ACCEPT && (m->perf.msg == FEP_MSG_LOCKED || m->perf.msg == FEP_MSG_OWNED || m->perf.msg == FEP_MSG_NO_FUNDS)) gv_nav_notify(GV_NAV_ERROR);
        }
        if(ev==FEP_EV_BUY)perf_request(m,&req);
        else if(ev==FEP_EV_LEAVE){req.kind=FEM_REQ_CAREER_ROAM;m->locked=1;}
        else if(ev==FEP_EV_PAGE){fprintf(stderr,"fem: performance shop page %s\n",fpr_package(&m->perf));build_screen(m);}
        perf_dialog(m);
    }
    if (is_logic_screen(m)) {
        fes_update(&m->fes, seconds);
        if (m->fes.exiting) {
            m->exit_wait_ms += ms;
            /* the authored exit script reports completion; without art there is nothing to wait for */
            if (!m->visual || m->scr.exit_done || m->exit_wait_ms >= FE_EXIT_TIMEOUT_MS) fes_exit_complete(&m->fes);
        }
        int id = -1;
        FesEvent ev = fes_poll(&m->fes, &id);
        if (ev == FES_EV_CHOSEN) {
            if (m->screen == FEM_SCR_MAIN) {
                m->main_focus = id;
                if (id == FE_MAIN_LAN && m->lan.net) {
                    if (!lan_available()) { fem_open(m,FEM_SCR_MAIN); lan_say(m,0,"Private rooms are not available in this build."); }
                    else if (lan_search(m->lan.net, LAN_PORT)) fem_open(m, FEM_SCR_LAN);
                    else { fem_open(m,FEM_SCR_MAIN); lan_say(m,0,"The network is not available."); }
                } else if (id == FE_MAIN_CAREER && (m->main_enabled & (1u << FE_MAIN_CAREER))) {
                    m->career_focus = m->career_save ? FE_CAREER_RESUME : FE_CAREER_NEW;
                    fem_open(m, FEM_SCR_CAREER);
                } else if (id == FE_MAIN_QUICK_RACE || id == FE_MAIN_SPLIT_SCREEN) {
                    m->split = id == FE_MAIN_SPLIT_SCREEN;
                    fem_open(m, FEM_SCR_QR_MODE);
                }
                else if(id==FE_MAIN_CUSTOMIZE){m->career_garage=0;m->choice.customize=1;m->choice.split=0;fem_open(m,FEM_SCR_QR_CAR);}
                else if(id==FE_MAIN_OPTIONS)fem_open(m,FEM_SCR_OPTIONS);
                else if(id==FE_MAIN_PROFILE)fem_open(m,FEM_SCR_PROFILE);
                else fem_open(m,FEM_SCR_MAIN);
            } else if (m->screen == FEM_SCR_CRIB) {
                m->crib_focus = id;
                req.kind = FEM_REQ_CRIB; req.event_id = id; m->locked = 1;
            } else if (m->screen == FEM_SCR_CRIB_REWARDS) {
                m->reward_focus = id; req.kind = FEM_REQ_CRIB_REWARD; req.event_id = id; m->locked = 1;
            } else if (m->screen == FEM_SCR_CAREER) {
                m->career_focus = id;
                if (id == FE_CAREER_NEW && m->career_save) {
                    GdSpec spec; gd_spec(&spec, GD_CAREER_OVERWRITE, NULL);
                    fem_open(m, FEM_SCR_CAREER);  /* keep the career page behind the question */
                    gd_open(&m->map_confirm, &spec);
                    if (m->visual) gv_screen_dim(&m->scr, 1);
                } else {
                    req.kind = FEM_REQ_CAREER; req.event_id = id == FE_CAREER_NEW;   /* 1 = new, 0 = resume */
                    snprintf(req.car, sizeof req.car, "%s", m->cur_car); m->locked = 1;
                }
            } else if(m->screen==FEM_SCR_PROFILE) {
                /* Create uses the retail PC name dialog (0x556490) for keyboard input.
                 * Other edits retain the keyboard page; Delete with a host hook opens
                 * the three-button confirmation straight from the list (Task AT). */
                if(m->prof_del.open || m->prof_del.closing) { }   /* a question owns input, exit included; re-arming here would gd_open over the pending answer */
                else if(id==3 && m->prof_del_run) {
                    m->profile_action=3;
                    m->delete_confirm=0;
                    m->edit_name[0]=0;
                    if(m->profile) {
                        /* Prefer the profile the user is actually in; the historic
                         * path deletes m->profile->value.name, so keep parity. */
                        if(m->profile->value.name[0] &&
                           st_profile_status(m->profile->root,m->profile->value.name)==ST_OK)
                            snprintf(m->edit_name,sizeof m->edit_name,"%.*s",ST_NAME_MAX,m->profile->value.name);
                        else if(m->profile->count>0) {
                            int at=m->profile->current;
                            if(at<0||at>=m->profile->count)at=0;
                            snprintf(m->edit_name,sizeof m->edit_name,"%.*s",ST_NAME_MAX,m->profile->names[at]);
                        }
                    }
                    if(!prof_del_open(m)) { m->profile_action=-1; fem_open(m,FEM_SCR_PROFILE); }   /* nothing named: stay on the list */
                }
                else if(id==0)profile_create(m,0);
                else {
                    m->profile_action=id;m->editing=1;m->delete_confirm=0;
                    snprintf(m->edit_name,sizeof m->edit_name,"%.*s",ST_NAME_MAX,id==1 && m->profile?m->profile->value.name:"");
                    build_screen(m);
                    if(!m->visual) {                           /* no keyboard page: fail closed on the list */
                        m->editing=0;m->profile_action=-1;
                        fem_open(m,FEM_SCR_PROFILE);
                    } else {
#ifndef N2_IOS
                        SDL_StartTextInput();
#endif
                    }
                }
            } else {
                m->mode_focus = id;
                if((id==FE_MODE_OUTRUN && m->lan_step) || fe_mode_race_kind(id)>=0)race_mode_chosen(m,id);
                else {req=mode_request(m,id);m->locked=1;}
            }
        } else if (ev == FES_EV_BACK) {
            if (m->screen == FEM_SCR_CRIB_REWARDS) fem_open_crib(m); /* shared back handler 0x543d30–0x54411d */
            else if (m->screen == FEM_SCR_QR_MODE && m->lan_step) fem_open(m, m->lan_step==3?FEM_SCR_LAN_ROOM:FEM_SCR_LAN);   /* 0x4ef1ee */
            else if (m->screen == FEM_SCR_QR_MODE || m->screen==FEM_SCR_PROFILE || m->screen==FEM_SCR_CAREER) fem_open(m, FEM_SCR_MAIN);
            else if (m->allow_quit) fem_ask_quit(m);
            else if (m->screen == FEM_SCR_CRIB) {
                req.kind = FEM_REQ_CRIB; req.event_id = FE_CRIB_MAIN_MENU; m->locked = 1;
            } else fem_open(m, FEM_SCR_MAIN);
        }
    }
    views_update(m, ms);
    return req;
}

/* ---- drawing ---------------------------------------------------------------------------------- */

void fem_set_gauge_car(FeMenu *m,float limiter,float redline,int imperial)
{
    if(!m)return;
    m->gauge_limiter=limiter;
    m->gauge_redline=redline;
    m->gauge_imperial=imperial;
}

static void draw_gauges(FeMenu *m,UgCanvas *cv)
{
    unsigned slot;
    uint32_t key;
    if(!m->visual_data || !fem_visual_preview(m,&slot,&key) || slot<163 || slot>166)return;
    if(!m->gauges_tried) {
        m->gauges_tried=1;
        if(!ug_assets_load_gauges(&m->assets) ||
           !gv_screen_load(&m->gauges,&m->assets,"UI_ChooseCustomHUD.fng"))return;
    }
    GvScreen *s=&m->gauges;
    if(!s->loaded)return;
    s->scene.hide_hint_text=0;
    const CdVisualPart *style=cr_visual_preview_part(m->visual_state,m->visual_data,163,slot,key);
    unsigned hud=style?style->hud_index:0;
    /* 0x5490e6–0x549210 picks the markings from limiter and redline. */
    float rpm=m->gauge_limiter;
    int scale=rpm>=10000?10500:rpm>=9000?9500:rpm>=8000?8500:7500;
    int redline=m->gauge_redline>=scale-1500?scale-1500:scale-2000;
    char lines[40],red[40];
    snprintf(lines,sizeof lines,"3RDPERSON_%dLINES_CUSTOM_%02u",scale,hud);
    snprintf(red,sizeof red,"3RDPERSON_REDLINE_%d",redline);
    /* 0x54901b–0x54909b selects the replacement sheets. The pairs at
       0x53c638–0x53c67b take backing (164), needle (166) and markings (165). */
    static const struct { uint32_t node; const char *family; unsigned colour; } layers[]={
        {0x05d19f25,"TACH_FILL",164}, {0x6d5fe871,"3RDPERSON_TURBOFILL",164},
        {0xf0250dac,"3RDPERSON_RPMDIAL",166}, {0x6d5ece44,"3RDPERSON_TURBODIAL",166},
        {0x1d9051aa,NULL,165}, {0x19c99185,"3RDPERSON_TURBOLINES",165}
    };
    for(int i=0;i<s->scene.n;i++) {
        UgNode *n=s->scene.nodes+i;
        uint32_t id=n->obj->name_hash;
        n->app_hidden=n->obj->type!=UG_OBJ_GROUP;
        n->props.w[UG_P_COLOR+3]=n->obj->color.a;
        n->tex_override=0;
        if(id==0xc6a6d3d9 ||
           id==0xb84589be || id==0xc1d5ff50 || id==0xc3383b63 ||
           id==0x1a33cbb5 || id==0x1a33cbb6 || id==0x61d30442 ||
           id==0x11495cd6 || id==0x11461255)
            n->app_hidden=0;
        if(id==0xc3383b63)n->text_override=gv_text(&m->assets,m->gauge_imperial?0x8569ab44u:0x8569a25fu,m->gauge_imperial?"MPH":"KM/H");
        if(id==0x61d30442)n->tex_override=ug_assets_texture_by_name(&m->assets,red)+1;
        for(unsigned j=0;j<sizeof layers/sizeof *layers;j++) {
            if(id!=layers[j].node)continue;
            char name[40];
            const char *texture=lines;
            if(layers[j].family) {
                snprintf(name,sizeof name,"%s_CUSTOM_%02u",layers[j].family,hud);
                texture=name;
            }
            n->tex_override=ug_assets_texture_by_name(&m->assets,texture)+1;
            n->app_hidden=!n->tex_override;
            const CdVisualPart *part=cr_visual_preview_part(m->visual_state,m->visual_data,
                                                           layers[j].colour,slot,key);
            for(int c=0;c<3;c++)n->props.w[UG_P_COLOR+c]=part?part->rgb[c]:255;
        }
        if((n->obj->type==UG_OBJ_IMAGE || n->obj->type==UG_OBJ_SIMPLEIMAGE) &&
           !n->tex && !n->tex_override)n->app_hidden=1;
        if(n->obj->type==UG_OBJ_TEXT && !n->face)n->app_hidden=1;
    }
    ug_scene_relayout(&s->scene);
    gv_screen_draw(s,&m->ui,cv);
}

/* Entries from the retail builders at 0x53caae, 0x53cb08, 0x557410 and 0x557680. */
static void dyno_apply_carousel(FeMenu *m) {
    static const uint32_t icons[3][7] = {
        {0xd4060fc4u,0xfe1e723eu},
        {0xe9638d3eu,0xaaab31e9u,0x00119144u,0x13a4ceebu,0x3f6495c5u},
        {0x178475e7u,0x01a29ffau,0x214db7cfu,0xd6dc23eeu,0x502abeedu,0x06ef789cu,0x9701bde4u}
    };
    static const uint32_t labels[3][7] = {
        {0xa34e13bdu,0x18d5a136u},
        {0x93fdee74u,0x35102edfu,0xd7162cfau,0x30da61e1u,0x75f903f4u},
        {0xef3772c1u,0xe8da9e62u,0x7ed554d1u,0x6741bf48u,0x135bdd07u,0x5ae08536u,0x135c04dau}
    };
    GvEntry entries[7];
    int page = m->dyno.page, count = page == 0 ? 2 : page == 1 ? 5 : 7;
    if (!m->dyno.bound || page > 2) return;
    for (int i = 0; i < count; i++) {
        entries[i].tex = gv_texture(&m->assets, icons[page][i]);
        entries[i].label = gv_text(&m->assets, labels[page][i], NULL);
    }
    if (page == 2) {
        unsigned available = 0;
        for (int i = 0; i < 7; ++i)
            if (dyno_category_available(m, i)) available |= 1u << i;
        fe_dyno_style(&m->dyno.carousel, &m->scr.scene, available, m->dyno.selected);
    }
    gc_snap_to(&m->dyno.carousel, m->dyno.selected);
    gv_carousel_apply(&m->car_v, &m->dyno.carousel, entries, count, NULL, 0, 0);
    if (m->car_v.title >= 0)
        m->scr.scene.nodes[m->car_v.title].app_hidden = entries[m->dyno.selected].label == NULL;
}

int fem_boot_splash_open(FeMenu *m) {
    if (!(m && m->gl && m->compatible && gv_screen_load(&m->scr, &m->assets, "UG_LS_Splash.fng"))) return 0;
    /* The title's prompt (world y 189) and copyright (y 194) sit inside the 188..226 bottom-strip band
     * whose text the generic loader hides for the mouse hint bar (ugui_scene.c layout); here they ARE
     * the screen's content. */
    m->scr.scene.hide_hint_text = 0;
    m->splash_faded = 0;
    {   /* The authored label 0xf9117c29 is not in the language table, so the node would show the console
         * literal "Please press START to begin"; retail's PC title shows table entry 0x1f182080. */
        int prompt = ug_scene_find_name(&m->scr.scene, 0xc4df3ff2u);
        if (prompt >= 0) m->scr.scene.nodes[prompt].text_override = gv_text(&m->assets, 0x1f182080u, "Press Enter Key");
    }
    ug_scene_update(&m->scr.scene, 0);
    return 1;
}
void fem_boot_splash_draw(FeMenu *m, int w, int h, float dt_ms) {
    static const float black[4] = {0, 0, 0, 1};
    if (!m || !m->scr.loaded) return;
    rhi_cmd_clear_main(black, 1.0f);
    gv_screen_update(&m->scr, dt_ms);
    /* The package's INITIAL scripts leave the prompt group (0x02ddf58c) and the upper gradient pair
     * (0x4c46f86a) at alpha 0 and post ENTER_DONE (0x35f8620b, t=0) to the application; script
     * 0x5b0d9106 on exactly those two groups is the 100 ms fade-in (alpha 0 -> 255 / 200) [data,
     * tools/fng_response_dump.c], so it starts when the screen reports entered, as the other
     * packages' app-started scripts do. The prompt's own looping INITIAL script is the pulse. */
    if (m->scr.enter_done && !m->splash_faded) {
        static const uint32_t fade_in[] = { 0x02ddf58cu, 0x4c46f86au };
        for (int i = 0; i < 2; i++) {
            int node = ug_scene_find_name(&m->scr.scene, fade_in[i]);
            if (node >= 0) ug_scene_start_script(&m->scr.scene, node, 0x5b0d9106u);
        }
        m->splash_faded = 1;
    }
    ug_cv_clear(&m->canvas);
    const UgFace *face = ug_text_face();
    ug_text_set_face(ug_assets_main_face(&m->assets));
    if (gv_screen_draw(&m->scr, &m->ui, &m->canvas) && ug_cv_visual_status(&m->canvas) == UG_VIS_OK)
        ug_gl_render_overlay(m->gl, &m->canvas, w, h);
    ug_text_set_face(face);
}
void fem_boot_splash_close(FeMenu *m) { if (m && m->scr.loaded) gv_screen_free(&m->scr); }

void fem_draw(FeMenu *m, int w, int h) {
    if (!fem_is_open(m) || w <= 0 || h <= 0) return;
    if (!m->showroom_drawn && m->screen != FEM_SCR_AWARD && m->screen != FEM_SCR_GARAGE && m->screen != FEM_SCR_CAREER_LOT && m->screen != FEM_SCR_CAREER_PAINT && m->screen != FEM_SCR_CAREER_PERF && m->screen != FEM_SCR_CAREER_VINYL && m->screen != FEM_SCR_SMS) {   /* 3D car (or, under the SMS panel, the paused world) behind */
        static const float black[4] = { 0, 0, 0, 1 };
        rhi_cmd_clear_main(black, 1.0f);
    }
    if (!m->gl || !m->compatible) return;
    m->bar_n = 0;
    const UgFace *face = ug_text_face();
    const UgSkin *old = ug_kit_skin();
    UgSkin saved;
    if (old) saved = *old;
    const UgAssets *draw_assets=(m->screen==FEM_SCR_SMS || award_ingame(m) || (m->screen==FEM_SCR_SPONSOR && m->sponsor.page!=2))?&m->sms_assets:&m->assets;
    ug_text_set_face(ug_assets_main_face(draw_assets));
    ug_kit_set_skin((m->screen==FEM_SCR_SMS || award_ingame(m) || (m->screen==FEM_SCR_SPONSOR && m->sponsor.page!=2))?&m->sms_skin:&m->skin);
    UgCanvas *cv = &m->canvas;
    ug_cv_clear(cv);
    if (m->screen == FEM_SCR_AWARD && m->award_page == CR_AWARD_REWARD && m->award_photo) {
        const UgTexture *photo = &m->assets.tex.t[m->award_photo - 1];
        float view_scale = fminf(w / UG_SCREEN_W, h / UG_SCREEN_H);
        float photo_scale = fminf((float)w / photo->w, (float)h / photo->h) / view_scale;
        float half_w = 0.5f * photo->w * photo_scale, half_h = 0.5f * photo->h * photo_scale;
        ug_cv_image(cv, -half_w, -half_h, half_w, half_h, 0, 0, 1, 1,
                    m->award_photo, UG_RGBA(255,255,255,255));
        ug_gl_render_overlay(m->gl, cv, w, h);
        ug_cv_clear(cv);
    }
    if (m->screen == FEM_SCR_AWARD && m->award_page == CR_AWARD_REWARD && m->cover_back.loaded &&
        (!m->award_photo || !m->award_photo_has_back)) {
        if (gv_screen_draw(&m->cover_back, &m->ui, cv))
            ug_gl_render_overlay(m->gl, cv, w, h);
        ug_cv_clear(cv);
    }
    if (m->screen == FEM_SCR_LOADING) {
        /* Retail's career-start loader [data, reports/parity/retail-emu/ref-retail-loading.png - the
         * retail executable under the project's Wine rig] is the PC_load art edge to edge, undimmed,
         * with the authored 'LOADING' caption and its two green bars on top of it. The previous read
         * of the target (the darker retail-loading-a frame) said "nothing else on screen"; against
         * the real career-start frame the caption belongs, so only what genuinely cannot be drawn as
         * authored is hidden here: node 0xc51ce6f1 stores 0x55555555 in its UV1 property (90/170 in
         * the 16-bit fixed point ug_fng_value decodes), so its own quad covers only half the sheet,
         * and PC_LOAD ships as a 1024x1024 pack texture with a 640x480 content band
         * [data, docs/parity/FE-BACKDROP.md], which the authored 0..1 UVs would squish. So the art is
         * drawn here from the cover helper (full-bright, any aspect) and that node is hidden; the
         * caption and the bars keep their authored z (70/100) over the art's 110, because
         * ug_scene_draw sorts back to front, which is how retail stacks them.
         *
         * The key-list (0xaf4a85eb) and tip/chrome (0x164e7598) groups sit at sheet rows 528..897,
         * below the 480-tall layout, and stay hidden: the whole-window viewport lets them in, so
         * clipping them is this screen's one piece of framing. */
        static const uint32_t load_hide[] = { 0xc51ce6f1u, 0xaf4a85ebu, 0x164e7598u };
        if (m->visual && m->scr.loaded && !m->load_art_hidden) {
            m->load_art_hidden = fem_hide_nodes(&m->scr, load_hide, (int)(sizeof load_hide / sizeof *load_hide)) > 0;
            if (m->load_art_hidden) ug_scene_relayout(&m->scr.scene);
        }
        febd_draw_cover_zoom(cv, ug_assets_texture_for(&m->assets, "PC_load.tga") + 1, w, h, 255, 0.0f,
                             febd_cover_zoom(w, h));
    } else if (!m->showroom_drawn && fem_wants_picture(m) && draw_assets == &m->assets) {
        /* Task AY: retail plays a district movie here (the .vp6 files under MOVIES, no decoder yet); the closest
         * authored still is the shipped loading art, dimmed. */
        febd_draw_cover(cv, ug_assets_texture_for(&m->assets, "PC_load.tga") + 1, w, h, 150, 0.36f);
    }
    if (m->screen==FEM_SCR_GARAGE && m->visual)draw_gauges(m,cv);
    rating_draw(m,cv);
    if (m->screen == FEM_SCR_DYNO && m->visual && m->dyno.page <= 2) dyno_apply_carousel(m);
    if (m->visual && !gv_screen_draw(&m->scr, &m->ui, cv)) {
        m->visual = 0;
        snprintf(m->status, sizeof m->status, "%s", m->scr.status);
        fprintf(stderr, "fem: %s\n", m->status);

        ug_cv_clear(cv);
        cv->visual_status = UG_VIS_UNAVAILABLE;
    }
    /* One zoom for the whole screen, applied after the scene draw because that draw installs absolute
     * node transforms: the art band and the caption over it scale together. This must be the *same*
     * zoom the art band above was sized for - febd_cover_zoom is the contract between the two calls,
     * and the shift is febd_cover_shift_y's zero because both band and layout are origin-centred (see
     * that helper). Mismatching them does not merely resize the art, it re-crops it: at 1280x720 a band
     * sized for z = 1 and then zoomed by 1.333 shows 1.78x less of the sheet than a canonical cover. */
    if (m->screen == FEM_SCR_LOADING)
        febd_zoom_vertices(cv, 0, febd_cover_zoom(w, h), febd_cover_shift_y(w, h));
    if (m->screen == FEM_SCR_DYNO && m->visual && m->dyno.page == 3) {
        if (m->dyno.nos_graph_bound) dyno_draw_nos(m, cv);
        else dyno_draw_editor(m, cv);
    }
    if (m->screen == FEM_SCR_DYNO && m->visual && m->dyno.page == 4) {
        int complete;
        float torque_max, power_max;
        fe_dyno_chart_bounds(dyno_imperial(m), &torque_max, &power_max);
        float marker = fe_dyno_reveal(m->dyno.elapsed, m->dyno.nprevious != 0, &complete);
        float marker_x = marker * 320.0f;
        for (int pass=0; pass<2; pass++) {
            FeDynoPoint *p = pass ? m->dyno.points : m->dyno.previous;
            size_t n = pass ? m->dyno.npoints : m->dyno.nprevious;
            for (size_t i=1;i<n;i++) {
                float x0,x1,t0,t1,p0,p1;
                fe_dyno_axis_map(p[i-1].rpm,0,10000,-241,245,&x0);
                fe_dyno_axis_map(p[i].rpm,0,10000,-241,245,&x1);
                if (!complete && x0 > marker_x) break;
                fe_dyno_axis_map(p[i-1].torque,0,torque_max,145,-167,&t0);
                fe_dyno_axis_map(p[i].torque,0,torque_max,145,-167,&t1);
                fe_dyno_axis_map(p[i-1].power,0,power_max,145,-167,&p0);
                fe_dyno_axis_map(p[i].power,0,power_max,145,-167,&p1);
                int partial = !complete && x1 > marker_x;
                if (partial) {
                    float fraction = (marker_x-x0)/(x1-x0);
                    t1 = t0+(t1-t0)*fraction; p1 = p0+(p1-p0)*fraction; x1 = marker_x;
                }
                ug_cv_line(cv,x0,t0,x1,t1,1,(UgColor){170,128,0,pass?255:130});
                ug_cv_line(cv,x0,p0,x1,p1,1,(UgColor){26,149,175,pass?255:130});
                if (partial) break;
            }
        }
        if (!complete) ug_cv_line(cv,marker_x,145,marker_x,-167,1,(UgColor){255,255,0,255});
        else {
            char tt[64], tr[64], pt[64], pr[64];
            if (fe_dyno_readout(m->dyno.curve,m->dyno.rpm_min,m->dyno.rpm_max,dyno_imperial(m),tt,sizeof tt,tr,sizeof tr,pt,sizeof pt,pr,sizeof pr)) {
                /* Submitted capture coordinates; glyph bearings and scale remain UNVERIFIED. */
                UgColor white={255,255,255,255};
                ug_text_set_face(ug_assets_face(draw_assets,"conduitmditc_tt21i"));
                ug_text_draw(cv,"Max Torque:",-222.7f,-148.1f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_draw(cv,tt[0] ? tt : gv_text(draw_assets,0xa4c02484u,"--"),-35.2f,-155.8f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_draw(cv,tr,-41.3f,-136.3f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_draw(cv,"Max Power:",-222.7f,-103.2f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_draw(cv,pt[0] ? pt : gv_text(draw_assets,0xa4c02484u,"--"),-23.7f,-114.7f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_draw(cv,pr,-41.3f,-95.3f,1,white,0,0,0,UG_GLYPHS_MOUSE);
                ug_text_set_face(ug_assets_main_face(draw_assets));
            }
        }
    }
    if(m->screen==FEM_SCR_SPONSOR && m->visual)fsp_draw(&m->sponsor,&m->scr,cv);
    if(m->screen==FEM_SCR_MAGAZINE && m->visual)fmag_draw(&m->magazine,&m->scr,cv);
    if(sms_message_open(m))sms_draw_body(m,cv);
    if(m->screen==FEM_SCR_WORLD_MAP && m->visual && !fwm_draw(&m->world_map,&m->scr,cv)) {
        m->visual=0;
        snprintf(m->status,sizeof m->status,"%s",m->world_map.status);
        ug_cv_clear(cv);       /* fail closed, retaining only the reachable Back adaptation below */
    }
    if(m->screen==FEM_SCR_OPTIONS && m->visual && m->opt_shown==OM_SCREEN_CREDITS && !m->options.exiting)fcr_draw(&m->credits,&m->assets,cv);
    if(m->screen==FEM_SCR_OPTIONS && m->opt_dialog.open)gv_screen_draw(&m->opt_dialog.scr,&m->ui,cv);
    if(m->map_confirm_v.open && m->map_confirm.spec.kind!=GD_FE_QUIT && m->map_confirm.spec.kind!=GD_SMS_DELETE)gv_screen_draw(&m->map_confirm_v.scr,&m->ui,cv);
    if(m->prof_del_v.open)gv_screen_draw(&m->prof_del_v.scr,&m->ui,cv);
    if(m->prof_create_v.open)gv_screen_draw(&m->prof_create_v.scr,&m->ui,cv);
    if(m->crib_save_open && m->crib_save_v.show)
        gv_screen_draw(&m->crib_save_v.scr,&m->ui,cv);
    if((m->screen==FEM_SCR_MAIN || m->screen==FEM_SCR_CAREER || m->screen==FEM_SCR_CAREER_LOT || m->screen==FEM_SCR_QR_CAR || m->screen==FEM_SCR_QR_MODE || m->screen==FEM_SCR_QR_TRACK || m->screen==FEM_SCR_QR_OPTIONS || m->screen==FEM_SCR_DYNO) && !m->help_tried){
        m->help_tried=1;
        if(!gv_screen_load(&m->help,&m->assets,"UI_PC_Help_Bar.fng"))fprintf(stderr,"fem: help bar: %s\n",m->help.status);
        else m->help.scene.hide_hint_text=0;   /* this package IS the bottom strip: its labels are the content */
    }
    if (m->lot_purchase.open) {
        gv_screen_draw(&m->lot_purchase.scr, &m->ui, cv);
    } else if(m->screen==FEM_SCR_DYNO && m->help.loaded) {
        gv_helpbar(&m->help, NULL, gv_text(&m->assets, 0x1c0787e6u, NULL),
                   gv_text(&m->assets, 0x9f1b2c7au, NULL), NULL, NULL, NULL);
        gv_screen_update(&m->help, 0);
        gv_screen_draw(&m->help, &m->ui, cv);
    } else if(m->screen==FEM_SCR_CAREER_LOT && m->help.loaded) {
        static char price[32];
        fel_format_cash(price, sizeof price, m->lot.bank);
        gv_helpbar(&m->help,NULL,gv_text(&m->assets,0x1c0787e6u,"Back"),gv_text(&m->assets,0x9f1b2c7au,"Continue"),
                   m->allow_quit?gv_text(&m->assets,0x1c101778u,"Quit Game"):NULL,NULL,price);
        gv_screen_update(&m->help,0);
        gv_screen_draw(&m->help,&m->ui,cv);
    } else if(m->screen==FEM_SCR_QR_CAR && m->help.loaded) {
        gv_helpbar(&m->help,m->choice.customize ? (m->choice.car_filter==FEM_CAR_CUSTOM ? gv_text(&m->assets,0x4100ada8u,"Delete") : NULL) : m->choice.split || m->lan_step?NULL:gv_text(&m->assets,0xa53039a3u,"Customize"),
                   gv_text(&m->assets,0x1c0787e6u,"Back"),gv_text(&m->assets,0x9f1b2c7au,"Continue"),
                   m->allow_quit?gv_text(&m->assets,0x1c101778u,"Quit Game"):NULL,
                   (m->profile && m->profile->valid)?m->profile->value.name:NULL,NULL);
        gv_screen_update(&m->help,0);
        gv_screen_draw(&m->help,&m->ui,cv);
    } else if((m->screen==FEM_SCR_QR_MODE || m->screen==FEM_SCR_QR_TRACK || m->screen==FEM_SCR_QR_OPTIONS) && m->help.loaded) {
        gv_helpbar(&m->help,NULL,gv_text(&m->assets,0x1c0787e6u,"Back"),gv_text(&m->assets,0x9f1b2c7au,"Continue"),
                   m->allow_quit?gv_text(&m->assets,0x1c101778u,"Quit Game"):NULL,
                   (m->profile && m->profile->valid && m->profile->current>=0 && m->profile->current<m->profile->count)?
                       m->profile->names[m->profile->current]:gv_text(&m->assets,0xcf4f80c2u,"No Profile"),NULL);
        gv_screen_update(&m->help,0);
        gv_screen_draw(&m->help,&m->ui,cv);
    } else if((m->screen==FEM_SCR_MAIN || m->screen==FEM_SCR_CAREER) && m->help.loaded) {
        const char *back = m->screen==FEM_SCR_CAREER ? gv_text(&m->assets,0x1c0787e6u,"Back") : NULL;
        gv_helpbar(&m->help,NULL,back,gv_text(&m->assets,0x9f1b2c7au,"Continue"),
                        m->allow_quit?gv_text(&m->assets,0x1c101778u,"Quit Game"):NULL,
                        (m->profile && m->profile->valid && m->profile->current>=0 && m->profile->current<m->profile->count)?
                            m->profile->names[m->profile->current]:gv_text(&m->assets,0xcf4f80c2u,"No Profile"),NULL);
        gv_screen_update(&m->help,0);   /* visibility and text are resolved in the update pass */
        gv_screen_draw(&m->help,&m->ui,cv);
    } else if(sms_message_open(m)) {
        sms_draw_buttons(m,cv);
    } else if(bar_draw(m,cv,draw_assets)) {
    } else if(m->screen!=FEM_SCR_LOADING && m->screen!=FEM_SCR_TITLE)gv_touch_back(cv,draw_assets);
    /* The quit question lies over the help bar that raised it. */
    if(m->map_confirm_v.open && m->map_confirm.spec.kind==GD_FE_QUIT)gv_screen_draw(&m->map_confirm_v.scr,&m->ui,cv);
    ug_text_set_face(ug_assets_main_face(draw_assets));
    if (ug_cv_visual_status(cv) == UG_VIS_OK) ug_gl_render_overlay((m->screen==FEM_SCR_SMS || award_ingame(m) || (m->screen==FEM_SCR_SPONSOR && m->sponsor.page!=2))?m->sms_gl:m->gl, cv, w, h);
    if(m->map_confirm_v.open && m->map_confirm.spec.kind==GD_SMS_DELETE) {
        ug_cv_clear(cv); ug_text_set_face(ug_assets_main_face(&m->assets));
        ug_kit_set_skin(&m->skin); gv_screen_draw(&m->map_confirm_v.scr,&m->ui,cv);
        if(ug_cv_visual_status(cv)==UG_VIS_OK) ug_gl_render_overlay(m->gl,cv,w,h);
    }
    ug_text_set_face(face);
    ug_kit_set_skin(old ? &saved : NULL);
}

int fem_set_storage(FeMenu *m,const char *config,const char *root) {
    if(!m || m->screen==FEM_SCR_OPTIONS || m->screen==FEM_SCR_PROFILE || m->screen==FEM_SCR_GARAGE || feg_busy(m->garage))return ST_E_ARG;
    if(config && strlen(config)>=sizeof m->config_path)return ST_E_ARG;
    StRegStore next={0};int rc=config?st_reg_open_ini(&next,config):st_reg_open_default(&next);
    if(rc!=ST_OK)return rc;
    FeProfile *profile=fep_create(root,&next);if(!profile){st_reg_close(&next);return ST_E_NOMEM;}
    fep_destroy(m->profile);if(m->store_open)st_reg_close(&m->store);
    m->store=next;m->store_open=1;m->profile=profile;profile->store=&m->store;
    snprintf(m->config_path,sizeof m->config_path,"%s",config?config:"");
    m->apply_flags |= FEM_APPLY_PREVIEW;
    if(profile->valid && profile->persisted)m->apply_flags|=FEM_APPLY_PROFILE;
    st_gfx_defaults(&m->graphics);st_gfx_load(&m->store,&m->graphics);st_gfx_unset_values(&m->graphics);return ST_OK;
}
void fem_set_caps(FeMenu *m,const StGfxCaps *caps){if(m && caps)m->caps=*caps;}
unsigned fem_take_apply(FeMenu *m){if(!m)return 0;unsigned bits=m->apply_flags;m->apply_flags=0;return bits;}
const StGraphics *fem_graphics(const FeMenu *m){return m?&m->graphics:NULL;}
const StProfile *fem_current_profile(const FeMenu *m){return m && m->profile && m->profile->valid?&m->profile->value:NULL;}
void fem_set_songs(FeMenu *m,const ChyronSong *songs){if(m)m->songs=songs;}
void fem_set_controls(FeMenu *m,const FemControls *c) {
    if(!m || !c)return;
    m->controls=*c;
    om_set_controls(&m->options,c->bindings,&c->platform,
                    c->bindings && ug_assets_package(&m->assets,om_package_name(OM_CTX_FRONTEND,OM_SCREEN_CONTROLS))!=NULL);
}
int fem_take_song(FeMenu *m){int song=m?m->song_wanted-1:-1;if(m)m->song_wanted=0;return song;}
int fem_options_page(const FeMenu *m){return m && m->screen==FEM_SCR_OPTIONS?m->options.screen:OM_SCREEN_CLOSED;}

/* Task AT: the retail three-button delete question needs a host that can actually delete; the
 * historic second-press confirm stays as the fallback when none is registered. */
int fem_set_profile_delete(FeMenu *m, int (*del)(FeMenu *, const char *name)) {
    if (!m) return 0;
    m->prof_del_run = del;
    return 1;
}
int fem_save_question(const FeMenu *m) { return m && m->save_ask == 1; }
FeProfile *fem_profile_handle(FeMenu *m) { return m ? m->profile : NULL; }
int fem_profile_delete_pending(const FeMenu *m) { return m && m->prof_del_wait; }
GdResult fem_profile_delete_answer(const FeMenu *m) { return m ? m->prof_del_answer : GD_RES_NONE; }
int fem_profile_delete_question(const FeMenu *m) {
    return m && (m->prof_del.open || m->prof_del.closing);
}
void fem_profile_delete_result(FeMenu *m, int rc, const char *msg) {
    if (!m || !m->prof_del_wait) return;
    m->prof_del_wait = 0;
    m->apply_flags |= FEM_APPLY_PROFILE;               /* the host's keys/paths may have changed */
    if (rc == ST_OK) m->apply_flags |= FEM_APPLY_PREVIEW;
    if (m->profile) {
        m->profile->status[0] = 0;
        if (rc != ST_OK && msg && msg[0])
            snprintf(m->profile->status, sizeof m->profile->status, "%.120s", msg);
    }
    m->editing = 0;
    m->locked = 0;
    fem_open(m, FEM_SCR_PROFILE);                      /* rc 0: the list without it; else with the caption */
}

void fem_set_resolution(FeMenu *m,const OmHostRow *row){if(m)m->resolution=row;}
void fem_set_camera_option(FeMenu *m,const int *option){if(m)m->camera_option=option;}
void fem_set_graphics(FeMenu *m,const StGraphics *graphics){if(m && graphics && m->screen!=FEM_SCR_OPTIONS)m->graphics=*graphics;}

void fem_set_records(FeMenu *m, const struct LapRecords_ *records) { if (m) m->records = records; }

void fem_set_career(FeMenu *m, int available, int has_save)
{
    if (!m) return;
    unsigned before = m->main_enabled;
    if (available) m->main_enabled |= 1u << FE_MAIN_CAREER; else m->main_enabled &= ~(1u << FE_MAIN_CAREER);
    m->career_save = has_save != 0;
    /* Save existence changes the Career page, not Main's entries. */
    if (m->screen == FEM_SCR_MAIN && before != m->main_enabled) {
        build_screen(m);
        views_update(m, 0);
    }
}
void fem_set_track_data(FeMenu *m,const CareerData *data,const CareerState *state,const char *profile) {
    if(m){m->choice.track_career_data=data;m->track_live=state;m->track_live_profile=profile;}
}
void fem_set_split(FeMenu *m, int available)
{
    if (!m) return;
    unsigned before = m->main_enabled;
    if (available) m->main_enabled |= 1u << FE_MAIN_SPLIT_SCREEN; else m->main_enabled &= ~(1u << FE_MAIN_SPLIT_SCREEN);
    if (before == m->main_enabled || m->screen != FEM_SCR_MAIN || !m->open) return;
    if (m->has_carousel && m->fes.car.cur >= 0 && m->fes.car.cur < m->fes.n) m->main_focus = m->fes.e[m->fes.car.cur].id;
    if (!available && m->main_focus == FE_MAIN_SPLIT_SCREEN) m->main_focus = FE_MAIN_QUICK_RACE;
    build_screen(m);
    views_update(m, 0);
}
void fem_set_lan(FeMenu *m, struct Lan *net) {
    if (!m) return;
    m->lan.net = net; m->lan.cat = m->cat;
    if (net) m->main_enabled |= 1u << FE_MAIN_LAN; else m->main_enabled &= ~(1u << FE_MAIN_LAN);
    if (m->screen == FEM_SCR_MAIN && m->open) { build_screen(m); views_update(m, 0); }
}
int fem_boot_prompt_open(const FeMenu *m) { return m && (m->boot_prompt || m->map_confirm.open || m->map_confirm.closing); }
int fem_boot_profile_prompt(FeMenu *m) {
    if (!m || m->boot_prompt_done || !m->profile) return 0;
    m->boot_prompt_done = 1;
    if (m->profile->count > 0) return 0;   /* TODO: retail load prompt with existing profiles: untraced */
    /* No profile on disk: the in-memory default (CS_PROFILE_NAME) must not stand in for one. */
    m->profile->valid = 0;
    GdSpec spec; gd_spec(&spec, GD_NEW_PROFILE, NULL);
    gd_open(&m->map_confirm, &spec);
    m->boot_prompt = 1;
    return 1;
}
int fem_boot_title_prompt(FeMenu *m) {
    if (!fem_boot_profile_prompt(m)) return 0;
    /* The boot splash stays in m->scr: it is the backdrop, the dialog draws over it. */
    m->screen = FEM_SCR_TITLE;
    m->open = 1;
    m->visual = m->scr.loaded;
    /* Retail draws only the picture under this dialog: no prompt, shade bars or copyright. */
    for (int i = 0; m->visual && i < m->scr.scene.n; i++)
        m->scr.scene.nodes[i].app_hidden = m->scr.scene.nodes[i].obj->name_hash != 0x70eb2ccbu;
    fprintf(stderr, "fem: screen %s\n", screen_name(m->screen));
    views_update(m, 0);
    return 1;
}
void fem_boot_profile_resume(FeMenu *m) {
    if (!m || !m->boot_want_create) return;
    m->boot_want_create = 0;
    boot_create(m);
}
const char *fem_profile_root(const FeMenu *m){return m && m->profile?m->profile->root:NULL;}
int fem_persist_profile(FeMenu *m){if(!m || !m->profile || !m->profile->valid)return ST_E_ARG;return fep_persist(m->profile);}

int fem_garage_current(FeMenu *m,const char *car,const GarageConfig *cfg) {
    return m && m->screen!=FEM_SCR_GARAGE && feg_current(m->garage,car,cfg);
}
int fem_visual_preview(const FeMenu *m,unsigned *slot,uint32_t *key) {
    const CrUniqueChoice *choice = award_choice(m);
    if (choice && choice->key) {
        *slot = (unsigned)choice->slot;
        *key = choice->key;
        return 1;
    }
    return fem_screen(m)==FEM_SCR_GARAGE && m->career_garage &&
           feg_visual_preview(m->garage,slot,key);
}
int fem_garage_take(FeMenu *m,GarageRequest *r){return m&&feg_take(m->garage,r);}
int fem_garage_ack(FeMenu *m,uint32_t serial,int ok,const char *error){return m ? feg_ack(m->garage,serial,ok,error) : 0;}
int fem_panel_slot(const FeMenu *m) {
    if(fem_screen(m)==FEM_SCR_CAREER_PAINT)return fpt_view_slot(&m->paint);
    return fem_screen(m)==FEM_SCR_GARAGE?feg_panel_slot(m->garage):-1;
}
int fem_open_slot(const FeMenu *m) {
    return fem_screen(m)==FEM_SCR_GARAGE?feg_open_slot(m->garage):fem_panel_slot(m);
}
int fem_view_slot(const FeMenu *m,int *vinyl) {
    *vinyl=-1;
    if(fem_screen(m)==FEM_SCR_CAREER_VINYL && m->vinyl.page!=FVT_PAGE_LAYER) {
        const FeVinylDesign *design=fvt_selected(&m->vinyl);
        if(design)*vinyl=design->category;
        return 64;
    }
    return fem_panel_slot(m);
}
int fem_garage_page(const FeMenu *m){return m?feg_page(m->garage):-1;}

int fem_garage_saved(const FeMenu *m,const char *car,GarageConfig *out) {
 if(!m)return ST_E_ARG;
 if(!m->profile||!m->profile->valid)
  return m->session_garage ? garage_store_get(m->session_garage,m->session_garage_len,car,out) : ST_E_NOTFOUND;
 return garage_load(m->profile->root,m->profile->value.name,car,out);
}

/* The saved look for one car of a named profile, by root and profile name instead of a
   live menu object: the boot path in main.c has to answer before the front end exists
   (the display car is loaded before the renderer creates it). Same file, same rules as
   fem_garage_saved, which stays the accessor for a host that holds the menu. */
int fem_garage_saved_profile(const char *root,const char *profile,const char *car,GarageConfig *out) {
 if(!root||!root[0]||!profile||!profile[0]||!car||!car[0]||!out)return ST_E_ARG;
 return garage_load(root,profile,car,out);
}

void fem_open_lot(FeMenu *m,const FeLotCar *cars,int n,int must_buy,long long bank) {
    if(!m || feg_busy(m->garage))return;
    fel_open(&m->lot,cars,n,must_buy,bank);
    m->career_garage=0;
    fem_open(m,FEM_SCR_CAREER_LOT);
}
void fem_lot_full(FeMenu *m) { if (m) m->lot.msg = FEL_MSG_FULL; }
void fem_lot_buy_failed(FeMenu *m, const char *model, int save_failed) {
    if (!m || !m->open || m->screen != FEM_SCR_CAREER_LOT) return;
    fel_buy_failed(&m->lot, model, save_failed);
    m->locked = 0;
    views_update(m, 0);
}
void fem_lot_exit_failed(FeMenu *m) {
    if (!m || !m->open || m->screen != FEM_SCR_CAREER_LOT) return;
    m->lot.msg = FEL_MSG_UNAVAILABLE;
    m->locked = 0;
    views_update(m, 0);
}
void fem_visual_context(FeMenu *m,const CareerState *s,const CareerData *cd,FegVisualBuyFn buy,void *user) {
    if(!m)return;
    m->visual_state=s;m->visual_data=cd;m->visual_buy=buy;m->visual_user=user;
    m->visual_return_paint=0;m->vinyl_from_paint=0;
}
void fem_open_paint(FeMenu *m,const FePaintShop *shop) {
    if(!m || feg_busy(m->garage))return;
    fpt_open(&m->paint,shop);m->career_garage=0;fem_open(m,FEM_SCR_CAREER_PAINT);
}
void fem_paint_refresh(FeMenu *m,const FePaintShop *shop,int msg) {
    if(!m || m->screen!=FEM_SCR_CAREER_PAINT)return;
    fpt_refresh(&m->paint,shop,(FptMsg)msg);m->locked=0;build_screen(m);views_update(m,0);
}
const CdPaint *fem_paint_preview(const FeMenu *m,int slot) {
    if(!m || !m->open || m->screen!=FEM_SCR_CAREER_PAINT)return NULL;
    const FePaintColor *c=fpt_selected(&m->paint);
    int group=c?c->paint.group:-1;
    int paint_slot=group<0?-1:group<=CD_PAINT_PEARL?0:group-2;
    return c && paint_slot==slot?&c->paint:NULL;
}
int fem_paint_wants_vinyl(const FeMenu *m) {
    if(!m || !m->open || m->screen!=FEM_SCR_CAREER_PAINT)return 0;
    const FePaintColor *c=fpt_selected(&m->paint);
    /* [data] The VINYL paint group is the graphics shop's vinyl row: retail leaves the
     * colour list and opens the layer screen from it rather than buying a colour. The row
     * only exists inside the list (fpt_selected is NULL on the category page), and the walk
     * reaches the vinyl tab from that page, so the guard has to accept both pages. */
    return m->vinyl_from_paint || (c && c->paint.group==CD_PAINT_VINYL);
}
void fem_open_vinyl(FeMenu *m,const FeVinylShop *shop) { fem_open_vinyl_at(m,shop,0); }
/* Retail leaves the category carousel where the shopper left it, so the roam host keeps the
 * chosen tab between visits and asks for it on the way back in (fem_vinyl_cat). */
void fem_open_vinyl_at(FeMenu *m,const FeVinylShop *shop,int cat) {
    if(!m || feg_busy(m->garage))return;
    fvt_open(&m->vinyl,shop);
    if(cat>0) fvt_set_cat_sel(&m->vinyl,cat);
    m->career_garage=0;fem_open(m,FEM_SCR_CAREER_VINYL);
}
int fem_vinyl_cat(const FeMenu *m) { return m ? m->vinyl.cat_sel : 0; }
void fem_vinyl_refresh(FeMenu *m,const FeVinylShop *shop,int msg) {
    if(!m || m->screen!=FEM_SCR_CAREER_VINYL)return;
    fvt_refresh(&m->vinyl,shop,(FvtMsg)msg);m->locked=0;build_screen(m);views_update(m,0);
}
const char *fem_vinyl_preview(const FeMenu *m) {
    if(!m || !m->open || m->screen!=FEM_SCR_CAREER_VINYL)return NULL;
    /* The layer list displays the installed car. Only browsing a design
       overrides its layers. Full artwork names can exceed 23 characters. */
    if (!fvt_selected(&m->vinyl)) return NULL;
    static char token[sizeof m->vinyl.req.token];
    uint32_t col[CR_VINYL_COLORS];
    fvt_preview(&m->vinyl, token, (int)sizeof token, col);
    return token[0] ? token : NULL;
}
int fem_vinyl_preview_layer(const FeMenu *m) {
    return m && m->open && m->screen==FEM_SCR_CAREER_VINYL ? fvt_preview_layer(&m->vinyl) : -1;
}
void fem_vinyl_preview_colours(const FeMenu *m, uint32_t col[CR_VINYL_COLORS]) {
    /* Reads the live preview, so it is only meaningful before the host settles the screen. */
    if(!m || !m->open || m->screen!=FEM_SCR_CAREER_VINYL || !col)return;
    uint32_t tmp[CR_VINYL_COLORS];
    char tok[sizeof m->vinyl.req.token];
    fvt_preview(&m->vinyl, tok, (int)sizeof tok, tmp);
    for(int c=0;c<CR_VINYL_COLORS;c++) col[c]=tok[0] ? tmp[c] : 0;
}
void fem_open_dyno(FeMenu *m, const uint8_t records[5][41], uint32_t available, int (*save)(void *, const uint8_t *), void *user) {
    if (!m || !records || feg_busy(m->garage)) return;
    memset(&m->dyno, 0, sizeof m->dyno);
    memcpy(m->dyno.records, records, sizeof m->dyno.records);
    for (int slot = 0; slot < 5; ++slot)
        for (int i = 0; i < 41; ++i)
            m->dyno.slider[slot][i] = m->dyno.records[slot][i];
    m->dyno.available = available & 0x1ffffffu;
    m->dyno.save = save; m->dyno.user = user;
    fem_open(m, FEM_SCR_DYNO);
}
void fem_dyno_nos_setup(FeMenu *m, float base0, float low0, float high0,
                        float base1, float low1, float high1) {
    if (!m || m->screen != FEM_SCR_DYNO || (m->dyno.available & (3u << 16)) != (3u << 16)) return;
    if (!fe_dyno_nos_configure(&m->dyno.nos, base0, low0, high0, base1, low1, high1)) return;
    for (int slot = 0; slot < 5; ++slot)
        m->dyno.slider[slot][16] = fe_dyno_nos_position(&m->dyno.nos, m->dyno.records[slot][16]);
}
void fem_dyno_scalar_setup(FeMenu *m, int id, float base, float low, float high) {
    if (!m || m->screen != FEM_SCR_DYNO || id < 0 || id >= 23 ||
        !(m->dyno.available & (1u << id))) return;
    FeDynoScalar *scalar = &m->dyno.scalar[id];
    if (!fe_dyno_scalar_configure(scalar, base, low, high)) return;
    for (int slot=0;slot<5;slot++)
        m->dyno.slider[slot][id] = fe_dyno_scalar_position(scalar, m->dyno.records[slot][id]);
}
void fem_dyno_scalar_display_setup(FeMenu *m, int id, float car_low, float car_high,
                                   float display_low, float display_high, int defaults) {
    if (!m || m->screen != FEM_SCR_DYNO || id < 0 || id >= 23) return;
    fe_dyno_scalar_display_configure(&m->dyno.scalar[id], car_low, car_high,
                                     display_low, display_high, defaults);
}
void fem_dyno_graph_setup(FeMenu *m, int slot, int id, const float base[9], const float low[9],
                          const float high[9], const float value[9]) {
    if (!m || m->screen != FEM_SCR_DYNO || slot < 0 || slot >= 5 || id < 23 || id > 24 ||
        !(m->dyno.available & (1u << id))) return;
    FeDynoGraph *graph = &m->dyno.graph[slot][id-23];
    if (fe_dyno_graph_configure(graph, base, low, high, value))
        fe_dyno_graph_load(graph, &m->dyno.records[slot][id == 23 ? 23 : 32]);
}
void fem_dyno_gear_setup(FeMenu *m, int slot, int count, float numerator, float final_drive,
                         const float base[6], const float value[6], const float low[6], const float high[6]) {
    if (!m || m->screen != FEM_SCR_DYNO || slot < 0 || slot >= 5 ||
        !isfinite(final_drive) || final_drive <= 0) return;
    FeDynoGear *gear = &m->dyno.gear[slot];
    if (fe_dyno_gear_configure(gear, count, numerator, base, value, low, high))
        gear->final_drive = final_drive;
}
void fem_dyno_set_curve_source(FeMenu *m, int (*source)(void *, const uint8_t *, float *)) {
    if (m && m->screen == FEM_SCR_DYNO) m->dyno.curve_source = source;
}
void fem_dyno_start(FeMenu *m, const float torque[9], float min_rpm, float max_rpm) {
    if (!m || m->screen != FEM_SCR_DYNO || !torque) return;
    memcpy(m->dyno.base, torque, sizeof m->dyno.base);
    m->dyno.rpm_min=min_rpm; m->dyno.rpm_max=max_rpm;
    dyno_run(m);
    dyno_page(m, 4);
}
void fem_open_perf(FeMenu *m,const FePerfShop *shop) {
    if(!m || feg_busy(m->garage))return;
    fpr_open(&m->perf,shop);
    m->career_garage=0;
    fem_open(m,FEM_SCR_CAREER_PERF);
}
void fem_perf_refresh(FeMenu *m,const FePerfShop *shop,int msg) {
    if(!m || m->screen!=FEM_SCR_CAREER_PERF)return;
    fpr_refresh(&m->perf,shop,(FepMsg)msg);
    m->locked=0;
    build_screen(m);
    views_update(m,0);
}
void fem_open_career_garage(FeMenu *m) {
    if(!m || feg_busy(m->garage))return;
    m->career_garage=1;
    fem_open(m,FEM_SCR_GARAGE);
}

void fem_open_world_map(FeMenu *m,const FeMapIcon *icons,int n,float x,float y,float heading) {
    if(!m)return;
    fwm_open(&m->world_map,icons,n,x,y,heading);
    fem_open(m,FEM_SCR_WORLD_MAP);
}
void fem_world_map_guidance(FeMenu *m,int active) { if(m)m->map_guidance=active!=0; }
const FeWorldMap *fem_world_map_state(const FeMenu *m) {
    return m && m->screen==FEM_SCR_WORLD_MAP?&m->world_map:NULL;
}

void fem_open_career_shop(FeMenu *m,int type,uint32_t slots,
                         int (*save)(void *,const char *,const GarageRequest *),void *user) {
    if(!m||feg_busy(m->garage))return;
    if(!feg_shop(m->garage,type,slots))return;
    m->career_parts_save=save;m->career_save_user=user;
    if(m->visual_state && (type==CD_SHOP_BODY || type==CD_SHOP_SPECIALTY))
        feg_visual_shop(m->garage,m->visual_state,m->visual_data,
                        type==CD_SHOP_BODY?CR_VIS_BODY:CR_VIS_SPECIALTY,m->visual_buy,m->visual_user);
    fem_open_career_garage(m);
}

void fem_set_sms_delete(FeMenu *m,int (*remove)(void *,uint32_t)) { if(m) m->sms_delete=remove; }
const FeSms *fem_sms_state(const FeMenu *m) { return m ? &m->sms : NULL; }
int fem_sms_delete_question(const FeMenu *m) { return m && m->map_confirm.spec.kind==GD_SMS_DELETE && (m->map_confirm.open || m->map_confirm.closing); }

void fem_open_sms(FeMenu *m,const CareerData *cd,const CareerState *st,int (*read)(void *,uint32_t),void *user)
{
    if(!m || !cd || !st)return;
    FeSmsItem items[FE_SMS_MAX];int n=0;
    for(int i=(int)st->nsms-1;i>=0 && n<FE_SMS_MAX;i--) {
        if(st->sms[i].deleted)continue;
        int at=cd_find_sms(cd,st->sms[i].hash);
        if(at<0)continue;
        if(fe_sms_build(cd,&m->assets.strings,&at,1,&items[n],1))items[n++].unread=!st->sms[i].read;
    }
    fe_sms_open_list(&m->sms,items,n);
    m->sms.sel=0; m->sms_last_opened=0;
    m->sms_cd=cd;m->sms_read=read;m->sms_user=user;
    fem_open(m,FEM_SCR_SMS);
    printf("career: sms mailbox opened received %d unread %d\n",n,fe_sms_unread(&m->sms));
}

int fem_open_sms_message(FeMenu *m,const CareerData *cd,const CareerState *st,
                         int (*read)(void *,uint32_t),void *user,uint32_t hash)
{
    if (!m || !cd || !st || !read) return 0;
    fem_open_sms(m,cd,st,read,user);
    for (int i=0;i<m->sms.n;i++) {
        FeSmsItem *it=&m->sms.item[i];
        if (cd_hash(it->name)!=hash) continue;
        if (!read(user,hash)) return 0;
        m->sms.sel=i; m->sms_last_opened=hash;
        fe_sms_open(&m->sms);m->sms_scroll=0;
        char key[64]; snprintf(key,sizeof key,"%s_BODY",it->name);
        snprintf(m->sms_body,sizeof m->sms_body,"%s",gv_text(&m->assets,ug_hash_upper(key),it->body));
        snprintf(m->sms_subject,sizeof m->sms_subject,"%s",it->subject);
        int at=cd_find_sms(cd,hash);
        snprintf(m->sms_sender,sizeof m->sms_sender,"%s",at>=0?gv_text(&m->assets,cd->sms[at].sender,""):"");
        build_screen(m);
        return 1;
    }
    return 0;
}

/* Task AS: open the career Status family (UI_Status_Master/Career/Region/DVD). All three pointers
 * are borrowed by the state machine, so the caller must keep them valid until the family closes.
 * Reachable from the host wherever retail opens it (TASK-AS-LOG.md decision 8): the host route is
 * the pause/career-hub path, because the retail free-roam crib key ENGAGE_TIP_CAREER_PROG_BODY
 * (the free-roam tip that opens the family in retail) needs the roaming host we do not yet have. */
int fem_has_cover_viewer(const FeMenu *m, int magazines) {
    if (!m) return 0;
    if (magazines)
        return ug_assets_package(&m->assets, "UI_MagazineSelect.fng") &&
               ug_assets_package(&m->assets, "UI_MagazineView.fng");
    return ug_assets_package(&m->assets, "UI_Status_Master.fng") &&
           ug_assets_package(&m->assets, "UI_Status_DVD.fng");
}

void fem_open_status(FeMenu *m,const CareerState *cs,const CareerData *cd,const char *profile_name) {
    if(!m||!cs||!cd)return;
    m->stat_cs=cs;m->stat_cd=cd;
    snprintf(m->stat_name,sizeof m->stat_name,"%s",profile_name?profile_name:"");
    fstat_open(&m->status_scr,cs,cd,m->stat_name[0]?m->stat_name:NULL);
    fem_open(m,FEM_SCR_CAREER_STATUS);
}
/* Open the career magazine covers (UI_MagazineSelect/View). */
void fem_open_magazines(FeMenu *m,const CareerState *cs,const CareerData *cd,int photo) {
    if(!m||!cs||!cd)return;
    m->stat_cs=cs;m->stat_cd=cd;
    fmag_open(&m->magazine,cs,cd,photo);
    fmag_set_storage(&m->magazine,m->cover_root,m->cover_profile);
    fem_open(m,FEM_SCR_MAGAZINE);
}
void fem_open_dvd_covers(FeMenu *m,const CareerState *cs,const CareerData *cd) {
    if(!m||!cs||!cd)return;
    m->stat_cs=cs;m->stat_cd=cd;
    fmag_open_dvds(&m->magazine,cs,cd);
    fmag_set_storage(&m->magazine,m->cover_root,m->cover_profile);
    fem_open(m,FEM_SCR_MAGAZINE);
}
void fem_open_sponsor(FeMenu *m,const CareerData *cd,const CareerState *s) {
    if(!m || !cd || !s)return;
    fsp_open(&m->sponsor,cd,s);fem_open(m,FEM_SCR_SPONSOR);
}
void fem_open_signed_sponsors(FeMenu *m,const CareerData *cd,const CareerState *s) {
    if(!m || !cd || !s)return;
    fsp_open_rewards(&m->sponsor,cd,s);fem_open(m,FEM_SCR_SPONSOR);
}
void fem_sponsor_signed(FeMenu *m,long long bank) {
    if(!m || m->screen!=FEM_SCR_SPONSOR)return;
    m->sponsor.page=2;m->sponsor.bank=bank;m->locked=0;build_screen(m);views_update(m,0);
}
int fem_sponsor_page(const FeMenu *m) { return m ? m->sponsor.page : 0; }
const char *fem_sponsor_bound_text(const FeMenu *m, uint32_t hash) {
    if (!m || m->screen != FEM_SCR_SPONSOR || !m->scr.loaded) return NULL;
    int at = ug_scene_find_name(&m->scr.scene, hash);
    return at < 0 ? NULL : m->scr.scene.nodes[at].text_override;
}


static uint32_t award_art_key(const CrAwardFlow *flow, const CareerData *cd) {
    if (flow->award.kind == CR_AWARD_MAGAZINE && flow->award.index >= 0 && flow->award.index < cd->nmagazine)
        return cd->magazine[flow->award.index].title_key;
    if (flow->award.kind == CR_AWARD_DVD && flow->award.index >= 0 && flow->award.index < CD_DVD_COVERS)
        return cd->dvd_title_key[flow->award.index];
    return 0;
}
static int award_select_art(FeMenu *m, const CrAwardFlow *flow, const CareerData *cd) {
    if (!m->award_rng_ready) {
        m->award_rng = fe_cover_seed(SDL_GetPerformanceCounter(), SDL_GetPerformanceFrequency());
        m->award_rng_ready = 1;
    }
    return fe_cover_art_select(&m->assets, award_art_key(flow, cd), &m->award_rng, &m->award_art);
}
void fem_award_back_draw(FeMenu *m, const CrAwardFlow *flow, const CareerData *cd, int w, int h) {
    if (!m || !flow || !cd || !m->gl || !m->compatible || w <= 0 || h <= 0 ||
        cr_award_has_preview(cd, flow->award)) return;
    m->award_back_drawn = 0;
    if (!award_select_art(m, flow, cd) || !m->award_art.layers[0]) return;
    if (m->cover_back.loaded) gv_screen_free(&m->cover_back);
    if (!gv_screen_load(&m->cover_back, &m->assets, "UI_MagazineBack.fng")) return;
    fe_cover_art_bind_back(&m->cover_back.scene, m->award_art.layers[0]);
    ug_scene_relayout(&m->cover_back.scene);
    ug_cv_clear(&m->canvas);
    if (gv_screen_draw(&m->cover_back, &m->ui, &m->canvas) && m->canvas.n > 0) {
        ug_gl_render_overlay(m->gl, &m->canvas, w, h);
        m->award_back_drawn = 1;
    }
    ug_cv_clear(&m->canvas);
}
void fem_open_award(FeMenu *m, const CrAwardFlow *flow, const CareerState *s, const CareerData *cd)
{
    m->award_page = flow->page;
    m->award_showcase = cr_award_has_preview(cd, flow->award);
    if (flow->page != CR_AWARD_REWARD) {
        m->award_photo = 0;
        m->award_back_drawn = m->award_photo_has_back = 0;
        memset(&m->award_art, 0, sizeof m->award_art);
    }
    m->award_choice = 0;
    m->award_count = 0;
    char localized_title[sizeof m->award_title];
    const char *title = flow->award.kind == CR_AWARD_DVD ? "DVD Cover" : "Magazine Cover";
    if (strcmp(m->assets.language,"English") && flow->award.kind == CR_AWARD_DVD) {
        const char *format = ug_strtab_get(&m->assets.strings,0xa14caf1eu); /* DVD_TITLE */
        const char *number = format ? strstr(format,"%d") : NULL;   /* the label is data: only its number is filled in */
        if (number) {
            snprintf(localized_title,sizeof localized_title,"%.*s%d%s",(int)(number-format),format,flow->award.index+1,number+2);
            title=localized_title;
        }
    }
    if (flow->award.kind == CR_AWARD_MAGAZINE) {
        const CdMagazine *row = &cd->magazine[flow->award.index];
        title = gv_text(&m->assets, row->title_key, title);
    }
    if (flow->page == CR_AWARD_REWARD) award_select_art(m, flow, cd);
    if (flow->page == CR_AWARD_CHOOSE) {
        title = !strcmp(m->assets.language,"English") ? "Choose Unique Part" : gv_text(&m->assets,0x9986a6e3u,"Choose Unique Part");
        m->award_count = cr_unique_choices(s, cd, flow->award.index, m->award_choices);
    }
    snprintf(m->award_title, sizeof m->award_title, "%s", title);
    snprintf(m->award_cash, sizeof m->award_cash, "+$%d", flow->cash);
    fem_open(m, FEM_SCR_AWARD);
}

int fem_award_photo(FeMenu *m, const unsigned char *rgb, int width, int height)
{
    UgTexLib *lib = &m->assets.tex;
    size_t count = (size_t)width * height;
    unsigned char *rgba = malloc(count * 4);
    if (!rgba) return 0;
    for (int y = 0; y < height; y++) {
        const unsigned char *row = rgb + (size_t)y * width * 3;
        for (int x = 0; x < width; x++) {
            unsigned char *pixel = rgba + ((size_t)y * width + x) * 4;
            memcpy(pixel, row + x * 3, 3);
            pixel[3] = 255;
        }
    }
    if (!m->award_photo_slot) {
        UgTexture *grown = realloc(lib->t, (size_t)(lib->n + 1) * sizeof *grown);
        if (!grown) { free(rgba); return 0; }
        lib->t = grown;
        m->award_photo_slot = ++lib->n;
        lib->cap = lib->n;
        lib->t[lib->n - 1] = (UgTexture){0};
        ug_texlib_index(lib);
    }
    int index = m->award_photo_slot - 1;
    ug_gl_forget_texture(m->gl, index);
    free(lib->t[index].rgba);
    lib->t[index] = (UgTexture){.w = width, .h = height, .fmt = UG_PF_BGRA8, .levels = 1, .rgba = rgba};
    m->award_photo = m->award_photo_slot;
    m->award_photo_has_back = m->award_back_drawn;
    return 1;
}
int fem_award_capture_ready(const FeMenu *m) {
    return m && m->screen == FEM_SCR_AWARD && m->award_page == CR_AWARD_REWARD && m->visual && m->award_photo;
}
void fem_set_cover_storage(FeMenu *m, const char *root, const char *profile) {
    if (!m) return;
    int n = snprintf(m->cover_root, sizeof m->cover_root, "%s", root ? root : "");
    if (n < 0 || (size_t)n >= sizeof m->cover_root) m->cover_root[0] = 0;
    n = snprintf(m->cover_profile, sizeof m->cover_profile, "%s", profile ? profile : "");
    if (n < 0 || (size_t)n >= sizeof m->cover_profile) m->cover_profile[0] = 0;
}
static void cover_forget_gl(void *context, int index) { ug_gl_forget_texture(context, index); }
void fem_cover_updated(FeMenu *m, CrAward award) {
    if (!m) return;
    fe_cover_texture_invalidate(&m->assets, m->cover_root, m->cover_profile, award, cover_forget_gl, m->gl);
}

void fem_open_crib_rewards(FeMenu *m, unsigned available) {
    if (!m) return;
    m->locked = 0;
    m->reward_available = available;
    /* TODO(0x4afbc0–0x4afcd1, 0x543d30–0x54411d): retail focus on
     * return is unverified; retain the last chosen category on the host. */
    fem_open(m, FEM_SCR_CRIB_REWARDS);
}

void fem_open_crib(FeMenu *m) {
    if (!m) return;
    m->locked = 0;
    fem_open(m, FEM_SCR_CRIB);
}
void fem_open_crib_save(FeMenu *m, const char *profile, int autosave, int exists) {
    if (!m) return;
    fem_open_crib(m);
    if (m->screen != FEM_SCR_CRIB) return;
    fcs_open(&m->crib_save, autosave, exists);
    fcsv_open(&m->crib_save_v, &m->assets, profile);
    m->crib_save_open = 1;
    fcsv_sync(&m->crib_save_v, &m->assets, &m->crib_save, 0);
}
void fem_crib_save_result(FeMenu *m, int success) {
    if (!m || !m->crib_save_open) return;
    fcs_write_result(&m->crib_save, success);
    fcsv_sync(&m->crib_save_v, &m->assets, &m->crib_save, 0);
}
int fem_crib_save_page(const FeMenu *m) {
    return m && m->crib_save_open ? (int)m->crib_save.page : FCS_CLOSED;
}

void fem_open_crib_car(FeMenu *m, const CareerState *state) {
    if (!m || !state) return;
    m->locked = 0;
    if (m->cat && state->active < state->nowned)
        for (int i = 0; i < m->cat->ncar; i++)
            if (!strcmp(m->cat->car[i].name, state->owned[state->active])) m->choice.car_index = i;
    m->choice.owned_filter = state;m->car_setup=-1;
    fem_open(m, FEM_SCR_QR_CAR);
}

int fem_create_profile_dialog(const FeMenu *m) { return m && m->prof_create.open; }
const char *fem_profile_edit_name(const FeMenu *m) { return m && m->editing ? m->edit_name : NULL; }
int fem_name_tap(const FeMenu *m) { return m && m->name_tap; }

#ifdef LAN_TEST
/* Drive the car chooser's normal completion path with an in-memory room. */
void fem_test_lan_select(FeMenu *m,Lan *net,const GameCatalog *cat,const LanGame *game) {
    m->cat=cat;m->choice.cat=cat;m->choice.car_index=0;
    m->lan.net=net;m->lan.cat=cat;m->lan_step=2;m->lan_wanted=*game;
    m->locked=0;lan_car_chosen(m);
}
int fem_test_lan_sheet(const FeMenu *m,GdSpec *sheet) {
    if(!m->prof_del.open)return 0;
    if(sheet)*sheet=m->prof_del.spec;
    return m->save_ask;
}
/* Exercise the actual room edit refusal and launch request without sockets. */
void fem_test_lan_change(FeMenu *m,Lan *net,const GameCatalog *cat,int index,GdSpec *notice) {
    const GameCatalog *saved=m->cat;
    m->cat=cat;m->choice.cat=cat;m->choice.event_index=index;m->choice.kind=cat->ev[index].kind;m->choice.laps=1;
    m->lan.net=net;m->lan.cat=cat;m->locked=0;m->lan_step=3;
    lan_event_chosen(m);*notice=m->prof_del.spec;
    m->lan.net=NULL;m->cat=saved;m->choice.cat=saved;
}
void fem_test_lan_mode(FeMenu *m,Lan *net,const GameCatalog *cat,int mode) {
    m->cat=cat;m->choice.cat=cat;m->lan.cat=cat;m->lan.net=net;
    m->lan_step=3;m->locked=0;race_mode_chosen(m,mode);
    if(!m->visual)fet_open(&m->choice,&m->scr,&m->assets,m->screen==FEM_SCR_QR_OPTIONS);
}
void fem_test_lan_apply(FeMenu *m) { lan_event_chosen(m); }
void fem_test_lan_detach(FeMenu *m) { m->lan.net=NULL; }
void fem_test_lan_start(FeMenu *m,GdSpec *notice) {
    m->locked=0;m->lan.slot=0;m->lan.in_room=1;m->screen=FEM_SCR_LAN_ROOM;
    FemRequest req={0};lan_pages(m,FLN_IN_ACCEPT,&req);*notice=m->prof_del.spec;
}
void fem_test_lan_launch(FeMenu *m,Lan *net,const GameCatalog *cat,FemRequest *req) {
    const GameCatalog *saved=m->cat;
    m->cat=cat;m->lan.net=net;m->lan.cat=cat;m->locked=0;m->screen=FEM_SCR_LAN_ROOM;
    lan_pages(m,0,req);
    m->lan.net=NULL;m->cat=saved;m->choice.cat=saved;
}
int fem_test_lan_assets(FeMenu *m, const char *root) {
    ug_assets_close(&m->assets);m->assets_open=ug_assets_open(&m->assets,root,NULL,m->res_status,sizeof m->res_status);return m->assets_open;
}
void fem_test_lan_entry(FeMenu *m, int purpose) { m->lan_step=1;lan_text_open(m,purpose,FEM_SCR_QR_OPTIONS);if(!m->visual && m->assets_open)build_keyboard(m); }
int fem_test_lan_tap(FeMenu *m) {
    if(m->key_focus<0 || m->key_focus>=m->nkeys)return 0;
    UgNode *n=&m->scr.scene.nodes[m->key_nodes[m->key_focus]];keyboard_tap(m,n->we,n->wf);return 1;
}
const char *fem_test_lan_password(const FeMenu *m) { return m->choice.password; }
int fem_test_lan_key(FeMenu *m, const char *label) {
    for(int k=0;k<m->nkeys;k++)if(!strcmp(m->scr.scene.nodes[m->key_nodes[k]].obj->text,label)){m->key_focus=k;return 1;}
    return 0;
}
#endif

int fem_car_setup(const FeMenu *m) {return m ? m->car_setup : -1;}
int fem_take_car_reload(FeMenu *m) {if(!m)return 0;int r=m->car_reload;m->car_reload=0;return r;}
const CareerState *fem_car_career(FeMenu *m) {
    if(!m || m->car_setup!=FEM_CAR_CAREER || !m->cat || m->choice.car_index<0 || m->choice.car_index>=m->cat->ncar)return NULL;
    const char *name=m->cat->car[m->choice.car_index].name;
    for(int i=0;i<m->track_state.nowned;i++)if(!strcmp(name,m->track_state.owned[i])) {
        m->track_state.active=(uint8_t)i;snprintf(m->track_state.car,sizeof m->track_state.car,"%s",name);return &m->track_state;
    }
    return NULL;
}
