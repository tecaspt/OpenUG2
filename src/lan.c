#if !defined(_WIN32) && !defined(_DEFAULT_SOURCE)
#define _DEFAULT_SOURCE
#endif
#ifdef __APPLE__
#define _DARWIN_C_SOURCE
#endif
#include "lan.h"
#include "lan_timing.h"
#include "lan_progress.h"
#include "lan_room.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef int socklen_t;
#define close closesocket
#else
#include <arpa/inet.h>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

#define MAGIC 0x3247554fu           /* "OUG2" */
#define VERSION LAN_PROTOCOL
#define PACKET LAN_PACKET
#define NEAR 4
#define TIMEOUT 5.0                 /* seconds without a word before a player is gone */
#define LOADING_TIMEOUT 60      /* a machine that loads the track may be silent for a while; a player who leaves says so */
#define COUNTDOWN 5.0
enum { MSG_ASK = 1, MSG_GAME, MSG_ME, MSG_ALL, MSG_NO, MSG_BYE, MSG_KICK, MSG_JOIN, MSG_CHAT, MSG_CHAT_ACK, MSG_VISUAL, MSG_VISUAL_ACK, MSG_CHECK, MSG_OFFER };
#define CHAT_QUEUE 16
/* Header 20, race 19, players 6*113, roster/sequence 8, presence 1,
 * canonical state 196, slots 4, journal floor/count 5, eight events 8*14. */
typedef char lan_outrun_packet_fits[20+19+LAN_PLAYERS*113+8+1+LOR_STATE_BYTES+4+5+LAN_OUTRUN_EVENTS*14<=LAN_SESSION_BODY?1:-1];
/* Loading has no poses. A course snapshot never carries Outrun state. */
typedef char lan_layout_packet_fits[20+19+LAN_PLAYERS*48+8+1+2+LAN_LAYOUT_GATES*20<=LAN_SESSION_BODY?1:-1];
typedef char lan_results_packet_fits[20+19+LAN_PLAYERS*113+8+1+4+5+LAN_PLAYERS*9<=LAN_SESSION_BODY?1:-1];
typedef char lan_drift_packet_fits[18+113+10+LAN_DRIFT_BATCH*(13+16)<=LAN_SESSION_BODY?1:-1];
typedef struct {
    uint32_t first,count;
    LanDriftProfile profile;
    LanDriftSample sample[LAN_DRIFT_BATCH];
} DriftBatch;
typedef struct {
    LanReplayDrift replay;
    LanDriftProfile profile;
    LanDriftQueue local;
    DriftBatch pending[LAN_PLAYERS];
    int ending;
    double end_at;
} DriftReports;
typedef struct {
    LanLayout layout;
    LanReplayCrossing replay;
    DriftReports drift;
    void *ctx;
    LanProgress local;
    LanCrossing pending[LAN_PLAYERS];
    uint32_t ack[LAN_PLAYERS];
} Timing;
typedef struct { LanChat line[CHAT_QUEUE]; int head, count; uint32_t next; } ChatQueue;
typedef LanEndpoint Peer;
typedef char lan_wire_budget[LAN_PACKET==LAN_SESSION_WIRE?1:-1];
typedef struct {
    uint32_t revision, checksum;
    unsigned mask;
    unsigned char bytes[LAN_VISUAL_BYTES];
} VisualTransfer;
#define VISUAL_ALL ((1u << LAN_VISUAL_CHUNKS) - 1)
struct Lan {
    int sock, state, why, slot, host;
    LanRoom room;
    LanConfirmation confirmed;  /* public information, kept across a reconnect */
#ifdef LAN_TEST
    unsigned char sent[PACKET]; size_t sent_len; unsigned sent_count;
    LanDatagram emit;
    void *emit_ctx;
    uint16_t test_port;
#endif
    uint16_t port, ask_port;
    unsigned char ask[4];           /* an address given by the player; 0 = none */
    unsigned char near[NEAR][4]; int nears, near_at, local; double last_near;     /* networks to ask address by address */
    uint32_t id, key[LAN_PLAYERS];  /* room and occupant IDs within a protected connection */
    Peer peer[LAN_PLAYERS];
    double heard[LAN_PLAYERS], last_sent, last_ask, go_at, started, now;
    LanPlayer player[LAN_PLAYERS];
    double room_at, load_until, blocked_until; int starting;
    struct { unsigned char addr[4]; double until; } banned[64]; /* IPv4, regardless of source port [port choice] */
    int chat_accepted[LAN_PLAYERS]; uint32_t chat_roster;
    uint32_t roster, chat_received[LAN_PLAYERS], chat_next, chat_seen;
    ChatQueue chat_queue[LAN_PLAYERS];
    LanChat chat_pending, chat_history[LAN_CHAT_HISTORY];
    int chat_waiting, chat_count, chat_head, chat_failed;
    double chat_at[LAN_PLAYERS], chat_local_at, chat_sent;
    char password[LAN_PASSWORD];
    VisualTransfer visual[LAN_PLAYERS];
    unsigned visual_ack[LAN_PLAYERS][LAN_PLAYERS]; /* recipient, owner */
    double visual_sent;
    uint32_t sent_sequence, received_sequence;
    int sequence_seen, outrun_active, outrun_imperial;
    lan_outrun outrun;
    uint8_t outrun_slot[4];
    unsigned outrun_recipients;
    uint32_t outrun_result_revision;
    LanOutrunEvent outrun_events[LAN_OUTRUN_EVENTS];
    unsigned outrun_count;
    uint32_t outrun_seen, outrun_loaded, outrun_floor;
    LanRace race;
    Timing timing;
    LanStandings standings;
    unsigned result_peers;
    LanGame game[LAN_FOUND]; int games;
};

/* ---- packets: little-endian, every read checked ---- */
typedef struct { unsigned char *p; size_t n, cap; } Out;
typedef struct { const unsigned char *p; size_t n, at; int bad; } In;
static void put(Out *o, uint32_t v, int bytes) { while (bytes--) { if (o->n < o->cap) o->p[o->n++] = (unsigned char)v; v >>= 8; } }
static void putf(Out *o, float v) { uint32_t u; memcpy(&u, &v, 4); put(o, u, 4); }
static void puts_(Out *o, const char *s, int size) { for (int i = 0, end = 0; i < size; i++) { if (!s[i]) end = 1; put(o, end ? 0 : (unsigned char)s[i], 1); } }
static uint32_t get(In *i, int bytes) {
    uint32_t v = 0;
    if (i->n - i->at < (size_t)bytes) { i->bad = 1; i->at = i->n; return 0; }
    for (int k = 0; k < bytes; k++) v |= (uint32_t)i->p[i->at++] << (8 * k);
    return v;
}
static float getf(In *i, float limit) { uint32_t u = get(i, 4); float v; memcpy(&v, &u, 4); if (!isfinite(v) || fabsf(v) > limit) { i->bad = 1; return 0; } return v; }
static void gets_(In *i, char *s, int size) {       /* printable text only: it is drawn and logged */
    for (int k = 0; k < size; k++) { unsigned char c = (unsigned char)get(i, 1); s[k] = (char)(c && (c < 32 || c == 127) ? '?' : c); }
    s[size - 1] = 0;
}
static void get_text(In *i, char *s, int size) {
    int end = 0;
    for (int k = 0; k < size; k++) {
        unsigned c = get(i, 1); s[k] = (char)c;
        if ((end && c) || (c && (c < 32 || c > 126))) i->bad = 1;
        if (!c) end = 1;
    }
    if (!end) i->bad = 1;
    s[size - 1] = 0;
}
static void put_pose(Out *o, const LanPose *p) {
    put(o, p->tick, 4);
    for (int k = 0; k < 3; k++) putf(o, p->pos[k]);
    putf(o, p->heading); putf(o, p->pitch); putf(o, p->roll);
    for (int k = 0; k < 3; k++) putf(o, p->vel[k]);
    putf(o, p->steer); putf(o, p->lift); put(o, p->rpm, 2); put(o, p->flags, 1);
    put(o, p->revs, 1); put(o, p->load, 1); put(o, p->flame_count, 4); putf(o, p->flame_strength); put(o, p->purge_key, 4);
}
static void get_pose(In *i, LanPose *p) {
    p->tick = get(i, 4);
    for (int k = 0; k < 3; k++) p->pos[k] = getf(i, 1e5f);
    p->heading = getf(i, 100); p->pitch = getf(i, 10); p->roll = getf(i, 10);
    for (int k = 0; k < 3; k++) p->vel[k] = getf(i, 500);
    p->steer = getf(i, 10); p->lift = getf(i, 10); p->rpm = (uint16_t)get(i, 2); p->flags = (uint8_t)get(i, 1);
    p->revs = (uint8_t)get(i, 1); p->load = (uint8_t)get(i, 1); p->flame_count = get(i, 4);
    p->flame_strength = getf(i, 1); p->purge_key = get(i, 4);
    if (p->flame_strength < 0 || ((p->flags & LAN_NITROUS_STRONG) && !(p->flags & LAN_NITROUS))) i->bad = 1;
}
static void put_player(Out *o, const LanPlayer *p) {
    put(o, (uint32_t)(p->present | p->ready << 1 | p->loaded << 2 | p->finished << 3 | p->quit << 4 | p->has_pose << 5 | (p->failed != 0) << 6 | (p->failed == LAN_FAIL_CRASH) << 7), 1);
    puts_(o, p->name, LAN_NAME); puts_(o, p->car, LAN_CAR);
    for (int k = 0; k < 3; k++) put(o,(uint32_t)lroundf(p->paint[k]*255),1);
    put(o, p->finish_tick, 4); put(o, p->score, 4); put(o,p->visual_revision,4);
    if (p->has_pose) put_pose(o, &p->pose);
}
static void put_race(Out *o, const LanRace *r) {
    put(o, r->revision, 4); put(o, r->event, 4); put(o, r->seed, 4); put(o, r->laps, 1); put(o, r->reverse, 1); put(o, r->traffic, 1); put(o, r->opponents, 1); put(o, r->kind, 1); put(o, r->target, 1); put(o, r->minutes, 1);
}
static void get_race(In *i, LanRace *r) {
    r->revision = get(i, 4); r->event = get(i, 4); r->seed = get(i, 4); r->laps = (uint8_t)get(i, 1); r->reverse = (uint8_t)get(i, 1);
    r->traffic = (uint8_t)get(i, 1); r->opponents = (uint8_t)get(i, 1); r->kind = (uint8_t)get(i, 1);
    r->target=(uint8_t)get(i,1); r->minutes=(uint8_t)get(i,1);
    if (r->kind > N2_RACE_URL && r->kind != LAN_RACE_OUTRUN) i->bad = 1;
    if (r->kind==LAN_RACE_OUTRUN &&
        (r->event<4091 || r->event>4094 || r->laps!=1 || r->reverse ||
         (r->target!=0 && r->target!=10 && r->target!=20 && r->target!=30 && r->target!=40 && r->target!=50 && r->target!=100) ||
         (r->minutes!=0 && r->minutes!=2 && r->minutes!=5 && r->minutes!=8 && r->minutes!=10))) i->bad=1;
}
static void get_player(In *i, LanPlayer *p) {
    uint32_t f = get(i, 1);
    memset(p, 0, sizeof *p);
    p->present = f & 1; p->ready = f >> 1 & 1; p->loaded = f >> 2 & 1; p->finished = f >> 3 & 1; p->quit = f >> 4 & 1; p->has_pose = f >> 5 & 1; p->failed = !p->finished && (f & 64) ? ((f >> 7) & 1) + 1 : 0;
    if ((f & 128) && !(f & 64)) i->bad = 1;
    gets_(i, p->name, LAN_NAME); gets_(i, p->car, LAN_CAR);
    for (int k = 0; k < 3; k++) p->paint[k]=get(i,1)/255.0f;
    p->finish_tick = get(i, 4); p->score = get(i, 4); p->visual_revision=get(i,4);
    if (p->score > LAN_SCORE_MAX) i->bad = 1;
    if (p->has_pose) get_pose(i, &p->pose);
}
static void begin(Out *o, unsigned char *buffer, int type, uint32_t id) { o->p = buffer; o->n = 0; o->cap = PACKET; put(o, MAGIC, 4); put(o, VERSION, 1); put(o, (uint32_t)type, 1); put(o, id, 4); }

/* ---- socket ---- */
int lan_available(void) {
#ifdef OPENUG2_LAN_TLS
    return 1;
#else
    return 0;
#endif
}
static int open_socket(Lan *l, uint16_t port) {
    if(!lan_available())return 0;
#ifdef LAN_TEST
    if(l->emit){l->port=port ? port : l->test_port;return 1;}
#endif
    struct sockaddr_in a; socklen_t n = sizeof a; int on = 1;
#ifdef _WIN32
    static int up; WSADATA w; if (!up) up = !WSAStartup(MAKEWORD(2, 2), &w);
#endif
    l->sock = (int)socket(AF_INET, SOCK_DGRAM, 0);
    if (l->sock < 0) return 0;
    memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_addr.s_addr = htonl(INADDR_ANY); a.sin_port = htons(port);
    setsockopt(l->sock, SOL_SOCKET, SO_BROADCAST, (const char *)&on, sizeof on);
#ifdef _WIN32
    { u_long yes = 1; ioctlsocket(l->sock, FIONBIO, &yes); }
#else
    fcntl(l->sock, F_SETFL, fcntl(l->sock, F_GETFL, 0) | O_NONBLOCK);
#endif
    if (bind(l->sock, (struct sockaddr *)&a, sizeof a) || getsockname(l->sock, (struct sockaddr *)&a, &n)) { close(l->sock); l->sock = -1; return 0; }
    l->port = ntohs(a.sin_port);
    return 1;
}
/* Home networks, and 100.64/10 for private tunnels between a player's own machines. Everything else is the internet: not answered,
 * not asked. */
