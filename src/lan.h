/* lan.h - play on the local network (docs/parity/M12-LAN.md). One player hosts, the others find the game by broadcast; there is no
 * server and nothing leaves the local network. State packets replace lost state; chat uses separate acknowledged messages. */
#ifndef OPENUG2_LAN_H
#define OPENUG2_LAN_H
#include <stddef.h>
#include <stdint.h>
#include "race.h"
#include "lan_outrun.h"
/* Network-only kind, beside the single-player N2_RACE_* values. */
#define LAN_RACE_OUTRUN 8
#define LAN_PROTOCOL 18
#define LAN_DISCOVERY_BYTES 51
#define LAN_OUTRUN_EVENTS 8
#define LAN_PLAYERS 6
#define LAN_PACKET 1200
#define LAN_NAME 16
#define LAN_CAR 16
#define LAN_PORT 23017
#define LAN_FOUND 8
#define LAN_PASSWORD 13
#define LAN_CHAT 161
#define LAN_CHAT_HISTORY 32
#define LAN_SCORE_MAX 1000000000u
enum { LAN_OFF, LAN_SEARCHING, LAN_JOINING, LAN_LOBBY, LAN_LOADING, LAN_COUNTDOWN, LAN_RACE, LAN_RESULTS, LAN_LOST };
enum { LAN_WHY_NONE, LAN_WHY_FULL, LAN_WHY_VERSION, LAN_WHY_RACING, LAN_WHY_TIMEOUT, LAN_WHY_HOST_LEFT, LAN_WHY_KICKED, LAN_WHY_TOO_FEW, LAN_WHY_PASSWORD, LAN_WHY_ROOM };
enum { LAN_WAIT, LAN_COMPARE, LAN_NEED_PASSWORD, LAN_ENTERING };
/* Lead's room capacity rule; independent of the receiver's course catalogue. */
static inline int lan_capacity(uint32_t event, int kind) { return event==4402 ? 3 : kind==N2_RACE_URL ? 6 : 4; }
enum { LAN_FAIL_ENGINE=1, LAN_FAIL_CRASH=2 };
enum { LAN_BRAKE = 1, LAN_NITROUS = 2, LAN_LIGHTS = 4, LAN_SLIDING = 8, LAN_PURGING = 16,
       LAN_SMOKE_FRONT = 32, LAN_SMOKE_REAR = 64, LAN_NITROUS_STRONG = 128 };
static inline unsigned lan_bottle_flags(int burning,int strong) {
    return burning ? LAN_NITROUS | (strong ? LAN_NITROUS_STRONG : 0) : 0;
}
/* Axle flags intentionally coarsen the sender's four wheel decisions. */
static inline unsigned lan_tyre_flags(unsigned mask) {
    return (mask & 3u ? LAN_SMOKE_FRONT : 0) | (mask & 12u ? LAN_SMOKE_REAR : 0);
}
static inline unsigned lan_tyre_mask(unsigned flags) {
    return (flags & LAN_SMOKE_FRONT ? 3u : 0) | (flags & LAN_SMOKE_REAR ? 12u : 0);
}
/* Visual schema 2: numeric catalog values/keys only, never remote strings.
 * Explicit little-endian words on the wire, independent of host struct layout. */
#define LAN_VISUAL_WORDS (40 + 7 + 56 + 56)
#define LAN_VISUAL_BYTES (LAN_VISUAL_WORDS * 4)
#define LAN_VISUAL_CHUNK 96
#define LAN_VISUAL_CHUNKS ((LAN_VISUAL_BYTES + LAN_VISUAL_CHUNK - 1) / LAN_VISUAL_CHUNK)
typedef struct {
    uint32_t car, kit, hood, spoiler, body_rgb, parts[11], widebody, carbon;
    uint32_t rim, rim_style, paint[4], vinyl[4][4]; /* design, three colour part keys */
    uint32_t decal_model[7], decal_texture[56], decal_colour[56];
} LanVisual; /* body_rgb: bit 24 enables low 24-bit RGB fallback/override */
typedef char lan_visual_size_check[sizeof(LanVisual)==LAN_VISUAL_BYTES?1:-1];
int lan_visual_valid(const LanVisual *);
typedef struct {                       /* a car at one race tick; metres, radians, metres per second */
    uint32_t tick;
    float pos[3], heading, pitch, roll, vel[3], steer, lift;     /* lift: the body's reference plane above pos */
    uint16_t rpm; uint8_t flags, revs, load; /* normalized idle..max revs and load: 0..255 */
    uint32_t flame_count, purge_key;       /* latest event persists until the next event; fitted purge part */
    float flame_strength;                /* emitter duration, 0..1 (turbo level 3 plus bonus) */
} LanPose;
/* Consume the latest burst once, even across lost, repeated or reordered packets. Counter wraps modulo 2^32. */
static inline float lan_flame(const LanPose *p, uint32_t *seen) {
    if ((int32_t)(p->flame_count - *seen) <= 0) return 0;
    *seen = p->flame_count;
    return p->flame_strength;
}
typedef struct {
    int present, ready, loaded, finished, failed, quit; /* failed: LAN_FAIL_* (0 while running) */
    char name[LAN_NAME], car[LAN_CAR];
    float paint[3];
    uint32_t visual_revision;
    uint32_t finish_tick, score;             /* banked drift points, 0..LAN_SCORE_MAX */
    int has_pose; LanPose pose, before;      /* the last two poses heard */
    double heard;                            /* when the last pose came in */
} LanPlayer;
/* Keep a discrete burn on its own tick. A dropped release can last only
 * as long as the position extrapolation for the same pose. */
