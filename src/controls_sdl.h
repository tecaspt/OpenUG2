/* controls_sdl.h -- the SDL side of the Controls feature: the joysticks the game has opened with their
 * default or persisted bindings, platform key/axis names for the screen, per-frame joystick samples for the
 * capture, persistence, and the binding lookups the driving code uses instead of fixed keys
 * (CONTROLS_SPEC 8 "Game input", decisions D2-D6). The pure model is controls_bind.h. */
#ifndef OPENUG2_CONTROLS_SDL_H
#define OPENUG2_CONTROLS_SDL_H

#include <SDL.h>

#include "controls_bind.h"
#include "controls_menu.h"
#include "settings.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct CxInput {
    CbBindings b;                      /* what the game queries and the Controls screen edits */
    SDL_Joystick *joy[CB_MAX_PADS];
    SDL_GameController *gc[CB_MAX_PADS];   /* only to ask SDL for axis names */
    StProfile *profile;                /* carries the joystick device records (heap) */
    char profile_root[512];
    int have_root;
    int profile_writable;              /* the profile file is absent (to be created) or was loaded: only then may it be written */
    Uint8 hat_prev[CB_MAX_PADS][CB_BIND_POVS];   /* last hat state per pad, for press edges */
    Uint8 vbtn_prev[CB_MAX_PADS][CB_VBTN_COUNT]; /* last trigger-as-button state per pad, for press edges */
    int ready;
    uint32_t virt_held;                /* on-screen touch buttons held: bit `a` = action a (touch_controls.h) */
    uint32_t synth_held[1 + CB_MAX_PADS];   /* scripted holds, bit `a` = action a: [0] keyboard, [1 + i] pad i (cx_synth_set) */
    SDL_JoystickID fake_id[CB_MAX_PADS];    /* instance id of a fake pad (cx_fake_pads), 0 for a real or absent slot */
} CxInput;

/* ---- input sources (two-player routing) ----
 * A source is one physical input family; a player owns a disjoint mask of them. A single player uses
 * CX_SRC_ALL, which makes every _src query identical to its legacy form. */
#define CX_SRC_KEYBOARD  (1u << 0)
#define CX_SRC_TOUCH     (1u << 1)
#define CX_SRC_PAD(i)    (1u << (2 + (i)))      /* i in 0..CB_MAX_PADS-1: the pad in slot i */
#define CX_SRC_ALL       0xFFFFFFFFu
/* Synthetic event vocabulary shared with input_script.h: SDL_USEREVENT with user.code CX_EV_SYNTH_DOWN / _UP,
 * user.data1 = source index (0 keyboard, 1 + i pad i, the synth_held index) and user.data2 = action. */
#define CX_EV_SYNTH_DOWN 2
#define CX_EV_SYNTH_UP   3
#define CX_FAKE_ID_BASE  0x7F000000          /* fake pad i reports SDL instance id CX_FAKE_ID_BASE + i + 1 */

/* Opens the joysticks, applies the defaults, then the persisted keyboard table and device records. The SDL
 * joystick subsystem must be initialised. Never fails: without a store the defaults stay. */
void cx_init(CxInput *c);
void cx_shutdown(CxInput *c);
/* Writes the keyboard table (INI store) and the device records (profile OPENUG2). 0 on success. */
int cx_save(CxInput *c);
/* Platform names for the screen (decision D2). */
void cx_platform(CxInput *c, CmPlatform *out);
/* One frame of pad `i` for the capture. */
void cx_sample(const CxInput *c, int i, CbPadSample *out);

/* ---- driving queries ---- */
/* The action is held on the keyboard (`keys` = SDL_GetKeyboardState) or any pad (a bound button or POV). */
int cx_action_down(const CxInput *c, const Uint8 *keys, int action);
/* A key-down event's scancode belongs to the action. */
int cx_key_is(const CxInput *c, int scancode, int action);
/* The key is bound to one of the actions of the Controls screen; developer hot keys stand back for it. */
int cx_key_bound(const CxInput *c, int scancode);
/* A joystick button-down event belongs to the action. */
int cx_joy_button_is(const CxInput *c, SDL_JoystickID instance, int button, int action);
/* Bit `a` (actions are < 32) is set when this joystick event newly pressed a control bound to action `a`: a
 * button-down, a hat direction that was not held before, or an analog trigger (virtual button 14/15) that crossed its
 * press threshold. Other events, releases and a held hat or trigger give 0. Use it
 * for actions the host performs once per press; call it once per event. */
uint32_t cx_joy_edges(CxInput *c, const SDL_Event *e);
/* Throttle +1 .. brake -1, steering +1 left .. -1 right; the digital actions win, the pad axes fill in. */
float cx_throttle(const CxInput *c, const Uint8 *keys);
float cx_steer(const CxInput *c, const Uint8 *keys);
int cx_showroom_orbit(const CxInput *c, float *vertical);

/* The same queries restricted to the sources in `mask` (CX_SRC_*). The legacy functions above are these with CX_SRC_ALL.
 * Scripted holds (synth_held) count as the keyboard / the pad they name. */
int cx_action_down_src(const CxInput *c, const Uint8 *keys, int action, uint32_t mask);
float cx_throttle_src(const CxInput *c, const Uint8 *keys, uint32_t mask);
float cx_steer_src(const CxInput *c, const Uint8 *keys, uint32_t mask);
/* Which source produced the event: CX_SRC_KEYBOARD for keyboard and non-touch mouse events, CX_SRC_TOUCH for finger events,
 * touch-mouse events and touch-button user events, CX_SRC_PAD(i) for joystick/controller events (real instance ids or fake
 * ids) and for synthetic hold events; 0 when the event has no input source. */
uint32_t cx_event_source(const CxInput *c, const SDL_Event *e);
/* Sets or clears a scripted hold. src_index 0 = keyboard, 1 + i = pad i; action < 32. Out-of-range arguments are ignored. */
void cx_synth_set(CxInput *c, int src_index, int action, int down);
/* Makes slots present with default bindings and no SDL device until `n` pads are present (n <= CB_MAX_PADS); returns how
 * many fake pads were created. A fake pad reads no axes or buttons; scripted holds and fake-id events drive it. */
int cx_fake_pads(CxInput *c, int n);

#ifdef __cplusplus
}
#endif
#endif