static int home_address(const unsigned char a[4]) {
    return a[0] == 127 || a[0] == 10 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && (a[1] & 0xf0) == 16) ||
        (a[0] == 169 && a[1] == 254) || (a[0] == 100 && (a[1] & 0xc0) == 64);
}
static void wire_send(void *ctx,const Peer *peer,const unsigned char *data,size_t n) {
    Lan *l=ctx;
    const unsigned char *addr=peer->addr;
    if(!n || n>LAN_SESSION_WIRE || !peer->port ||
       !(home_address(addr) || (addr[0]&addr[1]&addr[2]&addr[3])==255))return;
#ifdef LAN_TEST
    if(l->emit){l->emit(l->emit_ctx,peer,data,n);return;}
#endif
    if(l->sock<0)return;
    struct sockaddr_in a;
    memset(&a,0,sizeof a);a.sin_family=AF_INET;
    memcpy(&a.sin_addr,addr,4);a.sin_port=htons(peer->port);
    (void)!sendto(l->sock,(const char *)data,n,0,(struct sockaddr *)&a,sizeof a);
}
static void send_to(Lan *l, const Out *o, const unsigned char addr[4], uint16_t port) {
    if(o->n<10 || o->n>LAN_SESSION_BODY)return;
#ifdef LAN_TEST
    if(l->sock<0 && !l->emit) {
        memcpy(l->sent,o->p,o->n);l->sent_len=o->n;l->sent_count++;
        return;
    }
#endif
    Peer peer=lan_endpoint(addr,port);
    if(o->p[5]==MSG_ASK || o->p[5]==MSG_GAME) {
        if(o->n==LAN_DISCOVERY_BYTES)wire_send(l,&peer,o->p,o->n);
        return;
    }
#ifdef OPENUG2_LAN_TLS
    lan_session_send(l->room.session,&peer,o->p,o->n);
#endif
}

/* ---- game ---- */
static void copy(char *to, const char *from, int size) { snprintf(to, (size_t)size, "%s", from ? from : ""); }
static void outrun_event(Lan *, const lan_outrun_event *);
static void stop(Lan *l, int state, int why) {
#ifdef OPENUG2_LAN_TLS
    lan_session_close(l->room.session);
#endif
    memset(&l->room,0,sizeof l->room);
    memset(l->key,0,sizeof l->key);
    if (l->sock >= 0) close(l->sock);
    l->sock = -1; l->state = state; l->why = why; l->slot = -1; l->host = 0; l->games = 0;
    memset(l->visual,0,sizeof l->visual);memset(l->visual_ack,0,sizeof l->visual_ack);
    memset(l->player, 0, sizeof l->player); memset(l->password, 0, sizeof l->password);
    memset(&l->timing,0,sizeof l->timing);
    /* The final table and a host departure can arrive in the same frame.
     * Preserve a completed result until the owner leaves or starts again. */
    if(state!=LAN_LOST || !lan_standings_valid(&l->standings,1))
        l->standings=(LanStandings){0};
    l->result_peers=0;
    memset(l->chat_queue,0,sizeof l->chat_queue);memset(l->chat_received,0,sizeof l->chat_received);
    memset(l->chat_at,0,sizeof l->chat_at);memset(l->chat_history,0,sizeof l->chat_history);
    l->chat_waiting=l->chat_count=l->chat_head=l->chat_failed=0;l->chat_next=l->chat_seen=0;
    l->chat_local_at=-1e9;l->roster=0;
    if(state!=LAN_LOST)l->outrun_recipients=0;
    if(state==LAN_LOST && l->outrun_active){
        /* The host may leave on the same frame as the last result. */
        if(l->outrun.phase<LOR_MATCH_OVER) {
            lan_outrun_event e;l->outrun.phase=LOR_ABORTED;
            if(l->outrun.revision<UINT32_MAX){lor_emit(&l->outrun,&e,LOR_HOST_LEFT,l->outrun.host);outrun_event(l,&e);}
        }
    } else {
        l->outrun_active=0;l->outrun_count=0;l->outrun_imperial=0;
        l->outrun_seen=l->outrun_loaded=l->outrun_floor=0;
    }
    l->sequence_seen=0; l->sent_sequence=l->received_sequence=0;
    l->starting = 0; l->load_until = 0; l->blocked_until = 0; memset(l->banned, 0, sizeof l->banned);
}
Lan *lan_create(void) { Lan *l = calloc(1, sizeof *l); if (l) { l->sock = -1; l->slot = -1; l->chat_local_at=-1e9; } return l; }
void lan_destroy(Lan *l) { if (l) { lan_leave(l); free(l); } }
static void me(Lan *l, int slot, const char *name, const char *car) {
    LanPlayer *p = &l->player[slot];
    memset(p, 0, sizeof *p); p->present = 1; copy(p->name, name, LAN_NAME); copy(p->car, car, LAN_CAR); p->paint[0] = p->paint[1] = p->paint[2] = .7f; l->slot = slot;
}
int lan_host(Lan *l, const char *name, const char *car, uint16_t port) {
    if (!l) return 0;
    lan_leave(l);
#ifdef OPENUG2_LAN_TLS
    if(!lan_session_random(&l->id) || !open_socket(l,port))return 0;
    l->room.session=lan_session_open(l->id,NULL,l->now,wire_send,l);
    if(!l->room.session){stop(l,LAN_OFF,LAN_WHY_ROOM);return 0;}
#else
    (void)port;return 0;
#endif
    l->host = 1; l->state = LAN_LOBBY; l->last_sent = -1; memset(&l->race, 0, sizeof l->race);
    me(l, 0, name, car);
    return 1;
}
void lan_ask_near(Lan *l, const unsigned char addr[4]) {
    if (!l) return;
    for (int k = 0; k < l->nears; k++) if (!memcmp(l->near[k], addr, 3)) return;
    if (l->nears < NEAR) { memcpy(l->near[l->nears++], addr, 4); l->last_near = -1e9; }
}
void lan_ask_local(Lan *l, int on) { if (l) l->local = on; }
static void find_local(Lan *l) {
#ifndef _WIN32
    struct ifaddrs *all, *i;
    if (getifaddrs(&all)) return;
    for (i = all; i; i = i->ifa_next) {
        unsigned char a[4];
        if (!i->ifa_addr || i->ifa_addr->sa_family != AF_INET || !(i->ifa_flags & IFF_UP) || !(i->ifa_flags & IFF_BROADCAST)) continue;
        memcpy(a, &((struct sockaddr_in *)(void *)i->ifa_addr)->sin_addr, 4);
        if (a[0] == 10 || (a[0] == 192 && a[1] == 168) || (a[0] == 172 && (a[1] & 0xf0) == 16) || (a[0] == 169 && a[1] == 254)) lan_ask_near(l, a);
    }
    freeifaddrs(all);
#else
    (void)l;                            /* broadcast reaches everybody there */
#endif
}
int lan_search(Lan *l, uint16_t port) {
    if (!l) return 0;
    lan_leave(l);
    if (!open_socket(l, 0)) return 0;
    l->state = LAN_SEARCHING; l->ask_port = port; memset(l->ask, 0, 4); l->last_ask = l->last_near = -1e9; l->games = 0; l->near_at = 0;
    if (l->local) { l->nears = 0; find_local(l); }
    return 1;
}
void lan_ask(Lan *l, const unsigned char addr[4]) { if (l && l->state == LAN_SEARCHING) { memcpy(l->ask, addr, 4); l->last_ask = -1e9; } }
int lan_games(const Lan *l, LanGame *out, int max) {
    int n = l ? l->games : 0;
    if (n > max) n = max;
    if (n > 0) memcpy(out, l->game, (size_t)n * sizeof *out);
    return n;
}
int lan_join(Lan *l, const LanGame *g, const char *name, const char *car) {
    if(!l || !g || l->state!=LAN_SEARCHING || !g->id || !g->port)return 0;
    LanGame wanted=*g;
    Peer host=lan_endpoint(wanted.addr,wanted.port);
#ifdef LAN_TEST
    if(l->sock<0 && !l->emit) {
        /* Only the direct, in-memory game codec fixtures skip the transport. */
        l->key[0]=42;l->room.step=LAN_ENTERING;
    } else
#endif
    {
#ifdef OPENUG2_LAN_TLS
        int found=0;
        for(int k=0;k<l->games;k++)
            if(l->now-l->game[k].heard<=TIMEOUT && lan_same_event(&l->game[k],&wanted))found=1;
        if(!found){l->why=LAN_WHY_ROOM;return 0;}
        if(!lan_session_random(&l->key[0]))return 0;
        l->room.session=lan_session_open(wanted.id,&host,l->now,wire_send,l);
        if(!l->room.session)return 0;
        l->room.step=LAN_WAIT;
#else
        return 0;
#endif
    }
    memset(l->player,0,sizeof l->player);
    l->room.wanted=wanted;l->race=wanted.race;
    l->id=wanted.id;l->peer[0]=host;l->state=LAN_JOINING;
    l->started=l->heard[0]=l->now;l->last_sent=-1;
    me(l,1,name,car);l->slot=-1;
    return 1;
}
int lan_join_step(const Lan *l) {
    return l && l->state==LAN_JOINING ? l->room.step : LAN_WAIT;
}
int lan_room_pin(const Lan *l,unsigned char out[32]) {
#ifdef OPENUG2_LAN_TLS
    if(!l || !out || !(l->host ? l->state==LAN_LOBBY : lan_join_step(l)==LAN_COMPARE))return 0;
    const unsigned char *pin=lan_session_pin(l->room.session);
    if(!pin)return 0;
    memcpy(out,pin,LAN_PIN_BYTES);
    return 1;
#else
    (void)l;(void)out;return 0;
#endif
}
int lan_confirm_pin(Lan *l,const unsigned char seen[32]) {
#ifdef OPENUG2_LAN_TLS
    if(!l || !seen || lan_join_step(l)!=LAN_COMPARE || !lan_session_confirm(l->room.session,seen))return 0;
    l->confirmed.host=l->peer[0];l->confirmed.room=l->id;
    memcpy(l->confirmed.pin,seen,LAN_PIN_BYTES);
    l->room.step=LAN_WAIT;l->room.checking=1;l->room.check_at=l->now;l->last_sent=-1;
    return 1;
#else
    (void)l;(void)seen;return 0;
#endif
}
int lan_submit_password(Lan *l,const char *password) {
    if(lan_join_step(l)!=LAN_NEED_PASSWORD || !lan_text_valid(password,LAN_PASSWORD-1) ||
       strlen(password)<3)return 0;
    copy(l->password,password,LAN_PASSWORD);
    l->room.step=LAN_ENTERING;l->last_sent=-1;l->heard[0]=l->now;
    return 1;
}
int lan_set_password(Lan *l, const char *password) {
    if (!l || !l->host || l->state != LAN_LOBBY || l->starting ||
        !lan_text_valid(password, LAN_PASSWORD - 1) || (password[0] && strlen(password) < 3)) return 0;
    for (int k = 1; k < LAN_PLAYERS; k++) if (l->player[k].present) return 0;
    memset(l->password, 0, sizeof l->password); copy(l->password, password, LAN_PASSWORD);
    return 1;
}
static void departure_packet(const Lan *l,int recipient,Out *o,unsigned char *b) {
    begin(o,b,MSG_BYE,l->id);put(o,l->key[recipient],4);
}
void lan_leave(Lan *l) {
    if (!l) return;
    int active=l->sock>=0;
#ifdef LAN_TEST
    active|=l->emit!=NULL;
#endif
    if (active && l->state >= LAN_JOINING && l->state != LAN_LOST) {
        unsigned char b[PACKET]; Out o;
        for(int k=l->host?1:0;k<(l->host?LAN_PLAYERS:1);k++) {
            if(l->host && !l->player[k].present)continue;
            departure_packet(l,k,&o,b);
            send_to(l,&o,l->peer[k].addr,l->peer[k].port);
        }
    }
    stop(l, LAN_OFF, LAN_WHY_NONE);
}
static LanPlayer *own(Lan *l) { return !l ? NULL : l->slot >= 0 ? &l->player[l->slot] : l->state == LAN_JOINING ? &l->player[1] : NULL; }
static int players(const Lan *l) { int n = 0; for (int k = 0; k < LAN_PLAYERS; k++) n += l->player[k].present; return n; }

int lan_host_course(Lan *l,const LanLayout *layout,LanReplayCrossing replay,void *ctx) {
    if(!l || !l->host || l->state!=LAN_LOADING || !lan_timed_mode(l->race.kind) ||
       l->timing.replay || !replay || !lan_layout_valid(layout))return 0;
    l->timing.layout=*layout;l->timing.replay=replay;l->timing.ctx=ctx;
    l->last_sent=-1;
    return 1;
}
int lan_host_drift_course(Lan *l,const LanLayout *layout,LanReplayDrift replay,void *ctx) {
    if(!l || !l->host || l->state!=LAN_LOADING || l->race.kind!=N2_RACE_DRIFT ||
       l->timing.drift.replay || !replay || !lan_layout_valid(layout))return 0;
    l->timing.layout=*layout;l->timing.drift.replay=replay;l->timing.ctx=ctx;
    l->last_sent=-1;
    return 1;
}
int lan_record_drift(Lan *l,uint32_t tick,const LanDriftProfile *profile,const LanDriftSample *sample) {
    LanPlayer *p=own(l);
    if(!p || l->state!=LAN_RACE || l->race.kind!=N2_RACE_DRIFT ||
       !p->loaded || p->finished || p->failed || p->quit || !lan_drift_profile_valid(profile))return 0;
    DriftReports *d=&l->timing.drift;
    if(d->ending)return 0;
    if(d->local.count && (d->profile.vehicle_class!=profile->vehicle_class ||
                          d->profile.reference_speed!=profile->reference_speed))return 0;
    if(!lan_drift_record(&d->local,tick,sample))return 0;
    d->profile=*profile;
    return 1;
}
const LanLayout *lan_loading_course(const Lan *l) {
    return l && l->state==LAN_LOADING && l->timing.layout.count?&l->timing.layout:NULL;
}
int lan_record_crossing(Lan *l,uint32_t tick,float x0,float y0,float x1,float y1) {
    LanPlayer *p=own(l);
    if(!p || l->state!=LAN_RACE || !lan_timed_mode(l->race.kind) ||
       !p->loaded || p->finished || p->failed || p->quit)return 0;
    return lan_progress_record(&l->timing.local,tick,x0,y0,x1,y1);
}
const LanStandings *lan_timed_results(const Lan *l,uint32_t revision) {
    return l && l->standings.revision==revision && lan_standings_valid(&l->standings,1)?
           &l->standings:NULL;
}