static inline double lan_pose_horizon(double hz) { return hz/4; }
static inline unsigned lan_bottle_at(const LanPlayer *p,int tick,double hz) {
    if(!p || !p->present || !p->has_pose || p->finished || p->failed || p->quit || tick<0 || !(hz>0))return 0;
    const LanPose *s=(uint32_t)tick<p->pose.tick ? &p->before : &p->pose;
    double age=(double)tick-s->tick;
    if(age<0 || age>lan_pose_horizon(hz) || !(s->flags&LAN_NITROUS))return 0;
    return s->flags & (LAN_NITROUS|LAN_NITROUS_STRONG);
}
typedef struct { uint32_t event, seed, revision; uint8_t laps, reverse, traffic, opponents, kind, target, minutes; } LanRace;
typedef struct { char name[LAN_NAME]; int players, open, locked, restrictions, breaker, collision, ms; LanRace race; uint32_t id; unsigned char addr[4]; uint16_t port; double heard; } LanGame;   /* ms: time to its answer */
typedef struct { uint32_t sequence; int sender, target; char name[LAN_NAME], text[LAN_CHAT]; } LanChat;
typedef struct Lan Lan;

Lan *lan_create(void);
int lan_available(void);                 /* local play remains available without the room library */
void lan_destroy(Lan *l);
int lan_host(Lan *l, const char *name, const char *car, uint16_t port);   /* port 0 = any free one (tests) */
int lan_search(Lan *l, uint16_t port);                                    /* asks the local network for games on this port */
void lan_ask(Lan *l, const unsigned char addr[4]);                        /* while searching: also ask this address, every second */
/* While searching, every few seconds: also ask each address next to this one (the last number 1 to 254). iOS lets an application
 * broadcast only with a special permission from Apple; this needs none. lan_ask_local: do so for this machine's own private
 * networks, looked up at every lan_search. */
void lan_ask_near(Lan *l, const unsigned char addr[4]);
void lan_ask_local(Lan *l, int on);
int lan_games(const Lan *l, LanGame *out, int max);
/* Begin a pending join. Compare the public fingerprint with the host's
 * screen. Only a verified room can ask for or receive a password. */
int lan_join(Lan *l, const LanGame *game, const char *name, const char *car);
int lan_join_step(const Lan *);
int lan_room_pin(const Lan *,unsigned char out[32]);
int lan_confirm_pin(Lan *,const unsigned char seen[32]);
int lan_submit_password(Lan *,const char *password);
int lan_set_password(Lan *, const char *password); /* host, before any guest joins; empty = unlocked */
/* Bounded printable ASCII, no control or extended bytes. */
static inline int lan_text_valid(const char *s, size_t max) {
    if (!s) return 0;
    for (size_t k = 0; k <= max; k++) {
        unsigned char c = (unsigned char)s[k];
        if (!c) return 1;
        if (k == max || c < 32 || c > 126) return 0;
    }
    return 0;
}
/* Lobby only; target -1 = room, otherwise the selected player. One pending client line.
 * Accepted lines retry until acknowledged; at most two new lines per second per sender. */
int lan_chat_send(Lan *, int target, const char *text);
uint32_t lan_roster(const Lan *);
int lan_chat_private(Lan *, int target, uint32_t roster, const char *text);
const LanChat *lan_chat_line(const Lan *, int oldest_index);
int lan_chat_count(const Lan *);
int lan_chat_failed(Lan *); /* consumes a stale private-recipient notice */
void lan_leave(Lan *l);
/* Call every frame; now is a steadily rising time in seconds. */
void lan_update(Lan *l, double now);

