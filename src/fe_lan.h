#ifndef FE_LAN_H
#define FE_LAN_H
/* The two network pages: the list of games (PC_OL_Lobby.fng, constructor 0x4f1150, rows 0x4d1380) and the game room
 * (PC_OL_GameRoom.fng, constructor 0x4e4320, rows 0x4d1ea0). docs/parity/M12-LAN.md has the whole flow. */
#include "game_catalog.h"
#include "gui_view.h"
#include "gui_dialog.h"
#include "lan.h"
#define FLN_ROWS 15                      /* visible games (0x4d160d) */
#define FLN_SLOTS 6                      /* authored places in the room */
enum { FLN_COMPARE_PIN=7, FLN_SHOW_PIN, FLN_ROOM_OPTIONS };
int fln_pin_text(char *dst,size_t cap,const unsigned char pin[32],int host);
enum { FLN_NONE, FLN_BACK, FLN_CREATE, FLN_JOIN, FLN_START, FLN_KICK, FLN_EDIT, FLN_FILTER, FLN_FILTER_DONE, FLN_CHAT, FLN_PRIVATE };
enum { FLN_IN_LEFT = 1, FLN_IN_RIGHT, FLN_IN_ACCEPT, FLN_IN_BACK, FLN_IN_UP, FLN_IN_DOWN };
typedef struct { int mode, restrictions, breaker, collision; } FlnFilter;
typedef struct FeLan {
    Lan *net;                            /* the host's; NULL: no network play */
    const GameCatalog *cat; GvScreen *scr;
    int in_room;
    /* list */
    LanGame game[LAN_FOUND]; int games, row, button, shown_row, shown_button, shown_games, shown_lock[FLN_ROWS];
    char cell[FLN_ROWS][3][24], count[2][12];
    uint32_t known_event[LAN_FOUND], known_name[LAN_FOUND]; int known;     /* course names already worked out */
    int filter_open, filtered, filter_row; FlnFilter filter, pending_filter; GvList filter_list;
    /* room */
    int slot, shown_slot, light[FLN_SLOTS], action; /* slot: 0 the button, 1.. the players */
    char outrun_points[16], outrun_time[48];
    char laps[8], countdown[160], kick_name[LAN_NAME];
    int kick_slot; uint32_t kick_id;
    int private_slot, chat_scroll; uint32_t private_roster;
    char chat_text[4*(LAN_CHAT+LAN_NAME+80)];

} FeLan;
int  fln_bind(FeLan *, GvScreen *, int room);   /* 0: an authored object is missing */
void fln_sync(FeLan *, float ms);   /* ms: time since the last call, for the row highlight */
int  fln_input(FeLan *, int in);         /* FLN_* action */
/* A tap in centred 640x480 coordinates: selects, and returns the input it stands for (FLN_IN_ACCEPT) or 0. */
int  fln_tap(FeLan *, float x, float y);
int fln_filter_match(const FeLan *, const LanGame *, const FlnFilter *);
int fln_filter_input(FeLan *, int);
int  fln_event(const FeLan *);           /* catalogue index of the room's event, -1 = not in this copy of the game */
int  fln_can_start(const FeLan *);
int  fln_can_edit(const FeLan *);
int  fln_mode_available(int kind, int downhill);
uint32_t fln_notice_key(int why);
/* Authored generic sheets: ask 2 leave, 3 notice, 4 Kick / Private Message / Cancel, 5 change event. */
void fln_sheet(GdSpec *, int ask, uint32_t key, const char *message);
void fln_chat_text(FeLan *);
void fln_countdown(FeLan *); /* formats the traced countdown text, also tested without a renderer */
#endif