static void timed_start(Lan *l) {
    unsigned mask=0;
    for(int k=0;k<LAN_PLAYERS;k++)if(l->player[k].present)mask|=1u<<k;
    lan_standings_begin(&l->standings,l->race.revision,mask);
    l->standings.by_score=l->race.kind==N2_RACE_DRIFT;
    l->result_peers=mask;
}
static void timed_outcome(Lan *l,int slot) {
    const LanPlayer *p=&l->player[slot];
    int status=p->finished?LAN_ROW_FINISHED:p->failed==LAN_FAIL_ENGINE?LAN_ROW_ENGINE:
               p->failed==LAN_FAIL_CRASH?LAN_ROW_CRASH:LAN_ROW_QUIT;
    uint32_t tick=p->finished?p->finish_tick:0;
    if(l->standings.by_score)
        lan_standings_record_score(&l->standings,l->race.revision,slot,status,tick,p->score);
    else lan_standings_record(&l->standings,l->race.revision,slot,status,tick);
}

/* Replay the oldest unconfirmed ticks against the host clock. A pose
 * can be ahead of the observations, but cannot fill in missing ticks. */
static void drift_update(Lan *l,int slot,double now) {
    Timing *t=&l->timing;
    DriftReports *d=&t->drift;
    LanPlayer *p=&l->player[slot];
    if(!d->replay || !p->has_pose)return;
    const DriftBatch *b=&d->pending[slot];
    const LanDriftProfile *profile=slot?&b->profile:&d->profile;
    double elapsed=lan_race_time(l,now);
    for(int k=0;k<LAN_DRIFT_BATCH && t->ack[slot]<p->pose.tick;k++) {
        uint32_t tick=t->ack[slot]+1;
        const LanDriftSample *s;
        if(slot) {
            if(tick<b->first || tick-b->first>=b->count)break;
            s=&b->sample[tick-b->first];
        } else {
            s=lan_drift_pending(&d->local,tick);
            if(!s)break;
        }
        uint32_t score=0;
        int rc=d->replay(t->ctx,slot,profile,s,tick,elapsed,&score);
        if(!rc)break;
        if((rc!=1 && rc!=2) || score>LAN_SCORE_MAX || score<p->score) {
            p->quit=1;timed_outcome(l,slot);
            break;
        }
        t->ack[slot]=tick;
        if(!slot)lan_drift_ack(&d->local,tick);
        p->score=score;
        if(rc==2) {
            p->finished=1;p->finish_tick=tick;timed_outcome(l,slot);
            break;
        }
    }
}

/* Process one timed crossing or a Drift batch after this frame's incoming
 * state. A same-tick failure wins over an unconfirmed finish. */
static void timed_update(Lan *l,double now) {
    Timing *t=&l->timing;
    for(int k=0;k<LAN_PLAYERS;k++) {
        LanPlayer *p=&l->player[k];
        if(!p->present || l->standings.row[k].status!=LAN_ROW_RACING)continue;
        if(p->failed || p->quit) { timed_outcome(l,k);continue; }
        if(l->race.kind==N2_RACE_DRIFT){drift_update(l,k,now);continue;}
        const LanCrossing *event=k?&t->pending[k]:lan_progress_next(&t->local);
        if(!event || event->number!=t->ack[k]+1 || !p->has_pose ||
           event->tick>p->pose.tick || !t->replay)continue;
        int rc=t->replay(t->ctx,k,event,lan_race_time(l,now));
        if(rc==0)continue;
        if(rc==1 || rc==2) {
            t->ack[k]=event->number;
            if(!k)lan_progress_ack(&t->local,event->number);
            if(rc==2) { p->finished=1;p->finish_tick=event->tick;timed_outcome(l,k); }
        } else {
            /* A definitively incompatible course cannot award a finish.
             * Withdraw this row so the rest of the field can settle. */
            p->quit=1;timed_outcome(l,k);
        }
        if(k)t->pending[k]=(LanCrossing){0};
    }
}

static void hear_pose(LanPlayer *p, const LanPose *pose, double now) {
    if (p->has_pose && (int32_t)(pose->tick - p->pose.tick) <= 0) return;      /* late or repeated */
    p->before = p->has_pose ? p->pose : *pose; p->pose = *pose; p->has_pose = 1; p->heard = now;
}
static void answer_no(Lan *l, int why, uint32_t id, uint32_t key, const unsigned char addr[4], uint16_t port) {
    unsigned char b[PACKET]; Out o;
    begin(&o, b, MSG_NO, id); put(&o, key, 4); put(&o, (uint32_t)why, 1); send_to(l, &o, addr, port);
}
/* Removal notification: original 0x4d2984; repeats on refused MSG_ME after packet loss. */
static void answer_kick(Lan *l, uint32_t key, const unsigned char addr[4], uint16_t port) {
    unsigned char b[PACKET]; Out o;
    begin(&o, b, MSG_KICK, l->id); put(&o, key, 4); send_to(l, &o, addr, port);
}
uint32_t lan_player_id(const Lan *l, int slot) {
    return l && l->host && slot > 0 && slot < LAN_PLAYERS && l->player[slot].present ? l->key[slot] : 0;
}
static void remove_guest(Lan *l, int slot) {
#ifdef OPENUG2_LAN_TLS
    lan_session_drop(l->room.session,&l->peer[slot]);
#endif
    if(l->state==LAN_RACE && lan_replay_mode(l->race.kind))timed_outcome(l,slot);
    l->result_peers&=~(1u<<slot);
    l->outrun_recipients&=~(1u<<slot);
    memset(&l->player[slot], 0, sizeof l->player[slot]);
    l->key[slot] = 0;
    memset(&l->visual[slot], 0, sizeof l->visual[slot]);
    memset(&l->chat_queue[slot], 0, sizeof l->chat_queue[slot]);
    l->chat_received[slot] = 0; l->chat_at[slot] = -1e9;
    l->roster++; memset(l->visual_ack, 0, sizeof l->visual_ack);
    l->last_sent = -1;
}
int lan_kick(Lan *l, int slot, uint32_t identity) {
    if (!identity || lan_player_id(l, slot) != identity || l->state != LAN_LOBBY) return 0;
    int at = -1;
    for (int k = 0; k < 64; k++) if (l->banned[k].until <= l->now || !memcmp(l->banned[k].addr, l->peer[slot].addr, 4)) { at = k; break; }
    /* If the table is full, joins are refused until an entry expires. */
    if (at >= 0) { memcpy(l->banned[at].addr, l->peer[slot].addr, 4); l->banned[at].until = l->now + 60; }
    if (at < 0) l->blocked_until = l->now + 60;
    answer_kick(l, identity, l->peer[slot].addr, l->peer[slot].port);
    remove_guest(l,slot);
    return 1;
}
static void visual_roster(Lan *l) {
    memset(l->visual_ack,0,sizeof l->visual_ack);
    for(int k=0;k<LAN_PLAYERS;k++)
        if(!l->player[k].present || (!l->host && k!=l->slot)) memset(&l->visual[k],0,sizeof l->visual[k]);
}
/* Drift sends contiguous observations with a cumulative acknowledgement.
 * Class and reference speed stay fixed for a race attempt. Only ticks
 * crossing a gate need the two adjacent physics positions. */
static void put_drift(Out *o,const Timing *t) {
    const LanDriftQueue *q=&t->drift.local;
    if(q->ack>=q->count)return;
    uint32_t first=q->ack+1,count=q->count-q->ack;
    if(count>LAN_DRIFT_BATCH)count=LAN_DRIFT_BATCH;
    put(o,first,4);put(o,count,1);
    put(o,(uint32_t)t->drift.profile.vehicle_class,1);
    putf(o,t->drift.profile.reference_speed);
    for(uint32_t k=0;k<count;k++) {
        const LanDriftSample *s=lan_drift_pending(q,first+k);
        if(!s){o->n=0;return;}
        put(o,s->wheels | s->negative<<3 | s->recovery<<4 | s->crossed<<5,1);
        putf(o,s->speed);putf(o,s->angle);putf(o,s->impulse);
        if(s->crossed) {
            for(int j=0;j<2;j++)putf(o,s->from[j]);
            for(int j=0;j<2;j++)putf(o,s->to[j]);
        }
    }
}

static int get_drift(In *i,DriftBatch *b) {
    b->first=get(i,4);b->count=get(i,1);
    if(!b->first || !b->count || b->count>LAN_DRIFT_BATCH ||
       b->count-1>UINT32_MAX-b->first)return 0;
    b->profile.vehicle_class=(int)get(i,1);
    b->profile.reference_speed=getf(i,FLT_MAX);
    if(!lan_drift_profile_valid(&b->profile))return 0;
    for(uint32_t k=0;k<b->count;k++) {
        LanDriftSample *s=&b->sample[k];
        unsigned flags=get(i,1);
        if(flags&~63u)return 0;
        s->wheels=(uint8_t)(flags&7);s->negative=(uint8_t)(flags>>3&1);
        s->recovery=(uint8_t)(flags>>4&1);s->crossed=(uint8_t)(flags>>5&1);
        s->speed=getf(i,FLT_MAX);s->angle=getf(i,FLT_MAX);s->impulse=getf(i,FLT_MAX);
        if(s->crossed) {
            for(int j=0;j<2;j++)s->from[j]=getf(i,1e5f);
            for(int j=0;j<2;j++)s->to[j]=getf(i,1e5f);
        }
        if(i->bad || !lan_drift_sample_valid(s))return 0;
    }
    return 1;
}

static void host_hears(Lan *l, In *i, int joining, const unsigned char addr[4], uint16_t port, double now) {
    uint32_t key = get(i, 4), revision = get(i, 4); LanPlayer in; int slot = -1, spare = -1;
    char password[LAN_PASSWORD] = {0};
    LanCrossing event={0};
    DriftBatch batch={0};
    get_player(i, &in);
    if (joining) get_text(i, password, LAN_PASSWORD);
    else if(i->at<i->n && l->race.kind==N2_RACE_DRIFT) {
        if(!get_drift(i,&batch))return;
    } else if(i->at<i->n && lan_timed_mode(l->race.kind)) {
        event.number=get(i,4);event.tick=get(i,4);
        for(int k=0;k<2;k++)event.from[k]=getf(i,1e5f);
        for(int k=0;k<2;k++)event.to[k]=getf(i,1e5f);
        if(!event.number || event.number>LAN_CROSSING_LIMIT || !event.tick)return;
    }
    if (i->bad || i->at != i->n || !key || !in.present || !in.name[0]) return;
    for (int k = 1; k < LAN_PLAYERS; k++) {
        if(l->player[k].present && l->peer[k].port==port && !memcmp(l->peer[k].addr,addr,4)) {
            if(l->key[k]!=key)return;
            slot=k;
        }
        else if (!l->player[k].present && spare < 0) spare = k;
    }
    if (slot < 0) {
        /* A delayed state report from a departed player cannot rejoin
         * the room. A new participant always starts with JOIN. */
        if (!joining) return;
        int full = 1;
        for (int k = 0; k < 64; k++) {
            if (l->banned[k].until <= now) full = 0;
            else if (!memcmp(l->banned[k].addr, addr, 4)) { answer_kick(l, key, addr, port); return; }
        }
        if (full || l->blocked_until > now) { answer_kick(l, key, addr, port); return; }
        if (l->starting) { answer_no(l, LAN_WHY_RACING, l->id, key, addr, port); return; }
        if (l->state != LAN_LOBBY || spare < 0 || players(l) >= lan_capacity(l->race.event,l->race.kind)) { answer_no(l, l->state != LAN_LOBBY ? LAN_WHY_RACING : LAN_WHY_FULL, l->id, key, addr, port); return; }
        if(l->room.session && revision!=l->race.revision) {
            answer_no(l,LAN_WHY_ROOM,l->id,key,addr,port);return;
        }
        if (strcmp(password, l->password)) { answer_no(l, LAN_WHY_PASSWORD, l->id, key, addr, port); return; }
        l->roster++;memset(l->visual_ack,0,sizeof l->visual_ack);memset(&l->chat_queue[spare],0,sizeof l->chat_queue[spare]);l->chat_received[spare]=0;l->chat_at[spare]=-1e9;
        slot = spare; memset(&l->player[slot], 0, sizeof l->player[slot]);
        l->key[slot]=key;l->peer[slot]=lan_endpoint(addr,port);
#ifdef OPENUG2_LAN_TLS
        lan_session_admit(l->room.session,&l->peer[slot]);
#endif
    }
    LanPlayer *p = &l->player[slot];
    if(strcmp(p->car,in.car) && l->state==LAN_LOBBY) memset(&l->visual[slot],0,sizeof l->visual[slot]);
    l->heard[slot] = now; p->present = 1;
    memcpy(p->name, in.name, LAN_NAME);
    if (l->state == LAN_LOBBY) { memcpy(p->car, in.car, LAN_CAR); memcpy(p->paint, in.paint, sizeof p->paint);
        if((int32_t)(in.visual_revision-p->visual_revision)>=0)p->visual_revision=in.visual_revision;
        if (revision == l->race.revision) p->ready = in.ready; }
    else if (l->state <= LAN_RACE) {
        if (revision != l->race.revision) return;
        int replayed=lan_replay_mode(l->race.kind);
        if (in.loaded && (!replayed || l->timing.replay || l->timing.drift.replay)) p->loaded = 1;
        if (l->race.kind!=N2_RACE_DRIFT && !p->finished && !p->failed && in.score>p->score) p->score=in.score;
        if (in.has_pose && l->state == LAN_RACE) hear_pose(p, &in.pose, now);
        if (in.finished && !replayed && !p->finished && !p->failed && l->state == LAN_RACE) { p->finished = 1; p->failed = 0; p->finish_tick = in.finish_tick; }
        if (in.failed && !p->finished && !p->failed && !p->quit && l->state == LAN_RACE) p->failed = in.failed;
        if (in.quit && (!replayed || (!p->finished && !p->failed))) p->quit = 1;
        if(replayed && l->state==LAN_RACE && !joining && p->loaded &&
           !p->finished && !p->failed && !p->quit && in.has_pose &&
           event.number==l->timing.ack[slot]+1 && event.tick<=in.pose.tick &&
           !l->timing.pending[slot].number)l->timing.pending[slot]=event;
        if(batch.count && l->state==LAN_RACE && p->loaded &&
           !p->finished && !p->failed && !p->quit && in.has_pose) {
            uint32_t ack=l->timing.ack[slot],last=batch.first+(batch.count-1);
            DriftBatch *pending=&l->timing.drift.pending[slot];
            if(ack<last && batch.first<=ack+1 && last<=in.pose.tick &&
               (!pending->count || last>pending->first+(pending->count-1)))*pending=batch;
        }
    }
}
static void outrun_event(Lan *l, const lan_outrun_event *e) {
    if(e->kind==LOR_CLOCK)return;
    if(l->outrun_count==LAN_OUTRUN_EVENTS){
        l->outrun_floor=l->outrun_events[0].revision;
        memmove(l->outrun_events,l->outrun_events+1,(LAN_OUTRUN_EVENTS-1)*sizeof *l->outrun_events);
        l->outrun_count--;
    }
    l->outrun_events[l->outrun_count++]=(LanOutrunEvent){e->state.revision,e->state.round,e->race_tick,(uint8_t)e->kind,(uint8_t)e->participant};
}
enum { OUTRUN_NONE, OUTRUN_LIVE, OUTRUN_RESULT };
static void put_outrun(Out *o,const Lan *l,int recipient) {
    unsigned char bytes[LOR_STATE_BYTES];
    int retained=l->state==LAN_LOBBY && (l->outrun_recipients&(1u<<recipient));
    put(o,retained?OUTRUN_RESULT:l->outrun_active?OUTRUN_LIVE:OUTRUN_NONE,1);
    if(!retained && !l->outrun_active)return;
    if(!lan_outrun_write(&l->outrun,bytes,sizeof bytes))return;
    for(unsigned k=0;k<sizeof bytes;k++)put(o,bytes[k],1);
    for(int k=0;k<4;k++)put(o,l->outrun_slot[k],1);
    /* A carried result has its old revision and no live notices. */
    if(retained){put(o,l->outrun_result_revision,4);return;}
    put(o,l->outrun_floor,4);put(o,l->outrun_count,1);
    for(unsigned k=0;k<l->outrun_count;k++){
        const LanOutrunEvent *e=&l->outrun_events[k];
        put(o,e->revision,4);put(o,e->round,4);put(o,e->tick,4);put(o,e->kind,1);put(o,e->participant,1);
    }
}
static void outrun_begin(Lan *l) {
    if(l->race.kind!=LAN_RACE_OUTRUN || l->outrun_active)return;
    unsigned n=0;memset(l->outrun_slot,0,sizeof l->outrun_slot);
    for(int k=0;k<LAN_PLAYERS;k++)if(l->player[k].present)l->outrun_slot[n++]=(uint8_t)k;
    if(!lan_outrun_init(&l->outrun,n,0,l->race.seed,l->race.minutes,l->race.target,l->outrun_imperial))return;
    l->outrun_active=1;l->outrun_count=0;l->outrun_seen=l->outrun_loaded=l->outrun_floor=0;
    l->race.event=l->outrun.district;
}
/* One loading attempt per revision, independent of room readiness and
 * of each player's last message. A new district gets a new budget. */