int lan_state(const Lan *l);
int lan_why(const Lan *l);
int lan_is_host(const Lan *l);
int lan_slot(const Lan *l);                   /* this player's number, -1 outside a game */
uint16_t lan_port(const Lan *l);
const LanPlayer *lan_player(const Lan *l, int slot);
const LanRace *lan_race(const Lan *l);
/* Outrun adapter (no game/world ownership). IDs in the rules state are compact
 * participant IDs; lan_outrun_slot maps them to stable room slots, including holes.
 * Host calls lan_outrun_tick once per 60 Hz race tick, samples indexed by room
 * slot. Missing/terminal players leave the match permanently. Returns -1 on
 * invalid samples/state, otherwise the number of rule events produced.
 * All peers read the authoritative state; NULL outside an active match.
 * Loading is requested once per district via lan_outrun_load (0 = no request).
 * Then call lan_loaded; lan_update coordinates everybody loaded -> countdown ->
 * race, exactly as for the first start. Results appear only at match end.
 * lan_outrun_done is level-triggered, including host loss/abort.
 * Events are non-clock rule notifications since the last read, in revision
 * order, with exactly-once consumption. Poll until empty. The latest eight
 * persist on the wire, independently of datagram delivery. If a reader falls
 * behind, *resync=1: refresh presentation from the full state (transient events
 * older than the journal are unavailable). Clocks always come from state.
 * One match starts a fresh journal; pointers live until the next mutation. */
typedef struct { uint32_t revision, round, tick; uint8_t kind, participant; } LanOutrunEvent;
/* Host, idle lobby, before Start: shared escape units (default metric). */
int lan_outrun_units(Lan *, int imperial);
int lan_outrun_tick(Lan *, const lan_outrun_sample samples[LAN_PLAYERS]);
const lan_outrun *lan_outrun_state(const Lan *);
/* A completed district can arrive with the next lobby update. The
 * revision and room slot identify the old race, even after room edits. */
const lan_outrun *lan_outrun_result(const Lan *,uint32_t revision,int slot,int *participant);
int lan_outrun_slot(const Lan *, unsigned participant);
int lan_outrun_events(Lan *, LanOutrunEvent out[LAN_OUTRUN_EVENTS], int *resync);
uint32_t lan_outrun_load(Lan *);
int lan_outrun_done(const Lan *);

double lan_go_in(const Lan *l, double now);   /* seconds until the race starts, during the countdown */
double lan_race_time(const Lan *, double now);     /* seconds since the common start, 0 before it */

/* Lobby only; unchanged configurations produce no new revision. Complete wire data
 * still needs validation against the receiver's car catalog before assembly. */
int lan_set_visual(Lan *, const LanVisual *);
int lan_visual(const Lan *, int slot, LanVisual *out);
void lan_set_car(Lan *l, const char *car);
void lan_set_paint(Lan *l, const float paint[3]);
void lan_set_ready(Lan *l, int ready);
int lan_set_race(Lan *l, const LanRace *race); /* host, idle lobby; changes clear guest readiness; 0 = refused */
void lan_set_score(Lan *l, uint32_t score); /* Direct updates are ignored in Drift. Its bank comes from replay. */
int lan_start(Lan *l, const LanRace *race);   /* host: ready -> loading, otherwise a ten second room countdown */
double lan_start_in(const Lan *l, double now); /* room countdown; -1 when inactive; now < 0 uses last update */
int lan_start_failed(Lan *l);                  /* consumes a room notice, LAN_WHY_TOO_FEW or LAN_WHY_TIMEOUT */
uint32_t lan_player_id(const Lan *l, int slot); /* host: identity for a pending kick sheet */
int lan_kick(Lan *l, int slot, uint32_t identity); /* host only, lobby; rejects a reused slot */
void lan_loaded(Lan *l);                      /* the track is up; the host starts the countdown when all are */
void lan_pose(Lan *l, const LanPose *pose);
void lan_finished(Lan *l, uint32_t tick);
void lan_failed(Lan *l);
void lan_failure(Lan *l, int reason); /* engine or crash; first terminal state wins */
/* Results order: finishers, racers still running, failed, then quit. */
static inline int lan_result_key(int finished, int failed, int quit) {
    return finished ? 0 : failed ? 2 : quit ? 3 : 1;
}
static inline int lan_score_after(int a, uint32_t score_a, int b, uint32_t score_b) {
    return a > b || (a == b && score_a < score_b);
}
static inline int lan_result_after(int a, double time_a, float progress_a, int b, double time_b, float progress_b) {
    return a > b || (a == b && ((a == 0 && time_a > time_b) || (a == 1 && progress_a < progress_b)));
}
void lan_lobby(Lan *l);                       /* host: back from the results */
/* Another player's car at the given race tick: between its last two poses, or up to a quarter second beyond them. */
int lan_sample(const LanPlayer *p, double tick, double ticks_per_second, LanPose *out);
#ifdef LAN_TEST
/* Plaintext codec fixtures only. The runtime goes through the transport. */
void lan_receive(Lan *l, const unsigned char *data, size_t len, const unsigned char addr[4], uint16_t port, double now);
#endif
#endif
