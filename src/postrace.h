#ifndef OPENUG2_POSTRACE_H
#define OPENUG2_POSTRACE_H
#include <SDL.h>
#include <stdint.h>
#include "race_rules.h"
#include "postrace_stats.h"
typedef struct PostRace PostRace;
typedef struct PostRaceStanding {
    char name[32],car[32];uint32_t points;int place;
    double seconds;int status, failure; /* failure is RR_FAIL_* or PR_FAIL_DISCONNECTED */
} PostRaceStanding;
typedef struct PostRaceInfo {
    int event_id, kind, finish_place, failed;
    double seconds;
    char car[32];
    char profile[32];
    int64_t bank;int have_bank;
    uint32_t drift_points;int have_drift_points;
    int have_url_standings,standing_count,url_round,url_rounds;
    int have_standings; /* the whole field, ordered by place (Circuit/Sprint/Drag/Lap KO) */
    PostRaceStanding standing[RR_MAX_CARS];
    int network; /* a race against others on the network: one page, and the only way on is out (0x4e9acb) */
    int replay;  /* a recording of this race exists */
    int career, stage_before, stage_after, save_prompt;
    float player_x,player_y,heading;
    double top_speed_kmh,average_speed_kmh,best_lap;
    int imperial_units; /* display speeds in MPH; stored samples remain km/h */
    int have_top_speed,have_average_speed,have_best_lap;
    unsigned drift_banked,drift_cancelled;int have_drift_chains;
    double time_behind,longest_drift;
    uint32_t best_drift_points;
    unsigned perfect_shifts,shifts,laps_led,laps_total,lap_count;
    int have_course_type,point_to_point;
    int have_time_behind,have_shift_counts,have_laps_led,have_drift_details;
    double lap_seconds[PR_STATS_LAPS];
    int lap_place[PR_STATS_LAPS];
    PostRaceStanding round_standing[RR_MAX_CARS];
    int have_round_standings;
    RrReward reward; /* optional supplied award; available=0 leaves existing title */
} PostRaceInfo;
enum { PR_STAND_FINISHED=0, PR_STAND_RUNNING, PR_STAND_OUT };
enum { PR_FAIL_DISCONNECTED=100 };
enum { PR_ACT_NONE=0, PR_ACT_RESTART, PR_ACT_CONTINUE, PR_ACT_QUIT_MAIN, PR_ACT_STATS, PR_ACT_SAVE,
       PR_ACT_NEXT /* the next heat of a career event */,
       PR_ACT_REPLAY /* leaves the menu open underneath */ };
enum { PR_SCREEN_RESULTS, PR_SCREEN_TOURN_RESULTS, PR_SCREEN_TOURN_STANDINGS,
       PR_SCREEN_REWARD, PR_SCREEN_STATS, PR_SCREEN_WORLD_MAP, PR_SCREEN_MENU, PR_SCREEN_SAVE };
/* Pure flow and copied presentation state, also available without a renderer. */
int pr_flow(const PostRaceInfo *,int screens[7]);
void pr_info_stats(PostRaceInfo *,const PrRaceStats *);
int pr_screen(const PostRace *);
/* Action-menu entry count for the opened race: Restart + Quit for a Quick Race, plus Continue
 * when the race has somewhere to continue to (career return to the city, URL next round). */
int pr_menu_entries(const PostRace *);
const PostRaceInfo *pr_info(const PostRace *);
const char *pr_bound_text(const PostRace *,uint32_t name_hash);
int pr_node_hidden(const PostRace *,uint32_t name_hash);
PostRace *pr_create(const char *dataroot);
void pr_open(PostRace *,const PostRaceInfo *);
void pr_event(PostRace *,const SDL_Event *,SDL_Window *);
int pr_update(PostRace *,float seconds);
void pr_draw(PostRace *,int width,int height);
int pr_is_open(const PostRace *);
const char *pr_status(const PostRace *);
void pr_destroy(PostRace *);
#endif