static void begin_loading(Lan *l) {
    memset(&l->timing,0,sizeof l->timing);
    l->standings=(LanStandings){0};l->result_peers=0;
    l->outrun_recipients=0;
    outrun_begin(l);
    l->race.revision++;
    l->state=LAN_LOADING; l->last_sent=-1; l->load_until=l->now+LOADING_TIMEOUT;
    for(int k=0;k<LAN_PLAYERS;k++){
        LanPlayer *p=&l->player[k];
        p->loaded=p->finished=p->failed=p->quit=p->has_pose=0;p->finish_tick=0;
    }
}
static void outrun_loading(Lan *l) {
    l->race.event=l->outrun.district; l->race.seed=l->outrun.seed;
    begin_loading(l);
}
const lan_outrun *lan_outrun_result(const Lan *l,uint32_t revision,int slot,int *participant) {
    if(!l || !participant || slot<0 || slot>=LAN_PLAYERS ||
       !(l->outrun_recipients&(1u<<slot)) || l->outrun_result_revision!=revision ||
       l->outrun.phase<LOR_MATCH_OVER)return NULL;
    for(unsigned i=0;i<l->outrun.count;i++)if(l->outrun_slot[i]==slot) {
        *participant=(int)i;
        return &l->outrun;
    }
    return NULL;
}
const lan_outrun *lan_outrun_state(const Lan *l) { return l && l->outrun_active?&l->outrun:NULL; }
int lan_outrun_slot(const Lan *l,unsigned id) { return l && l->outrun_active && id<l->outrun.count?l->outrun_slot[id]:-1; }
int lan_outrun_events(Lan *l,LanOutrunEvent out[LAN_OUTRUN_EVENTS],int *resync) {
    int n=0;if(resync)*resync=0;
    if(!l || !out || !l->outrun_active)return 0;
    /* Revisions also include clocks, so journal overflow uses a retained cursor
     * marker rather than requiring consecutive revision numbers. */
    if(l->outrun_seen<l->outrun_floor){if(resync)*resync=1;}
    for(unsigned k=0;k<l->outrun_count;k++)if(l->outrun_events[k].revision>l->outrun_seen)out[n++]=l->outrun_events[k];
    l->outrun_seen=l->outrun.revision;return n;
}
uint32_t lan_outrun_load(Lan *l) {
    if(!l || !l->outrun_active || l->state<LAN_LOADING || l->state>LAN_RACE ||
       l->outrun_loaded==l->outrun.round)return 0;
    l->outrun_loaded=l->outrun.round;return l->outrun.district;
}
int lan_outrun_done(const Lan *l) {
    return l && l->outrun_active && (l->outrun.phase>=LOR_MATCH_OVER || l->state==LAN_LOST || l->state==LAN_OFF);
}
int lan_outrun_units(Lan *l,int imperial) {
    if(!l || !l->host || l->state!=LAN_LOBBY || l->starting || (imperial!=0 && imperial!=1))return 0;
    l->outrun_imperial=imperial;return 1;
}
/* The rules retain full uint32 totals; the generic drift-score wire field has
 * a narrower bound. Outrun standings always come from the canonical state. */
static uint32_t outrun_score(const lan_outrun *s,unsigned id) {
    return s->points[id]>LAN_SCORE_MAX?LAN_SCORE_MAX:s->points[id];
}
int lan_outrun_tick(Lan *l,const lan_outrun_sample samples[LAN_PLAYERS]) {
    lan_outrun_sample in[4];lan_outrun_event events[LOR_MAX_EVENTS];
    if(!l || !samples || !l->host || !l->outrun_active || l->state!=LAN_RACE)return -1;
    for(unsigned k=0;k<l->outrun.count;k++){
        unsigned slot=l->outrun_slot[k];in[k]=samples[slot];
        in[k].present=in[k].present && l->player[slot].present;
        in[k].terminal=in[k].terminal || l->player[slot].quit || l->player[slot].failed;
    }
    int n=lan_outrun_step(&l->outrun,in,events);if(n<0)return n;
    for(int k=0;k<n;k++)outrun_event(l,&events[k]);
    if(l->outrun.phase==LOR_ROUND_OVER){
        lan_outrun_event e;
        if(lan_outrun_next_round(&l->outrun,&e)){outrun_event(l,&e);outrun_loading(l);}
    } else if(l->outrun.phase>=LOR_MATCH_OVER)l->state=LAN_RESULTS;
    for(unsigned k=0;k<l->outrun.count;k++)l->player[l->outrun_slot[k]].score=outrun_score(&l->outrun,k);
    return n;
}
typedef struct {
    LanLayout layout;
    LanStandings results;
    uint32_t ack;
    int final;
} TimingSnapshot;

/* The state and kind specify the timing payload. A room may repeat the
 * last result for its original participants if they missed RESULTS. */
static int get_timing(In *i,TimingSnapshot *t,unsigned state,const LanRace *race) {
    int replayed=lan_replay_mode(race->kind);
    if(replayed && state==LAN_LOADING) {
        LanLayout *layout=&t->layout;
        layout->count=(int)get(i,1);
        if(layout->count>LAN_LAYOUT_GATES)return 0;
        if(layout->count) {
            layout->circuit=(int)get(i,1);
            for(int k=0;k<layout->count;k++) {
                LanGate *g=&layout->gate[k];
                g->x=getf(i,1e5f);g->y=getf(i,1e5f);
                g->dx=getf(i,1+2*FLT_EPSILON);g->dy=getf(i,1+2*FLT_EPSILON);g->half=getf(i,1e5f);
            }
            if(!lan_layout_valid(layout))return 0;
        }
    }
    if(replayed && (state==LAN_RACE || state==LAN_RESULTS)) {
        t->ack=get(i,4);
        if(lan_timed_mode(race->kind) && t->ack>LAN_CROSSING_LIMIT)return 0;
    }
    if((replayed && state==LAN_RESULTS) || (state==LAN_LOBBY && i->at<i->n)) {
        t->final=1;
        t->results.revision=get(i,4);
        t->results.by_score=(int)get(i,1);
        if(state==LAN_RESULTS && (t->results.revision!=race->revision ||
           t->results.by_score!=(race->kind==N2_RACE_DRIFT)))return 0;
        for(int k=0;k<LAN_PLAYERS;k++) {
            t->results.row[k].status=(uint8_t)get(i,1);
            t->results.row[k].tick=get(i,4);
            if(t->results.by_score)t->results.row[k].score=get(i,4);
        }
        if(!lan_standings_valid(&t->results,1))return 0;
    }
    return !i->bad;
}

