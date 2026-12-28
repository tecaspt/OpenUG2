/* input_script.h -- scripted input for deterministic runs (PLAN-M1 U3). Only builds SDL_Event structs; no SDL
 * init needed.
 *
 * Spec: commands separated by commas or whitespace; "@FILE" reads the commands from FILE ('#' starts a comment
 * line tail). A command is "FRAME:what":
 *   F:key=NAME      key down at F, up at F+1 (SDL key name; '_' also stands for a space)
 *   F:text=TEXT     one text-input event (non-whitespace text, at most 31 bytes)
 *   F:pad=BUTTON    controller button down at F, up at F+1 (SDL game controller button name, which=0)
 *   F:click=X:Y     mouse move + left button down at F, up at F+1; which=SDL_TOUCH_MOUSEID. X,Y are
 *                   normalised 0..1 window fractions, scaled with win_w/win_h
 *   F:move=X:Y      pointer motion of a real mouse (which=0), without a button
 *   F:fdown=ID:X:Y  SDL_FINGERDOWN, finger ID, X,Y normalised 0..1
 *   F:fup=ID        SDL_FINGERUP at that finger's last down position (a tap)
 *   F:tdown=BTN / F:tup=BTN
 *                   touch button press/release (BTN: TcButton number or name: steer_l steer_r gas brake nos
 *                   handbrake camera pause shift_up shift_down enter_race). Emitted as SDL_USEREVENT with
 *                   user.code = 1 (down) / 0 (up) and user.data1 = (void*)(intptr_t)BTN; main resolves it
 *                   through tc_layout into finger events.
 *   F:hold=SRC:ACT / F:rel=SRC:ACT / F:tap=SRC:ACT
 *                   scripted action hold, release, or press at F released at F+1, for two-player runs. SRC is
 *                   kb or pad0..pad4; ACT is a Controls action (throttle brake steer_left steer_right handbrake
 *                   nitrous nos shift_up shift_down look_back camera hud pause reset_car enter_race world_map
 *                   read_sms career_stats) or a menu action (start accept back). Emitted as SDL_USEREVENT with
 *                   user.code = 2 (down) / 3 (up), user.data1 = (void*)(intptr_t)source index (0 kb, 1 + k pad k)
 *                   and user.data2 = (void*)(intptr_t)action (CB_ACT_* value, or IS_ACT_*). controls_sdl.h
 *                   (cx_event_source, cx_synth_set) consumes them.
 *   F:shot=PATH     screenshot request at frame F (see is_shot)
 *   F:quit          quit request at frame F (see is_quit)
 *   wait=NAME       gate: the script stops at this point - no later command fires, an earlier hold
 *                   keeps its state - until the named screen has been reported up by the host
 *                   (is_screen). NAME is one of the SCRIPT screen= tokens (CAREER_LOT, PAUSE, SMS,
 *                   CAREER, MAIN, ...). On the first frame its screen is up the tail resumes exactly
 *                   where the gate sits, keeping every later command's relative spacing. This exists
 *                   because the career hand-over's city reload finishes on wall-clock time, not game
 *                   frames: a fixed frame for "press Return once the lot is open" is minutes early
 *                   on a contended GPU and lands on a half-open lot on a quiet one. Screens latch
 *                   once seen; a wait whose screen never appears holds the rest of the script - so
 *                   it belongs BEFORE the quit:, which needs no screen and always fires last.
 */
#ifndef OPENUG2_INPUT_SCRIPT_H
#define OPENUG2_INPUT_SCRIPT_H

#include <SDL.h>

#ifdef __cplusplus
extern "C" {
#endif

#define IS_MAX_ITEMS 512
#define IS_GATE_MAX 32      /* wait= gates live in a 32-bit armed mask; a script that long is a bug */
#define IS_PATH_MAX 192

enum { IS_KEY, IS_PAD, IS_CLICK, IS_FDOWN, IS_FUP, IS_TDOWN, IS_TUP, IS_SHOT, IS_QUIT, IS_SHOLD, IS_SREL, IS_STAP, IS_WAIT, IS_MOVE, IS_TEXT };

/* Screen names of wait=, matched against main.c's SCRIPT screen= token table (the FEM_SCR_* names plus
 * PAUSE). Stored by index so is_screen_name can reject a bad one at parse time. */
extern const char *const IS_SCREEN_NAMES[];
#define IS_SCREEN_COUNT 19

/* Menu actions of hold/rel/tap, above the CB_ACT_* range (which stays below 32 so it fits a held-bit mask). */
enum { IS_ACT_START = 32, IS_ACT_ACCEPT = 33, IS_ACT_BACK = 34 };
#define IS_SRC_COUNT 6          /* source indices: 0 kb, 1..5 pad0..pad4 */

typedef struct IsItem {
    long frame;
    int kind;
    int a;               /* key code / button / finger id / touch button / source index (hold, rel, tap) */
    int b;               /* action (hold, rel, tap) */
    int scancode;
    float x, y;
    char path[IS_PATH_MAX];
} IsItem;

typedef struct InputScript {
    int n;
    IsItem item[IS_MAX_ITEMS];
    unsigned screens_seen;                 /* bitmask of IS_SCREEN_NAMES indices the host reported */
    unsigned gate_release;                 /* bitmask of wait= gates (by item index) released; a set bit no longer holds */
    long wait_shift;                       /* scripted frames after a gate are read this many later */
    int verbose;                           /* --input-script-verbose: one line per gate release */
} InputScript;

/* Returns 1 on success; 0 with a message in err (n bytes) on bad input. */
int is_parse(InputScript *s, const char *spec_or_at_file, char *err, size_t n);
/* Writes the events due at `frame` (releases of earlier taps first, then new events); returns the count (<= max).
 * A wait= gate that opens on this frame shifts every command behind it onto this frame (see wait_shift). */
int is_events(InputScript *s, long frame, SDL_Event *out, int max, int win_w, int win_h);
/* The scripted frame actually readable at real frame `frame`, with gates applied (it also releases
 * the gates whose screens latched). Callers that compare frames (is_shot, is_quit) use it; so does
 * the host, once per frame, before anything else asks the script. */
long is_script_frame(InputScript *s, long frame);
/* How many wait= gates have not released yet (for the --input-script-verbose line). */
int is_script_gates_open(const InputScript *s);
/* Reports which screen the host is on (name from the SCRIPT screen= table, or "NONE"); the SCRIPT line
 * prints PAUSE in place of a front-end name, so this is fed the same token the log carries. Unknown
 * names are ignored. Latches: a screen once seen stays seen, which is what makes a wait one-shot. */
void is_screen(InputScript *s, const char *screen_name);
/* 1 when the named screen has been reported since the run started (for logging and tests). */
int is_screen_seen(const InputScript *s, const char *screen_name);
/* Clears one latch, so a wait=NAME gate cannot release off a screen the host named during an
   earlier, unrelated phase (e.g. the menu-boot MAIN before a reload a gate is meant to cover). */
void unscreen(InputScript *s, const char *screen_name);
/* Screenshot path scheduled at real frame `frame`, gates included, or NULL. */
const char *is_shot(const InputScript *s, long frame);
/* 1 once the quit frame is reached in script time (gates included). */
int is_quit(const InputScript *s, long frame);

#ifdef __cplusplus
}
#endif
#endif