static void client_hears(Lan *l, In *i, double now) {
    uint32_t key = get(i, 4), state = get(i, 1), slot = get(i, 1), go_ms = get(i, 4); LanRace race; LanPlayer all[LAN_PLAYERS];
    get_race(i, &race);
    for (int k = 0; k < LAN_PLAYERS; k++) get_player(i, &all[k]);
    uint32_t roster=get(i,4),sequence=get(i,4),section=get(i,1),result_revision=0;
    int active=section==OUTRUN_LIVE,retained=section==OUTRUN_RESULT;
    lan_outrun outrun;uint8_t slots[4]={0};LanOutrunEvent events[LAN_OUTRUN_EVENTS];unsigned count=0;uint32_t floor=0;
    if(active || retained){
        if(i->n-i->at<LOR_STATE_BYTES || !lan_outrun_read(&outrun,i->p+i->at,LOR_STATE_BYTES))return;
        i->at+=LOR_STATE_BYTES;unsigned seen=0;
        for(int k=0;k<4;k++){
            slots[k]=(uint8_t)get(i,1);
            if((unsigned)k<outrun.count){if(slots[k]>=LAN_PLAYERS || (seen&(1u<<slots[k])))return;seen|=1u<<slots[k];}
        }
        if(slots[outrun.host]!=0)return;
        if(retained) {
            if(state!=LAN_LOBBY || outrun.phase<LOR_MATCH_OVER || slot>=LAN_PLAYERS ||
               !(seen&(1u<<slot)))return;
            result_revision=get(i,4);
        } else {
            if(race.kind!=LAN_RACE_OUTRUN || race.event!=outrun.district ||
               race.target!=outrun.target || race.minutes!=outrun.minutes)return;
            floor=get(i,4);if(floor>outrun.revision)return;
            count=get(i,1);if(count>LAN_OUTRUN_EVENTS)return;
            for(unsigned k=0;k<count;k++){
                LanOutrunEvent *e=&events[k];e->revision=get(i,4);e->round=get(i,4);e->tick=get(i,4);
                e->kind=(uint8_t)get(i,1);e->participant=(uint8_t)get(i,1);
                if(e->kind>LOR_HOST_LEFT || e->participant>=outrun.count || !e->round || e->round>outrun.round ||
                   e->tick>LOR_MAX_TICK || (e->round==outrun.round && e->tick>outrun.tick) ||
                   e->revision<=floor || e->revision>outrun.revision || (k && e->revision<=events[k-1].revision))return;
            }
        }
    } else if(section!=OUTRUN_NONE)return;
    TimingSnapshot timing={0};
    if(!get_timing(i,&timing,state,&race) || (retained && timing.final))return;
    if (i->bad || i->at != i->n || key != l->key[0] || state < LAN_LOBBY || state > LAN_RESULTS || slot < 1 || slot >= LAN_PLAYERS || !all[slot].present) return;
    if(go_ms>60000 && !(state==LAN_RACE && lan_replay_mode(race.kind)))return;
    if((race.kind==LAN_RACE_OUTRUN || l->race.kind==LAN_RACE_OUTRUN ||
        lan_replay_mode(race.kind) || lan_replay_mode(l->race.kind) || timing.final || retained) &&
       l->sequence_seen && (int32_t)(sequence-l->received_sequence)<=0)return;
    if(race.kind==LAN_RACE_OUTRUN && state>=LAN_LOADING && !active)return;
    if(active && l->outrun_active && outrun.revision<l->outrun.revision)return;
    if (l->state == LAN_JOINING) { l->player[slot] = l->player[1]; if (slot != 1) memset(&l->player[1], 0, sizeof l->player[1]); l->slot = (int)slot; }
    else if (l->slot != (int)slot) return;
    /* Refuse old settings, including a delayed snapshot from before the host's edit. */
    if(l->state!=LAN_JOINING && (int32_t)(roster-l->roster)<0)return;
    if (l->state != LAN_JOINING && (int32_t)(race.revision - l->race.revision) < 0) return;
    int changed = race.revision != l->race.revision;
    if (!changed && l->state >= LAN_LOADING && state < (unsigned)l->state) return;
    if(!changed && state==LAN_LOADING && l->timing.layout.count &&
       !lan_layout_matches(&l->timing.layout,&timing.layout))return;
    if(timing.final && (l->state==LAN_RACE || l->state==LAN_RESULTS) &&
       timing.results.revision==l->race.revision &&
       timing.results.by_score==(l->race.kind==N2_RACE_DRIFT) &&
       timing.results.row[slot].status!=LAN_ROW_EMPTY)
        l->standings=timing.results;
    if(changed || (state==LAN_LOBBY && l->state!=LAN_LOBBY)) {
        memset(&l->timing,0,sizeof l->timing);
        if(state==LAN_LOADING)l->standings=(LanStandings){0};
    }
    if(state==LAN_LOADING && timing.layout.count)l->timing.layout=timing.layout;
    if(!changed && lan_replay_mode(race.kind) && (state==LAN_RACE || state==LAN_RESULTS)) {
        LanPlayer *p=&l->player[slot];
        if(race.kind==N2_RACE_DRIFT) {
            if(timing.ack)lan_drift_ack(&l->timing.drift.local,timing.ack);
            p->score=all[slot].score;
        } else if(timing.ack)lan_progress_ack(&l->timing.local,timing.ack);
        if(all[slot].finished || all[slot].failed || all[slot].quit) {
            p->finished=all[slot].finished;p->finish_tick=all[slot].finish_tick;
            p->failed=all[slot].failed;p->quit=all[slot].quit;
        }
    }
    l->sequence_seen=1;l->received_sequence=sequence;
    if(retained && l->outrun_active && result_revision==l->race.revision &&
       l->outrun.count==outrun.count && outrun.revision>=l->outrun.revision &&
       !memcmp(slots,l->outrun_slot,outrun.count)) {
        l->outrun=outrun;l->outrun_result_revision=result_revision;
        l->outrun_recipients=1u<<slot;
    } else if(state==LAN_LOADING || active)l->outrun_recipients=0;
    if(active){
        if(!l->outrun_active)l->outrun_seen=l->outrun_loaded=0;
        l->outrun_floor=floor;
        if(!l->outrun_active || outrun.round!=l->outrun.round){
            LanPlayer *p=&l->player[slot];p->loaded=p->finished=p->failed=p->quit=p->has_pose=0;p->finish_tick=0;
        }
        l->outrun=outrun;memcpy(l->outrun_slot,slots,sizeof slots);
        memcpy(l->outrun_events,events,count*sizeof *events);l->outrun_count=count;
    }
    l->outrun_active=(int)active;
    l->heard[0] = now; l->race = race;
    int roster_changed=roster!=l->roster;l->roster=roster;
    if (changed && state == LAN_LOBBY) { l->player[slot].ready = 0; l->last_sent = -1; }
    if (state==LAN_LOBBY && l->state==LAN_LOADING) l->why=LAN_WHY_TIMEOUT;
    if (state==LAN_LOADING) l->why=LAN_WHY_NONE;
    if ((state == LAN_LOBBY && l->state != LAN_LOBBY) ||
        (changed && state == LAN_LOADING)) {                            /* a new round */
        LanPlayer *p = &l->player[slot]; p->ready = p->loaded = p->finished = p->failed = p->quit = p->has_pose = 0; p->score = p->finish_tick = 0;
    }
    int starting = state == LAN_LOBBY && go_ms > 0;
    if (starting && (!l->starting || now + go_ms / 1000.0 < l->room_at)) l->room_at = now + go_ms / 1000.0;
    l->starting = starting;
    if (state == LAN_COUNTDOWN) {                                       /* the quickest packet is the truest clock */
        double go = now + go_ms / 1000.0;
        if (l->state != LAN_COUNTDOWN || go < l->go_at) l->go_at = go;
    } else if(state==LAN_RACE && lan_replay_mode(race.kind) && l->state==LAN_LOADING) {
        /* The countdown may have been lost in its entirety. */
        l->go_at=now-go_ms/1000.0;
    }
    if(l->state==LAN_JOINING) {
#ifdef OPENUG2_LAN_TLS
        lan_session_admit(l->room.session,&l->peer[0]);
#endif
        memset(l->password,0,sizeof l->password);
    }
    l->state = (int)state;
    for (int k = 0; k < LAN_PLAYERS; k++) if (k != (int)slot) {
        LanPlayer *p = &l->player[k], old = *p;
        if(strcmp(p->car,all[k].car)) memset(&l->visual[k],0,sizeof l->visual[k]);
        *p = all[k];
        if(!roster_changed && !strcmp(p->car,old.car) && (int32_t)(old.visual_revision-p->visual_revision)>0)p->visual_revision=old.visual_revision;
        p->has_pose = old.has_pose && p->present; p->pose = old.pose; p->before = old.before; p->heard = old.heard;
        if (!changed && state >= LAN_RACE) {
            if (old.score > p->score) p->score = old.score;
            if (old.finished) { p->finished = 1; p->failed = 0; p->finish_tick = old.finish_tick; }
            else if (old.failed) { p->finished = 0; p->failed = old.failed; }
        }
        if (state == LAN_LOBBY || state == LAN_LOADING) p->has_pose = 0;
        else if (all[k].has_pose) hear_pose(p, &all[k].pose, now);
    }
    if(active)for(unsigned k=0;k<outrun.count;k++)l->player[slots[k]].score=outrun_score(&outrun,k);
    if(roster_changed)visual_roster(l);
}
/* Stop-and-wait on each connection. Admission to all recipient queues is atomic:
 * if any is full, the sender retries rather than losing part of a broadcast. */
static void chat_log(Lan *l, const LanChat *line) {
    int at=(l->chat_head+l->chat_count)%LAN_CHAT_HISTORY;
    if(l->chat_count==LAN_CHAT_HISTORY){at=l->chat_head;l->chat_head=(l->chat_head+1)%LAN_CHAT_HISTORY;}
    else l->chat_count++;
    l->chat_history[at]=*line;
}
int lan_chat_count(const Lan *l) { return l?l->chat_count:0; }
const LanChat *lan_chat_line(const Lan *l, int index) {
    return l && index>=0 && index<l->chat_count?&l->chat_history[(l->chat_head+index)%LAN_CHAT_HISTORY]:NULL;
}
int lan_chat_failed(Lan *l) { int failed=l && l->chat_failed;if(l)l->chat_failed=0;return failed; }
static int chat_recipient(const LanChat *line, int k) { return line->target<0 || k==line->sender || k==line->target; }
static int chat_enqueue(Lan *l, const LanChat *line) {
    for(int k=1;k<LAN_PLAYERS;k++)if(l->player[k].present && chat_recipient(line,k) && l->chat_queue[k].count==CHAT_QUEUE)return 0;
    for(int k=1;k<LAN_PLAYERS;k++)if(l->player[k].present && chat_recipient(line,k)){
        ChatQueue *q=&l->chat_queue[k];int at=(q->head+q->count++)%CHAT_QUEUE;
        q->line[at]=*line;q->line[at].sequence=++q->next;
    }
    if(chat_recipient(line,0))chat_log(l,line);
    return 1;
}
int lan_chat_send(Lan *l, int target, const char *text) {
    if(!l || l->state!=LAN_LOBBY || l->slot<0 || !l->player[l->slot].present || l->chat_waiting ||
        target < -1 || target>=LAN_PLAYERS || target==l->slot || (target>=0 && !l->player[target].present) ||
        !lan_text_valid(text,LAN_CHAT-1) || !text[0] || l->now-l->chat_local_at<.5)return 0;
    LanChat line={.sender=l->slot,.target=target};
    copy(line.name,l->player[l->slot].name,LAN_NAME);
    for(int k=0;line.name[k];k++)if((unsigned char)line.name[k]<32 || (unsigned char)line.name[k]>126)line.name[k]='?';
    copy(line.text,text,LAN_CHAT);
    if(l->host){if(!chat_enqueue(l,&line))return 0;}
    else {line.sequence=++l->chat_next;l->chat_pending=line;l->chat_roster=l->roster;l->chat_waiting=1;l->chat_sent=-1e9;}
    l->chat_local_at=l->now;return 1;
}
uint32_t lan_roster(const Lan *l) { return l?l->roster:0; }
int lan_chat_private(Lan *l, int target, uint32_t roster, const char *text) {
    return l && target>=0 && roster==l->roster && lan_chat_send(l,target,text);
}
static void chat_packet(Lan *l, int slot, Out *o, unsigned char *b) {
    begin(o,b,MSG_CHAT,l->id);put(o,l->host?l->key[slot]:l->key[0],4);
    const LanChat *line=l->host?&l->chat_queue[slot].line[l->chat_queue[slot].head]:&l->chat_pending;
    put(o,line->sequence,4);put(o,(uint32_t)(line->target+1),1);
    if(l->host){put(o,(uint32_t)line->sender,1);puts_(o,line->name,LAN_NAME);}
    else put(o,l->chat_roster,4);
    puts_(o,line->text,LAN_CHAT);
}
static void chat_ack(Lan *l, int slot, uint32_t sequence, int accepted) {
    unsigned char b[PACKET];Out o;begin(&o,b,MSG_CHAT_ACK,l->id);
    put(&o,l->host?l->key[slot]:l->key[0],4);put(&o,sequence,4);put(&o,(uint32_t)accepted,1);
    send_to(l,&o,l->peer[slot].addr,l->peer[slot].port);
}
static void chat_hear(Lan *l, In *i, int type, int slot, double now) {
    uint32_t key=get(i,4),sequence=get(i,4);
    if(i->bad || key!=(l->host?l->key[slot]:l->key[0]))return;
    if(type==MSG_CHAT_ACK){
        unsigned accepted=get(i,1);if(i->bad || i->at!=i->n || accepted>1)return;
        if(l->host){ChatQueue *q=&l->chat_queue[slot];if(q->count && sequence==q->line[q->head].sequence){q->head=(q->head+1)%CHAT_QUEUE;q->count--;}}
        else if(l->chat_waiting && sequence==l->chat_pending.sequence){l->chat_waiting=0;if(!accepted)l->chat_failed=1;}
        return;
    }
    LanChat line={.sequence=sequence,.sender=slot};line.target=(int)get(i,1)-1;
    uint32_t roster=0;
    if(l->host){roster=get(i,4);copy(line.name,l->player[slot].name,LAN_NAME);
        for(int k=0;line.name[k];k++)if((unsigned char)line.name[k]<32 || (unsigned char)line.name[k]>126)line.name[k]='?';
    }
    else {line.sender=(int)get(i,1);get_text(i,line.name,LAN_NAME);}
    get_text(i,line.text,LAN_CHAT);
    if(i->bad || i->at!=i->n || !line.text[0] || !line.name[0] || line.target < -1 || line.target>=LAN_PLAYERS ||
        line.sender<0 || line.sender>=LAN_PLAYERS || line.sender==line.target || (!l->host && !chat_recipient(&line,l->slot)))return;
    uint32_t seen=l->host?l->chat_received[slot]:l->chat_seen;
    if(sequence==seen){chat_ack(l,slot,sequence,l->host?l->chat_accepted[slot]:1);return;}
    if(sequence!=seen+1 || l->state!=LAN_LOBBY)return;
    if(l->host){
        int accepted=line.target<0 || (roster==l->roster && l->player[line.target].present);
        if(accepted && (now-l->chat_at[slot]<.5 || !chat_enqueue(l,&line)))return;
        l->chat_received[slot]=sequence;l->chat_accepted[slot]=accepted;l->chat_at[slot]=now;chat_ack(l,slot,sequence,accepted);
    } else {chat_log(l,&line);l->chat_seen=sequence;chat_ack(l,0,sequence,1);}
}
static void chat_update(Lan *l, double now) {
    unsigned char b[PACKET];Out o;
    if(l->host){
        for(int k=1;k<LAN_PLAYERS;k++)if(l->player[k].present && l->chat_queue[k].count){chat_packet(l,k,&o,b);send_to(l,&o,l->peer[k].addr,l->peer[k].port);}
    } else if(l->chat_waiting && now-l->chat_sent>=.2){chat_packet(l,0,&o,b);send_to(l,&o,l->peer[0].addr,l->peer[0].port);l->chat_sent=now;}
}
/* Bounded fragments. Each is acknowledged independently and retried every
 * 200 ms. The host relays verified complete documents to each current member. */
static void visual_words(const LanVisual *v, uint32_t w[LAN_VISUAL_WORDS]) {
    int n=0;
    w[n++]=v->car;w[n++]=v->kit;w[n++]=v->hood;w[n++]=v->spoiler;w[n++]=v->body_rgb;
    for(int k=0;k<11;k++)w[n++]=v->parts[k];
    w[n++]=v->widebody;w[n++]=v->carbon;w[n++]=v->rim;w[n++]=v->rim_style;
    for(int k=0;k<4;k++)w[n++]=v->paint[k];
    for(int k=0;k<4;k++)for(int c=0;c<4;c++)w[n++]=v->vinyl[k][c];
    for(int k=0;k<7;k++)w[n++]=v->decal_model[k];
    for(int k=0;k<56;k++)w[n++]=v->decal_texture[k];
    for(int k=0;k<56;k++)w[n++]=v->decal_colour[k];
}
static void visual_decode(const unsigned char *b, LanVisual *v) {
    In i={b,LAN_VISUAL_BYTES,0,0};
    v->car=get(&i,4);v->kit=get(&i,4);v->hood=get(&i,4);v->spoiler=get(&i,4);v->body_rgb=get(&i,4);
    for(int k=0;k<11;k++)v->parts[k]=get(&i,4);
    v->widebody=get(&i,4);v->carbon=get(&i,4);v->rim=get(&i,4);v->rim_style=get(&i,4);
    for(int k=0;k<4;k++)v->paint[k]=get(&i,4);
    for(int k=0;k<4;k++)for(int c=0;c<4;c++)v->vinyl[k][c]=get(&i,4);
    for(int k=0;k<7;k++)v->decal_model[k]=get(&i,4);
    for(int k=0;k<56;k++)v->decal_texture[k]=get(&i,4);
    for(int k=0;k<56;k++)v->decal_colour[k]=get(&i,4);
}
int lan_visual_valid(const LanVisual *v) {
    if(!v || !v->car || v->kit>99 || v->hood>999 || v->spoiler>999 || v->body_rgb>0x1ffffffu ||
       v->widebody>100 || v->carbon>= (1u<<13) || v->rim_style>999 || (!v->rim && v->rim_style))return 0;
    for(int k=0;k<11;k++)if(v->parts[k]>5999)return 0;
    for(int k=0;k<56;k++)if(v->decal_colour[k]>0x1ffffffu)return 0;
    return 1;
}
static uint32_t visual_checksum(const unsigned char *b) {
    uint32_t sum=2166136261u;
    for(int k=0;k<LAN_VISUAL_BYTES;k++)sum=(sum^b[k])*16777619u;
    return sum;
}
int lan_set_visual(Lan *l, const LanVisual *v) {
    if(!l || l->state!=LAN_LOBBY || l->slot<0 || !lan_visual_valid(v))return 0;
    unsigned char b[LAN_VISUAL_BYTES];Out o={b,0,sizeof b};uint32_t words[LAN_VISUAL_WORDS];
    visual_words(v,words);for(int k=0;k<LAN_VISUAL_WORDS;k++)put(&o,words[k],4);
    VisualTransfer *t=&l->visual[l->slot];
    if(t->mask==VISUAL_ALL && !memcmp(t->bytes,b,sizeof b))return 1;
    if(!++t->revision)++t->revision;
    l->player[l->slot].visual_revision=t->revision;
    memcpy(t->bytes,b,sizeof b);t->checksum=visual_checksum(b);t->mask=VISUAL_ALL;
    for(int k=0;k<LAN_PLAYERS;k++)l->visual_ack[k][l->slot]=0;
    return 1;
}
int lan_visual(const Lan *l, int slot, LanVisual *out) {
    if(!l || !out || slot<0 || slot>=LAN_PLAYERS || !l->player[slot].present || l->visual[slot].mask!=VISUAL_ALL || l->visual[slot].revision!=l->player[slot].visual_revision)return 0;
    visual_decode(l->visual[slot].bytes,out);return lan_visual_valid(out);
}
static size_t visual_packet(Lan *l, int peer, int owner, int chunk, int ack, unsigned char *b) {
    VisualTransfer *t=&l->visual[owner];Out o;begin(&o,b,ack?MSG_VISUAL_ACK:MSG_VISUAL,l->id);
    put(&o,l->host?l->key[peer]:l->key[0],4);put(&o,l->roster,4);put(&o,(uint32_t)owner,1);
    put(&o,t->revision,4);put(&o,t->checksum,4);put(&o,LAN_VISUAL_BYTES,2);put(&o,(uint32_t)chunk,1);
    if(!ack)for(int k=chunk*LAN_VISUAL_CHUNK;k<(chunk+1)*LAN_VISUAL_CHUNK && k<LAN_VISUAL_BYTES;k++)put(&o,t->bytes[k],1);
    return o.n;
}
static void visual_hear(Lan *l, In *i, int type, int peer) {
    uint32_t key=get(i,4),roster=get(i,4),owner=get(i,1),rev=get(i,4),sum=get(i,4),bytes=get(i,2),chunk=get(i,1);
    if(i->bad || key!=(l->host?l->key[peer]:l->key[0]) || roster!=l->roster || owner>=LAN_PLAYERS ||
       !l->player[owner].present || !rev || bytes!=LAN_VISUAL_BYTES || chunk>=LAN_VISUAL_CHUNKS)return;
    VisualTransfer *t=&l->visual[owner];
    if(type==MSG_VISUAL_ACK){
        if(i->at==i->n && rev==t->revision && sum==t->checksum)l->visual_ack[peer][owner]|=1u<<chunk;
        return;
    }
    if(l->state!=LAN_LOBBY || (l->host?owner!=(unsigned)peer:owner==(unsigned)l->slot))return;
    size_t start=chunk*LAN_VISUAL_CHUNK,n=LAN_VISUAL_BYTES-start;
    if(n>LAN_VISUAL_CHUNK)n=LAN_VISUAL_CHUNK;
    if(i->n-i->at!=n || (int32_t)(rev-t->revision)<0)return;
    if(rev!=t->revision){memset(t,0,sizeof *t);t->revision=rev;t->checksum=sum;
        for(int k=0;k<LAN_PLAYERS;k++)l->visual_ack[k][owner]=0;}
    if(t->checksum!=sum) {
        if(chunk || t->mask==VISUAL_ALL)return;
        t->mask=0;t->checksum=sum;
    }
    if(l->host && (int32_t)(rev-l->player[owner].visual_revision)>=0)l->player[owner].visual_revision=rev;
    if((t->mask & (1u<<chunk)) && memcmp(t->bytes+start,i->p+i->at,n))return;
    memcpy(t->bytes+start,i->p+i->at,n);t->mask|=1u<<chunk;
    if(t->mask==VISUAL_ALL){
        LanVisual v;visual_decode(t->bytes,&v);
        if(visual_checksum(t->bytes)!=sum || !lan_visual_valid(&v)){t->mask=0;return;}
    }
    if(t->mask!=VISUAL_ALL)return; /* A damaged document must not strand earlier ACKs. */
    unsigned char b[PACKET];size_t len=visual_packet(l,peer,(int)owner,(int)chunk,1,b);Out o={b,len,PACKET};
    send_to(l,&o,l->peer[peer].addr,l->peer[peer].port);
}
static void visual_update(Lan *l, double now) {
    if(l->state!=LAN_LOBBY || now-l->visual_sent<.2)return;
    l->visual_sent=now;
    for(int peer=l->host?1:0;peer<(l->host?LAN_PLAYERS:1);peer++){
        if(l->host && !l->player[peer].present)continue;
        for(int owner=0;owner<LAN_PLAYERS;owner++){
            if(l->host?owner==peer:owner!=l->slot)continue;
            if(!l->player[owner].present || l->visual[owner].mask!=VISUAL_ALL || l->visual[owner].revision!=l->player[owner].visual_revision)continue;
            for(int chunk=0;chunk<LAN_VISUAL_CHUNKS;chunk++)if(!(l->visual_ack[peer][owner] & (1u<<chunk))){
                unsigned char b[PACKET];size_t n=visual_packet(l,peer,owner,chunk,0,b);Out o={b,n,PACKET};
                send_to(l,&o,l->peer[peer].addr,l->peer[peer].port);
            }
        }
    }
}
static void offer(Lan *l,int type,uint32_t query,const unsigned char addr[4],uint16_t port) {
    unsigned char b[PACKET];Out o;
    int count=players(l);
    int open=l->state==LAN_LOBBY && !l->starting && count<lan_capacity(l->race.event,l->race.kind);
    begin(&o,b,type,l->id);puts_(&o,l->player[0].name,LAN_NAME);put(&o,(uint32_t)count,1);
    put(&o,open | (l->password[0]?2:0) | 4,1);
    put_race(&o,&l->race);put(&o,query,4);
    send_to(l,&o,addr,port);
}

static int read_offer(In *i,LanGame *g,uint32_t *query) {
    gets_(i,g->name,LAN_NAME);g->players=(int)get(i,1);
    unsigned flags=get(i,1);
    g->open=!!(flags&1);g->locked=!!(flags&2);g->collision=!!(flags&4);
    g->restrictions=!!(flags&8);g->breaker=!!(flags&16);
    get_race(i,&g->race);*query=get(i,4);
    return !i->bad && i->at==i->n && !(flags&~31u) && g->name[0] &&
           g->players>=1 && g->players<=LAN_PLAYERS;
}

static void discovery_reply(Lan *l,LanGame *g,uint32_t query,double now) {
    int elapsed=-1;
    double issued=now;
    for(int k=0;k<LAN_QUERY_HISTORY;k++) {
        const LanQuery *q=&l->room.query[k];
        double age=now-q->at;
        if(query && query==q->id && age>=0 && age<=TIMEOUT) {
            elapsed=(int)fmin(999.0,age*1000);
            issued=q->at;
            break;
        }
    }
#ifdef LAN_TEST
    if(l->sock<0 && !l->emit)elapsed=0;
#endif
    if(elapsed<0 || (l->ask_port && g->port!=l->ask_port))return;
    g->ms=elapsed;g->heard=now;
    int k=0;
    while(k<l->games && !lan_same_room(&l->game[k],g))k++;
    if(k==LAN_FOUND)return;
    if(k<l->games && issued<l->room.listed[k])return;
    if(k==l->games)l->games++;
    l->room.listed[k]=issued;
    l->game[k]=*g;
}

static void decode(Lan *l,const unsigned char *data,size_t len,const unsigned char addr[4],uint16_t port,double now) {
    In i = { data, len, 0, 0 };
    if (!l || len>LAN_SESSION_BODY || l->state==LAN_OFF || get(&i,4)!=MAGIC || i.bad)return;
    uint32_t version=get(&i,1),type=get(&i,1),id=get(&i,4);
    if(i.bad)return;
    if(l->host) {
        if(type==MSG_ASK) {
            if(version==VERSION && !id && len==LAN_DISCOVERY_BYTES)offer(l,MSG_GAME,get(&i,4),addr,port);
            return;
        }
        if(type==MSG_CHECK) {
            if(version==VERSION && id==l->id && len==14)offer(l,MSG_OFFER,get(&i,4),addr,port);
            return;
        }
        if (id != l->id) return;
        if (version != VERSION) { if (type == MSG_ME || type == MSG_JOIN) answer_no(l, LAN_WHY_VERSION, id, get(&i, 4), addr, port); return; }
        if(type==MSG_CHAT || type==MSG_CHAT_ACK || type==MSG_VISUAL || type==MSG_VISUAL_ACK){
            for(int k=1;k<LAN_PLAYERS;k++)if(l->player[k].present && l->peer[k].port==port && !memcmp(l->peer[k].addr,addr,4)){
                if(type==MSG_VISUAL || type==MSG_VISUAL_ACK)visual_hear(l,&i,(int)type,k);
                else chat_hear(l,&i,(int)type,k,now);
                break;
            }
        }
        else if (type == MSG_ME || type == MSG_JOIN) host_hears(l, &i, type == MSG_JOIN, addr, port, now);
        else if (type == MSG_BYE) {
            uint32_t key = get(&i, 4);
            for (int k = 1; k < LAN_PLAYERS; k++) if (l->player[k].present && !i.bad && i.at == i.n && l->key[k] == key && l->peer[k].port == port && !memcmp(l->peer[k].addr, addr, 4)) {
                if(l->state==LAN_RACE && lan_replay_mode(l->race.kind)) {
                    /* Retire before any later datagram from this seat. */
                    remove_guest(l,k);
                } else {
                    l->heard[k] = -1e9;
                    if(l->state==LAN_LOADING || l->state==LAN_COUNTDOWN)l->player[k].quit=1;
                }
            }
        }
        return;
    }
    if(type==MSG_GAME || type==MSG_OFFER) {
        LanGame g={.id=id,.port=port};
        uint32_t query;
        memcpy(g.addr,addr,4);
        if(!id || version!=VERSION || !read_offer(&i,&g,&query))return;
        if(type==MSG_GAME && l->state==LAN_SEARCHING)discovery_reply(l,&g,query,now);
        if(type==MSG_OFFER && l->state==LAN_JOINING && l->room.checking && query==l->key[0]) {
            if(!lan_same_event(&l->room.wanted,&g)){stop(l,LAN_LOST,LAN_WHY_ROOM);return;}
            if(!g.open){stop(l,LAN_LOST,g.players>=lan_capacity(g.race.event,g.race.kind) ?
                               LAN_WHY_FULL : LAN_WHY_RACING);return;}
            l->room.step=g.locked ? LAN_NEED_PASSWORD : LAN_ENTERING;
            l->room.checking=0;l->last_sent=-1;l->heard[0]=now;
        }
        return;
    }
    if(l->state==LAN_JOINING && l->room.step!=LAN_ENTERING)return;
    if (l->state < LAN_JOINING || l->state > LAN_RESULTS || id != l->id || memcmp(addr, l->peer[0].addr, 4) || port != l->peer[0].port) return;
    if((type==MSG_VISUAL || type==MSG_VISUAL_ACK) && version==VERSION && l->state>=LAN_LOBBY){visual_hear(l,&i,(int)type,0);return;}
    if((type==MSG_CHAT || type==MSG_CHAT_ACK) && version==VERSION && l->state>=LAN_LOBBY){chat_hear(l,&i,(int)type,0,now);return;}
    if (type == MSG_KICK && version == VERSION) {
        uint32_t key = get(&i, 4);
        if (!i.bad && i.at == i.n && key == l->key[0]) stop(l, LAN_LOST, LAN_WHY_KICKED);
    } else if (type == MSG_ALL && version == VERSION) client_hears(l, &i, now);
    else if (type == MSG_NO || type == MSG_BYE) {
        uint32_t key = get(&i, 4), why = type == MSG_NO ? get(&i, 1) : LAN_WHY_HOST_LEFT;
        if (!i.bad && i.at == i.n && key == l->key[0] && why <= LAN_WHY_ROOM && (version == VERSION || (type == MSG_NO && why == LAN_WHY_VERSION)) && (type == MSG_BYE || l->state == LAN_JOINING)) stop(l, LAN_LOST, (int)why);
    }
}
static void put_timing(Out *o,const Lan *l,int recipient) {
    int replayed=lan_replay_mode(l->race.kind);
    if(replayed && l->state==LAN_LOADING) {
        const LanLayout *layout=&l->timing.layout;
        put(o,(uint32_t)layout->count,1);
        if(layout->count)put(o,(uint32_t)layout->circuit,1);
        for(int k=0;k<layout->count;k++) {
            const LanGate *g=&layout->gate[k];
            putf(o,g->x);putf(o,g->y);putf(o,g->dx);putf(o,g->dy);putf(o,g->half);
        }
    }
    if(replayed && (l->state==LAN_RACE || l->state==LAN_RESULTS))put(o,l->timing.ack[recipient],4);
    if((replayed && l->state==LAN_RESULTS) ||
       (l->state==LAN_LOBBY && (l->result_peers&(1u<<recipient)))) {
        put(o,l->standings.revision,4);
        put(o,(uint32_t)l->standings.by_score,1);
        for(int k=0;k<LAN_PLAYERS;k++) {
            put(o,l->standings.row[k].status,1);
            put(o,l->standings.row[k].tick,4);
            if(l->standings.by_score)put(o,l->standings.row[k].score,4);
        }
    }
}
static void player_packet(Lan *l,Out *o,unsigned char *b) {
    int joining=l->state==LAN_JOINING;
    begin(o,b,joining?MSG_JOIN:MSG_ME,l->id);
    put(o,l->key[0],4);put(o,l->race.revision,4);put_player(o,own(l));
    if(joining)puts_(o,l->password,LAN_PASSWORD);
    else if(l->state==LAN_RACE && l->race.kind==N2_RACE_DRIFT) {
        const LanPlayer *p=own(l);
        if(!p->failed && !p->quit && !p->finished)put_drift(o,&l->timing);
    } else if(l->state==LAN_RACE && lan_timed_mode(l->race.kind)) {
        const LanCrossing *event=lan_progress_next(&l->timing.local);
        const LanPlayer *p=own(l);
        if(!event || p->failed || p->quit || p->finished)return;
        put(o,event->number,4);put(o,event->tick,4);
        for(int k=0;k<2;k++)putf(o,event->from[k]);
        for(int k=0;k<2;k++)putf(o,event->to[k]);
    }
}
static void field_packet(Lan *l,int slot,uint32_t go_ms,Out *o,unsigned char *b) {
    if(l->state==LAN_COUNTDOWN && lan_replay_mode(l->race.kind))
        go_ms=(uint32_t)fmax(0,(l->go_at-l->now)*1000.0);
    if(l->state==LAN_RACE && lan_replay_mode(l->race.kind))
        go_ms=(uint32_t)fmin(UINT32_MAX,lan_race_time(l,l->now)*1000.0);
    begin(o,b,MSG_ALL,l->id);put(o,l->key[slot],4);
    put(o,(uint32_t)l->state,1);put(o,(uint32_t)slot,1);put(o,go_ms,4);
    put_race(o,&l->race);
    for(int j=0;j<LAN_PLAYERS;j++)put_player(o,&l->player[j]);
    put(o,l->roster,4);put(o,++l->sent_sequence,4);put_outrun(o,l,slot);
    put_timing(o,l,slot);
}
static void send_state(Lan *l, double now) {
    unsigned char b[PACKET]; Out o;
    if (!l->host) {
        player_packet(l,&o,b);
        send_to(l, &o, l->peer[0].addr, l->peer[0].port);
        return;
    }
    double go=l->starting?(l->room_at-now)*1000:l->state==LAN_COUNTDOWN?(l->go_at-now)*1000:0;
    for (int k = 1; k < LAN_PLAYERS; k++) if (l->player[k].present) {
        field_packet(l,k,(uint32_t)(go>0?go:0),&o,b);
        send_to(l, &o, l->peer[k].addr, l->peer[k].port);
    }
}
/* Requests and replies are the same size. A query ID measures one send
 * frame, even when a search spans many frames. Authentication is in DTLS. */
static int begin_ask(Lan *l,Out *o,unsigned char *b,double now) {
    LanRoom *r=&l->room;
    LanQuery *q=&r->query[r->last_query];
    if(!q->id || q->at!=now) {
#ifdef OPENUG2_LAN_TLS
        uint32_t id;
        int used;
        do {
            if(!lan_session_random(&id))return 0;
            used=0;
            for(int k=0;k<LAN_QUERY_HISTORY;k++)if(r->query[k].id==id)used=1;
        } while(used);
        r->last_query=(r->last_query+1)%LAN_QUERY_HISTORY;
        q=&r->query[r->last_query];
        *q=(LanQuery){.id=id,.at=now};
#else
        return 0;
#endif
    }
    begin(o,b,MSG_ASK,0);put(o,q->id,4);
    while(o->n<LAN_DISCOVERY_BYTES)put(o,0,1);
    return 1;
}

static void wire_receive(Lan *l,const unsigned char *data,size_t n,const Peer *peer,double now) {
    if(n>LAN_SESSION_WIRE || !n || !peer->port || !home_address(peer->addr))return;
    if(n>=6 && !memcmp(data,"OUG2",4)) {
        if(n==LAN_DISCOVERY_BYTES && data[4]==VERSION &&
           ((l->host && data[5]==MSG_ASK) || (l->state==LAN_SEARCHING && data[5]==MSG_GAME)))
            decode(l,data,n,peer->addr,peer->port,now);
        return;
    }
#ifdef OPENUG2_LAN_TLS
    if(!l->room.session)return;
    unsigned char body[LAN_SESSION_BODY];
    size_t size=lan_session_receive(l->room.session,peer,data,n,now,body);
    if(size>=10 && body[5]!=MSG_ASK && body[5]!=MSG_GAME)
        decode(l,body,size,peer->addr,peer->port,now);
#endif
}

#ifdef OPENUG2_LAN_TLS
static void joining_update(Lan *l,double now) {
    int state=lan_session_state(l->room.session,&l->peer[0]);
    if(state==LAN_SESSION_CLOSED){stop(l,LAN_LOST,LAN_WHY_ROOM);return;}
    if(state==LAN_SESSION_COMPARE && l->room.step==LAN_WAIT) {
        l->room.step=LAN_COMPARE;
        if(lan_confirmed_before(&l->confirmed,&l->room.wanted) &&
           !lan_confirm_pin(l,l->confirmed.pin)){stop(l,LAN_LOST,LAN_WHY_ROOM);return;}
    }
    if(!l->room.checking)return;
    if(now-l->room.check_at>TIMEOUT){stop(l,LAN_LOST,LAN_WHY_TIMEOUT);return;}
    if(l->last_sent<0 || now-l->last_sent>=.1) {
        unsigned char b[PACKET];Out o;
        begin(&o,b,MSG_CHECK,l->id);put(&o,l->key[0],4);
        send_to(l,&o,l->peer[0].addr,l->peer[0].port);
        l->last_sent=now;
    }
}
#endif

static void return_to_room(Lan *l, int why) {
    memset(&l->timing,0,sizeof l->timing);
    if(l->state!=LAN_RESULTS || !lan_standings_valid(&l->standings,1)) {
        l->standings=(LanStandings){0};l->result_peers=0;
    }
    for (int k=0;k<LAN_PLAYERS;k++) {
        LanPlayer *p=&l->player[k];
        p->ready=p->loaded=p->finished=p->failed=p->quit=p->has_pose=0;
        p->finish_tick=p->score=0;
    }
    l->outrun_recipients=0;
    if(l->state==LAN_RESULTS && l->outrun_active && l->outrun.phase>=LOR_MATCH_OVER) {
        l->outrun_result_revision=l->race.revision;
        for(unsigned i=0;i<l->outrun.count;i++) {
            int slot=l->outrun_slot[i];
            if(l->player[slot].present)l->outrun_recipients|=1u<<slot;
        }
    }
    l->outrun_active=0; l->outrun_count=0;
    l->outrun_seen=l->outrun_loaded=l->outrun_floor=0;
    l->load_until=0; l->starting=0; l->go_at=0;
    l->race.revision++; l->last_sent=-1;
    l->state=LAN_LOBBY; l->why=why;
}

/* A departure between finishing the load and GO also changes the
 * Outrun roster. Do this before advancing the race clock. */
static int prestart_roster(Lan *l, int host_ready) {
    int why=players(l)<2 ? LAN_WHY_TOO_FEW : !host_ready ? LAN_WHY_TIMEOUT : LAN_WHY_NONE;
    if (l->outrun_active && (!why || l->outrun.round>1)) {
        unsigned present=0;
        for (unsigned i=0;i<l->outrun.count;i++) {
            unsigned k=l->outrun_slot[i];
            if (l->player[k].present && l->player[k].loaded) present|=1u<<i;
        }
        lan_outrun_event events[LOR_MAX_EVENTS];
        int n=lan_outrun_prestart(&l->outrun,present,events);
        if (n<0) { return_to_room(l,LAN_WHY_TIMEOUT); return 0; }
        for (int k=0;k<n;k++) outrun_event(l,&events[k]);
        /* Keep prior district points. Never score an unstarted district. */
        if (l->outrun.phase==LOR_ABORTED) { l->state=LAN_RESULTS; return 0; }
    }
    if (why) { return_to_room(l,why); return 0; }
    return 1;
}

/* Roster order determines the grid. Leave departed slots in place until
 * everyone still racing has built that grid, then remove the empty cars.
 * The host drains queued messages before testing the monotonic deadline. */
static void loading_update(Lan *l) {
    int waiting=!l->player[0].loaded, guests=0;
    for (int k=1;k<LAN_PLAYERS;k++) {
        LanPlayer *p=&l->player[k];
        if (!p->present) continue;
        if (l->now-l->heard[k]>LOADING_TIMEOUT) p->quit=1;
        if (p->quit) continue;
        guests++; waiting|=!p->loaded;
    }
    if (guests && waiting && l->now<l->load_until) return;
    int host_ready=l->player[0].loaded;
    for (int k=1;k<LAN_PLAYERS;k++) {
        LanPlayer *p=&l->player[k];
        if (!p->present) continue;
        if (!p->quit && (!host_ready || (p->loaded && l->now-l->heard[k]<=TIMEOUT))) continue;
        /* Missing the deadline removes the car without a room ban. */
        if (!p->quit) answer_kick(l,l->key[k],l->peer[k].addr,l->peer[k].port);
        remove_guest(l,k);
    }
    l->load_until=0; l->last_sent=-1;
    if (!prestart_roster(l,host_ready)) return;
    l->state=LAN_COUNTDOWN; l->go_at=l->now+COUNTDOWN;
}
/* Deliver earlier banked points before announcing a voluntary exit or
 * failure. Repeated local calls cannot extend the wait. A lost connection
 * leaves the host with the last score it actually replayed. */
static void drift_end(Lan *l,int status) {
    DriftReports *d=&l->timing.drift;
    LanPlayer *p=own(l);
    if(!p || p->finished || p->failed || p->quit) { d->ending=0;return; }
    if(!d->ending) {
        if(!status)return;
        d->ending=status;d->end_at=l->now+TIMEOUT;
    }
    if(d->local.ack<d->local.count && l->now<d->end_at)return;
    if(d->ending==LAN_ROW_QUIT)p->quit=1;
    else p->failed=d->ending==LAN_ROW_ENGINE?LAN_FAIL_ENGINE:LAN_FAIL_CRASH;
    d->ending=0;
    l->last_sent=-1;
}
void lan_update(Lan *l, double now) {
    if (!l) return;
    double gap = now - l->now;                                      /* while this game itself stood still it heard nobody: not their silence */
    if (l->now > 0 && gap > 1) {
        for (int k = 0; k < LAN_PLAYERS; k++) l->heard[k] += gap;
        for (int k = 0; k < l->games; k++) l->game[k].heard += gap;
    }
    l->now = now;
#ifndef LAN_TEST
    if (l->sock < 0) return;
#endif
    for (int k = 0; k < 256 && l->sock >= 0; k++) {                 /* bounded: a flood must not stop the game */
        unsigned char b[PACKET + 1], addr[4]; struct sockaddr_in a; socklen_t n = sizeof a;
        long got = (long)recvfrom(l->sock, (char *)b, sizeof b, 0, (struct sockaddr *)&a, &n);
        if (got < 0) break;
        if (got > PACKET || a.sin_family != AF_INET) continue;
        memcpy(addr, &a.sin_addr, 4); if (!home_address(addr)) continue;
        Peer peer=lan_endpoint(addr,ntohs(a.sin_port));
        wire_receive(l,b,(size_t)got,&peer,now);
    }
#ifdef OPENUG2_LAN_TLS
    lan_session_tick(l->room.session,now);
    if(l->state==LAN_JOINING && l->room.session && l->room.step!=LAN_ENTERING) {
        joining_update(l,now);
        return;
    }
#endif
    if (l->state == LAN_SEARCHING) {
        if (now - l->last_ask >= 1) {
            static const unsigned char everyone[4] = {255, 255, 255, 255}, here[4] = {127, 0, 0, 1};
            unsigned char b[PACKET]; Out o;
            if(!begin_ask(l,&o,b,now))return;
            send_to(l, &o, everyone, l->ask_port); send_to(l, &o, here, l->ask_port);
            if (l->ask[0]) send_to(l, &o, l->ask, l->ask_port);
            l->last_ask = now;
        }
        if (now - l->last_near >= 3) {                              /* a few per frame, so that no buffer overflows */
            for (int k = 0; k < 32 && l->near_at < l->nears * 254; k++, l->near_at++) {
                unsigned char b[PACKET], a[4]; Out o;
                memcpy(a, l->near[l->near_at / 254], 4); a[3] = (unsigned char)(l->near_at % 254 + 1);
                if(!begin_ask(l,&o,b,now))return;
                send_to(l, &o, a, l->ask_port);
            }
            if (l->near_at >= l->nears * 254) { l->near_at = 0; l->last_near = now; }
        }
        for(int k=0;k<l->games;) {
            if(now-l->game[k].heard<=TIMEOUT){k++;continue;}
            l->game[k]=l->game[--l->games];
            l->room.listed[k]=l->room.listed[l->games];
        }
        return;
    }
    if (l->state < LAN_JOINING || l->state > LAN_RESULTS) return;
    if(l->state==LAN_RACE && l->race.kind==N2_RACE_DRIFT && l->timing.drift.ending)
        drift_end(l,0);
    if (l->host) {
        int all_done = 1, departed = 0;
        if(l->state==LAN_RACE && lan_replay_mode(l->race.kind))timed_update(l,now);
        for (int k = 0; k < LAN_PLAYERS; k++) {
            LanPlayer *p = &l->player[k];
            if (!p->present) continue;
            if (k && l->state != LAN_LOADING &&
                (now-l->heard[k] > TIMEOUT || (l->state==LAN_COUNTDOWN && p->quit))) {
                remove_guest(l,k); departed=1; continue;
            }
            all_done &= p->finished || p->failed || p->quit;
        }
        if (l->state == LAN_LOBBY && l->starting) {
            int ready = 1;
            for (int k = 1; k < LAN_PLAYERS; k++) if (l->player[k].present && !l->player[k].ready) ready = 0;
            /* 0x58a89a: remove unready players, then check the minimum again. */
            if (now >= l->room_at) for (int k = 1; k < LAN_PLAYERS; k++)
                if (l->player[k].present && !l->player[k].ready) lan_kick(l, k, l->key[k]);
            if (ready || now >= l->room_at || players(l) < 2) {
                l->starting = 0; l->last_sent = -1;
                if (players(l) >= 2) begin_loading(l);
                else l->why = LAN_WHY_TOO_FEW; /* 0x4bb8b5; cancel 0x4bb8ad */
            }
        }
        if (l->state == LAN_LOADING) loading_update(l);
        else if (l->state == LAN_COUNTDOWN && departed) prestart_roster(l,1);
        if (l->state==LAN_RACE && all_done && l->race.kind!=LAN_RACE_OUTRUN &&
            (!lan_replay_mode(l->race.kind) || lan_standings_valid(&l->standings,1))) {
            l->state=LAN_RESULTS;l->last_sent=-1;
        }
    } else if (now - l->heard[0] > (l->state == LAN_LOADING ? LOADING_TIMEOUT : TIMEOUT)) { stop(l, LAN_LOST, LAN_WHY_TIMEOUT); return; }
    visual_update(l,now);
    if(l->state==LAN_LOBBY && now-l->last_sent>=.1-1e-6)chat_update(l,now);
    if (l->state == LAN_COUNTDOWN && now >= l->go_at) {
        l->state=LAN_RACE;
        if(l->host && lan_replay_mode(l->race.kind))timed_start(l);
    }
    if (now - l->last_sent >= (l->state == LAN_RACE || l->state == LAN_COUNTDOWN ? 1 / 30.0 : .1) - 1e-6 || l->last_sent < 0) { l->last_sent = now; send_state(l, now); }
}

int lan_state(const Lan *l) { return l ? l->state : LAN_OFF; }
int lan_why(const Lan *l) { return l ? l->why : LAN_WHY_NONE; }
int lan_is_host(const Lan *l) { return l && l->host; }
int lan_slot(const Lan *l) { return l ? l->slot : -1; }
uint16_t lan_port(const Lan *l) { return l ? l->port : 0; }
const LanPlayer *lan_player(const Lan *l, int k) { return l && k >= 0 && k < LAN_PLAYERS && l->player[k].present ? &l->player[k] : NULL; }
const LanRace *lan_race(const Lan *l) { return l ? &l->race : NULL; }
double lan_go_in(const Lan *l, double now) { return l && l->state == LAN_COUNTDOWN && l->go_at > now ? l->go_at - now : 0; }
double lan_race_time(const Lan *l, double now) { return l && (l->state == LAN_RACE || l->state == LAN_RESULTS) && now > l->go_at ? now - l->go_at : 0; }
void lan_set_car(Lan *l, const char *car) { LanPlayer *p = own(l); if (p && l->state <= LAN_LOBBY) copy(p->car, car, LAN_CAR); }
void lan_set_paint(Lan *l, const float paint[3]) {
    LanPlayer *p = own(l);
    if (!p || !paint || l->state > LAN_LOBBY) return;
    for (int k = 0; k < 3; k++) if (!isfinite(paint[k]) || paint[k] < 0 || paint[k] > 1) return;
    memcpy(p->paint, paint, sizeof p->paint);
}
void lan_set_ready(Lan *l, int ready) { LanPlayer *p = own(l); if (p && l->state <= LAN_LOBBY) p->ready = !!ready; }
int lan_set_race(Lan *l, const LanRace *race) {
    if (!l || !race || !l->host || l->state != LAN_LOBBY || l->starting) return 0;
    if (players(l) > lan_capacity(race->event,race->kind)) return 0;
    if (race->laps < 1 || race->laps > 10 || race->reverse > 1 || race->traffic || race->opponents || (race->kind > N2_RACE_URL && race->kind!=LAN_RACE_OUTRUN)) return 0;
    if(race->kind==LAN_RACE_OUTRUN && (race->event<4091 || race->event>4094 || race->laps!=1 || race->reverse ||
       (race->target && race->target!=10 && race->target!=20 && race->target!=30 && race->target!=40 && race->target!=50 && race->target!=100) ||
       (race->minutes && race->minutes!=2 && race->minutes!=5 && race->minutes!=8 && race->minutes!=10)))return 0;
    int changed = l->race.target!=race->target || l->race.minutes!=race->minutes || l->race.event != race->event || l->race.laps != race->laps || l->race.reverse != race->reverse || l->race.kind != race->kind;
    uint32_t revision = l->race.revision + (unsigned)changed;
    l->race = *race; l->race.revision = revision;
    if (changed) for (int k = 1; k < LAN_PLAYERS; k++) l->player[k].ready = 0;
    l->last_sent = -1;
    return 1;
}
void lan_set_score(Lan *l, uint32_t score) {
    LanPlayer *p = own(l);
    if (p && l->state==LAN_RACE && l->race.kind!=N2_RACE_DRIFT &&
        !p->finished && !p->failed && score<=LAN_SCORE_MAX)p->score=score;
}
int lan_start(Lan *l, const LanRace *race) {
    if (!l || !l->host || !race || l->state != LAN_LOBBY || players(l) < 2) return 0;
    if (l->starting) return 0;
    if (!lan_set_race(l, race)) return 0;
    l->why = LAN_WHY_NONE; l->last_sent = -1;
    for (int k = 1; k < LAN_PLAYERS; k++) if (l->player[k].present && !l->player[k].ready) {
        l->starting = 1; l->room_at = l->now + 10; return 1; /* 0x49f240 */
    }
    begin_loading(l);
    return 1;
}
double lan_start_in(const Lan *l, double now) { return l && l->starting ? fmax(0, l->room_at - (now < 0 ? l->now : now)) : -1; }
int lan_start_failed(Lan *l) {
    if (!l || l->state!=LAN_LOBBY || (l->why!=LAN_WHY_TOO_FEW && l->why!=LAN_WHY_TIMEOUT)) return 0;
    int why=l->why; l->why=LAN_WHY_NONE; return why;
}
void lan_loaded(Lan *l) {
    LanPlayer *p=own(l);
    if(p && l->state==LAN_LOADING && (!lan_replay_mode(l->race.kind) || lan_loading_course(l)))
        p->loaded=1;
}
void lan_pose(Lan *l, const LanPose *pose) { LanPlayer *p = own(l); if (p && pose && l->state == LAN_RACE) hear_pose(p, pose, l->now); }
void lan_finished(Lan *l, uint32_t tick) {
    LanPlayer *p=own(l);
    if(p && l->state==LAN_RACE && !lan_replay_mode(l->race.kind) && !p->finished && !p->failed) {
        p->finished=1;p->finish_tick=tick;
    }
}
void lan_withdraw(Lan *l) {
    LanPlayer *p=own(l);
    if(p && l->state==LAN_RACE && lan_replay_mode(l->race.kind) && !p->finished && !p->failed) {
        if(l->race.kind==N2_RACE_DRIFT)drift_end(l,LAN_ROW_QUIT);
        else p->quit=1;
    }
}
int lan_drift_defer_quit(Lan *l) {
    if(!l || l->host || l->state!=LAN_RACE || l->race.kind!=N2_RACE_DRIFT)return 0;
    lan_withdraw(l);
    return l->timing.drift.ending!=0;
}
void lan_failure(Lan *l, int reason) {
    LanPlayer *p = own(l);
    if (p && l->state == LAN_RACE && !p->finished && !p->failed && !p->quit &&
        (reason==LAN_FAIL_ENGINE || reason==LAN_FAIL_CRASH)) {
        if(l->race.kind==N2_RACE_DRIFT)drift_end(l,reason==LAN_FAIL_ENGINE?LAN_ROW_ENGINE:LAN_ROW_CRASH);
        else p->failed=reason;
    }
}
void lan_failed(Lan *l) { lan_failure(l, LAN_FAIL_ENGINE); }
void lan_lobby(Lan *l) {
    if (!l || !l->host || l->state != LAN_RESULTS) return;
    return_to_room(l,LAN_WHY_NONE);
}
static float turn(float a, float b, float t) { return a + remainderf(b - a, 6.2831853f) * t; }
int lan_sample(const LanPlayer *p, double tick, double hz, LanPose *out) {
    if (!p || !p->has_pose || !out || !(hz > 0)) return 0;
    const LanPose *a = &p->before, *b = &p->pose; double ahead = tick - b->tick, span = (double)b->tick - a->tick;
    *out = *b;
    if (ahead >= 0 || !(span > 0)) {
        if (ahead < 0) ahead = 0;
        if (ahead > lan_pose_horizon(hz)) ahead = lan_pose_horizon(hz);
        for (int k = 0; k < 3; k++) out->pos[k] += b->vel[k] * (float)(ahead / hz);
        if (span > 0) out->heading = turn(b->heading, b->heading + remainderf(b->heading - a->heading, 6.2831853f), (float)(ahead / span > 2 ? 2 : ahead / span));
        return 1;
    }
    float t = (float)(1 + ahead / span);
    if (t < 0) t = 0;
    for (int k = 0; k < 3; k++) { out->pos[k] = a->pos[k] + (b->pos[k] - a->pos[k]) * t; out->vel[k] = a->vel[k] + (b->vel[k] - a->vel[k]) * t; }
    out->heading = turn(a->heading, b->heading, t); out->pitch = turn(a->pitch, b->pitch, t); out->roll = turn(a->roll, b->roll, t); out->steer = a->steer + (b->steer - a->steer) * t;
    return 1;
}
#ifdef LAN_TEST
unsigned lan_test_visual_pump(Lan *l,double now) {
    unsigned before=l->sent_count;visual_update(l,now);return l->sent_count-before;
}
size_t lan_test_visual_packet(Lan *l,int peer,int owner,int chunk,unsigned char *b) {
    return visual_packet(l,peer,owner,chunk,0,b);
}
unsigned lan_test_visual_ack(Lan *l,int peer,int owner) { return l->visual_ack[peer][owner]; }
void lan_receive(Lan *l,const unsigned char *data,size_t len,const unsigned char addr[4],uint16_t port,double now) {
    if(l && l->sock<0 && !l->emit)decode(l,data,len,addr,port,now);
}
void lan_test_datagrams(Lan *l,LanDatagram emit,void *ctx,uint16_t port) {
    l->emit=emit;l->emit_ctx=ctx;l->test_port=port;
}
void lan_test_deliver(Lan *l,const Peer *from,const unsigned char *data,size_t n,double now) {
    if(!l || !l->emit || l->sock>=0)return;
    l->now=now;
    wire_receive(l,data,n,from,now);
}
void lan_test_searcher(Lan *l) { l->state=LAN_SEARCHING; }
void lan_test_fill(Lan *l) {
    for(int k=1;k<LAN_PLAYERS;k++) {
        l->player[k]=l->player[0];l->key[k]=(uint32_t)(100+k);
        l->peer[k]=(Peer){.addr={127,0,1,(unsigned char)k},.port=1234};
    }
}
void lan_test_clock(Lan *l, double now) { l->now=now; }
size_t lan_test_chat_packet(Lan *l, int slot, unsigned char *b) {
    if(l->host?!l->chat_queue[slot].count:!l->chat_waiting)return 0;
    Out o;chat_packet(l,slot,&o,b);return o.n;
}
void lan_test_guest(Lan *host, Lan *client, int slot) {
    client->state=LAN_LOBBY;client->id=host->id;client->key[0]=host->key[slot]=(uint32_t)(41+slot);
    me(client,slot,slot==2?"Third":slot==3?"Fourth":slot==4?"Fifth":"Sixth","RX8");
    host->player[slot]=client->player[slot];client->player[0]=host->player[0];
    host->peer[slot]=(Peer){.addr={127,0,0,(unsigned char)slot},.port=1234};
    client->peer[0]=(Peer){.addr={127,0,0,1},.port=1234};
    host->roster++;
}
size_t lan_test_to(Lan *l, int slot, unsigned char *b) {
    Out o;field_packet(l,slot,0,&o,b);return o.n;
}
size_t lan_test_sent(Lan *l, unsigned char *b) { memcpy(b,l->sent,l->sent_len);return l->sent_len; }
size_t lan_test_departure(Lan *l,unsigned char *b) {
    Out o;departure_packet(l,0,&o,b);return o.n;
}
void lan_test_key(const Lan *l, unsigned char out[4]) { for (int k = 0; k < 4; k++) out[k] = (unsigned char)(l->key[0] >> 8 * k); }
/* In-memory peers and wire snapshots: exercise the real readers without opening sockets. */
void lan_test_pair(Lan *host, Lan *client) {
    host->host = 1; host->state = client->state = LAN_RACE; host->slot = 0; client->slot = 1;
    host->id = client->id = 77; host->key[1] = client->key[0] = 42;
    me(host, 0, "Host", "RX8"); me(client, 1, "Peer", "GOLF");
    host->player[1] = client->player[1]; client->player[0] = host->player[0];
    host->peer[1].port = client->peer[0].port = 1234;
    host->peer[1].addr[0] = client->peer[0].addr[0] = 127;
    host->peer[1].addr[3] = client->peer[0].addr[3] = 1;
}
void lan_test_joining(Lan *host, Lan *client) {
    lan_test_pair(host, client); host->state = LAN_LOBBY; client->state = LAN_SEARCHING;
    memset(&host->player[1], 0, sizeof host->player[1]);
    LanGame g = {.id = 77, .addr = {127,0,0,1}, .port = 1234};
    lan_join(client, &g, "Peer", "GOLF"); client->key[0] = 42;
}
void lan_test_lobby(Lan *host, Lan *client) {
    lan_test_pair(host, client);
    host->state = client->state = LAN_LOBBY;
    host->race = client->race = (LanRace){.event = 4142, .laps = 2};
}
size_t lan_test_packet(Lan *l, unsigned char *b) {
    Out o;
    if(l->host)field_packet(l,1,l->starting?10000:0,&o,b);
    else player_packet(l,&o,b);
    return o.n;
}
size_t lan_test_full_packet(Lan *l, unsigned char *b) {
    LanPlayer saved[LAN_PLAYERS];
    memcpy(saved, l->player, sizeof saved);
    for (int k = 1; k < LAN_PLAYERS; k++) l->player[k] = l->player[0];
    size_t n = lan_test_packet(l, b);
    memcpy(l->player, saved, sizeof saved);
    return n;
}
#endif
