/* Exercise timed races with the real in-memory packet readers and course gates. */
#include "lan_course.h"
#include "lan_timing.h"

#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

void lan_test_lobby(Lan *, Lan *);
void lan_test_guest(Lan *, Lan *, int);
size_t lan_test_packet(Lan *, unsigned char *);
size_t lan_test_to(Lan *, int, unsigned char *);
size_t lan_test_departure(Lan *, unsigned char *);

static const unsigned char peer_addr[4] = {127,0,0,1};

typedef struct {
    Lan *host, *guest;
    WRace host_race, guest_race;
    LanCourse replay[LAN_PLAYERS];
    unsigned attempts[LAN_PLAYERS];
    double now, go;
    uint32_t revision;
} Fixture;

static WRace course(int kind, float offset) {
    WRace r = {0};
    r.kind = kind; r.active = 1; r.maxlaps = 1; r.ngate = 2;
    r.gate[0] = (WGate){.x=offset, .dx=1, .half=4};
    r.gate[1] = (WGate){.x=offset+10, .dx=1, .half=4};
    return r;
}

static int replay_crossing(void *ctx, int slot, const LanCrossing *event, double elapsed) {
    Fixture *f = ctx;
    assert(slot >= 0 && slot < LAN_PLAYERS);
    f->attempts[slot]++;
    return lan_course_cross(&f->replay[slot], event, (uint32_t)floor(elapsed * 60.0));
}

static size_t packet(Lan *from, unsigned char bytes[LAN_PACKET]) {
    size_t n = lan_test_packet(from, bytes);
    assert(n > 0 && n <= LAN_PACKET);
    return n;
}

static void deliver(Lan *from, Lan *to, double now) {
    unsigned char bytes[LAN_PACKET];
    size_t n = packet(from, bytes);
    lan_receive(to, bytes, n, peer_addr, 1234, now);
}

static void pose(Lan *l, uint32_t tick) {
    LanPose p = {.tick=tick, .pos={5,0,0}};
    lan_pose(l, &p);
}

static void start_round(Fixture *f, int kind,int lose_countdown) {
    memset(f, 0, sizeof *f);
    f->host = lan_create(); f->guest = lan_create();
    assert(f->host && f->guest);
    lan_test_lobby(f->host, f->guest);
    f->now = 1;
    lan_update(f->host, f->now); lan_update(f->guest, f->now);
    LanRace settings = {.event=kind==N2_RACE_DRAG?4201:4014, .kind=kind, .laps=1};
    assert(lan_set_race(f->host, &settings));
    deliver(f->host, f->guest, f->now);
    lan_set_ready(f->guest, 1);
    deliver(f->guest, f->host, f->now);
    assert(lan_start(f->host, &settings));
    assert(lan_state(f->host)==LAN_LOADING);
    f->revision = lan_race(f->host)->revision;
    f->host_race = course(kind, 0); f->guest_race = course(kind, 123);
    LanLayout shared, changed;
    assert(lan_course_export(&shared, &f->host_race, kind==N2_RACE_CIRCUIT));
    changed = shared; changed.gate[1].x += 2;

    /* Neither machine can announce loading without the host's course. */
    lan_loaded(f->host);
    assert(!lan_player(f->host,0)->loaded);
    deliver(f->host, f->guest, f->now);
    assert(lan_state(f->guest)==LAN_LOADING && !lan_loading_course(f->guest));
    lan_loaded(f->guest);
    assert(!lan_player(f->guest,1)->loaded);
    for (int i=0;i<2;i++)
        assert(lan_course_begin(&f->replay[i], &f->host_race, kind==N2_RACE_CIRCUIT, 5, 0));
    assert(lan_host_course(f->host, &shared, replay_crossing, f));
    assert(!lan_host_course(f->host, &changed, replay_crossing, f));
    deliver(f->host, f->guest, f->now);
    const LanLayout *received = lan_loading_course(f->guest);
    assert(received && received->gate[1].x==10);
    assert(lan_course_apply(&f->guest_race, kind==N2_RACE_CIRCUIT, received));
    assert(f->guest_race.gate[1].x==f->host_race.gate[1].x);
    lan_loaded(f->host); lan_loaded(f->guest);
    assert(lan_player(f->host,0)->loaded && lan_player(f->guest,1)->loaded);
    deliver(f->guest, f->host, f->now);
    f->now += .01;
    lan_update(f->host, f->now);
    assert(lan_state(f->host)==LAN_COUNTDOWN);
    f->go = f->now + lan_go_in(f->host, f->now);
    assert(f->go > f->now);
    if(!lose_countdown)deliver(f->host, f->guest, f->now);
    /* A real guest keeps sending the loaded state during the countdown. */
    deliver(f->guest, f->host, f->go-.25);
    f->now = f->go + .01;
    lan_update(f->host, f->now);
    assert(lan_state(f->host)==LAN_RACE);
    deliver(f->host, f->guest, f->now);
    assert(lan_state(f->guest)==LAN_RACE);
    assert(fabs(lan_race_time(f->host,f->now)-lan_race_time(f->guest,f->now))<=.001001);
}
static void start(Fixture *f,int kind) {
    start_round(f,kind,0);
}

static void close_fixture(Fixture *f) {
    lan_destroy(f->guest); lan_destroy(f->host);
}

static void finish_tie_and_lost_ack(void) {
    Fixture f;
    start(&f, N2_RACE_CIRCUIT);
    lan_finished(f.host, 1); lan_finished(f.guest, 1);
    assert(!lan_player(f.host,0)->finished && !lan_player(f.guest,1)->finished);

    /* Queue two real gate crossings. Only the oldest is sent until ACKed. */
    assert(lan_record_crossing(f.guest,10,9,0,11,0));
    assert(lan_record_crossing(f.guest,20,-1,0,1,0));
    pose(f.guest,9);
    f.now=f.go+.20;
    unsigned char first[LAN_PACKET], retry[LAN_PACKET];
    size_t first_len=packet(f.guest,first);
    lan_receive(f.host,first,first_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==0 && !lan_player(f.host,1)->finished);
    pose(f.guest,10);
    first_len=packet(f.guest,first);
    lan_receive(f.host,first,first_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==1 && f.replay[1].tick==10);
    size_t retry_len=packet(f.guest,retry);
    assert(retry_len==first_len && !memcmp(retry,first,first_len));
    lan_receive(f.host,retry,retry_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==1);
    deliver(f.host,f.guest,f.now); /* ACK the first, revealing the second. */
    pose(f.guest,20);
    size_t second_len=packet(f.guest,retry);
    lan_receive(f.host,retry,second_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==1 && !lan_player(f.host,1)->finished);
    f.now=f.go+.35;
    lan_receive(f.host,retry,second_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==2 && lan_player(f.host,1)->finished);
    assert(lan_player(f.host,1)->finish_tick==20);

    /* A delayed earlier report cannot replace the accepted finish. */
    lan_receive(f.host,first,first_len,peer_addr,1234,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==2 && lan_player(f.host,1)->finish_tick==20);
    assert(lan_record_crossing(f.host,10,9,0,11,0));
    assert(lan_record_crossing(f.host,20,-1,0,1,0));
    pose(f.host,20);
    lan_update(f.host,f.now);
    lan_update(f.host,f.now);
    assert(lan_state(f.host)==LAN_RESULTS);
    const LanStandings *table=lan_timed_results(f.host,f.revision);
    assert(table && lan_standings_valid(table,1));
    assert(table->row[0].status==LAN_ROW_FINISHED && table->row[0].tick==20);
    assert(table->row[1].status==LAN_ROW_FINISHED && table->row[1].tick==20);
    assert(lan_standings_after(table,1,0) && !lan_standings_after(table,0,1));

    /* The guest misses every RESULTS snapshot and receives the room directly. */
    lan_lobby(f.host);
    assert(lan_state(f.host)==LAN_LOBBY);
    deliver(f.host,f.guest,f.now);
    table=lan_timed_results(f.guest,f.revision);
    assert(table && lan_standings_valid(table,1));
    assert(table->row[0].tick==20 && table->row[1].tick==20);
    assert(lan_standings_after(table,1,0));

    lan_set_ready(f.guest,1);
    deliver(f.guest,f.host,f.now);
    LanRace settings=*lan_race(f.host);
    assert(lan_start(f.host,&settings));
    assert(lan_state(f.host)==LAN_LOADING);
    assert(!lan_timed_results(f.host,f.revision));
    deliver(f.host,f.guest,f.now);
    assert(!lan_timed_results(f.guest,f.revision));
    close_fixture(&f);
}

static void wrong_gate_withdraws(void) {
    Fixture f;
    start(&f,N2_RACE_CIRCUIT);
    assert(lan_record_crossing(f.guest,10,-1,0,1,0)); /* gate zero is not armed */
    pose(f.guest,10);
    f.now=f.go+.20;
    deliver(f.guest,f.host,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==0 && !lan_player(f.host,1)->finished);
    lan_failure(f.host,LAN_FAIL_ENGINE);
    lan_update(f.host,f.now);
    const LanStandings *table=lan_timed_results(f.host,f.revision);
    assert(table && table->row[1].status==LAN_ROW_QUIT && table->row[1].tick==0);
    close_fixture(&f);
}

static void drag_failure_precedes_crossing(void) {
    Fixture f;
    start(&f,N2_RACE_DRAG);
    assert(lan_record_crossing(f.guest,10,9,0,11,0));
    pose(f.guest,10);
    f.now=f.go+.20;
    deliver(f.guest,f.host,f.now);
    lan_failure(f.guest,LAN_FAIL_CRASH);
    deliver(f.guest,f.host,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==0 && !lan_player(f.host,1)->finished);
    assert(lan_player(f.host,1)->failed==LAN_FAIL_CRASH);
    lan_failure(f.host,LAN_FAIL_ENGINE);
    lan_update(f.host,f.now);
    const LanStandings *table=lan_timed_results(f.host,f.revision);
    assert(table && table->row[0].status==LAN_ROW_ENGINE);
    assert(table->row[1].status==LAN_ROW_CRASH && !table->row[1].tick);
    close_fixture(&f);
}

static void finished_guest_timeout(void) {
    Fixture f;
    start(&f,N2_RACE_CIRCUIT);
    assert(lan_record_crossing(f.guest,10,9,0,11,0));
    pose(f.guest,10);
    f.now=f.go+.20;
    deliver(f.guest,f.host,f.now);
    lan_update(f.host,f.now);
    assert(f.replay[1].number==1);
    deliver(f.host,f.guest,f.now);
    assert(lan_record_crossing(f.guest,20,-1,0,1,0));
    pose(f.guest,20);
    f.now=f.go+.35;
    deliver(f.guest,f.host,f.now);
    lan_update(f.host,f.now);
    assert(lan_player(f.host,1)->finished);
    /* No further packets from the guest. The host clock still advances. */
    for (int i=0;i<60;i++) {
        f.now += .1;
        lan_update(f.host,f.now);
    }
    assert(!lan_player(f.host,1));
    lan_failure(f.host,LAN_FAIL_ENGINE);
    lan_update(f.host,f.now);
    const LanStandings *table=lan_timed_results(f.host,f.revision);
    assert(table && table->row[1].status==LAN_ROW_FINISHED && table->row[1].tick==20);
    assert(table->row[0].status==LAN_ROW_ENGINE);
    close_fixture(&f);
}

static void departure_in_flight(void) {
    Fixture f;
    start_round(&f,N2_RACE_DRAG,1);
    unsigned char bye[LAN_PACKET],late[LAN_PACKET];
    assert(lan_record_crossing(f.guest,10,9,0,11,0));
    pose(f.guest,10);
    size_t n=packet(f.guest,late),m=lan_test_departure(f.guest,bye);
    f.now=f.go+.25;
    lan_receive(f.host,bye,m,peer_addr,1234,f.now);
    lan_receive(f.host,late,n,peer_addr,1234,f.now);
    lan_failure(f.host,LAN_FAIL_ENGINE);
    lan_update(f.host,f.now);
    assert(!lan_player(f.host,1) && !f.replay[1].number);
    const LanStandings *s=lan_timed_results(f.host,f.revision);
    assert(s && s->row[1].status==LAN_ROW_QUIT && !s->row[1].tick);
    close_fixture(&f);
}

static void maximum_loading_layout(void) {
    Lan *peers[LAN_PLAYERS];
    unsigned char bytes[LAN_PACKET], host_addr[4]={127,0,0,1};
    for(int k=0;k<LAN_PLAYERS;k++) {
        peers[k]=lan_create();
        assert(peers[k]);
    }
    lan_test_lobby(peers[0],peers[1]);
    for(int k=2;k<LAN_PLAYERS;k++)lan_test_guest(peers[0],peers[k],k);
    LanRace settings={.event=4701,.kind=N2_RACE_URL,.laps=2};
    assert(lan_set_race(peers[0],&settings));
    for(int k=1;k<LAN_PLAYERS;k++) {
        unsigned char from[4]={127,0,0,(unsigned char)k};
        size_t n=lan_test_to(peers[0],k,bytes);
        assert(n>0 && n<=LAN_PACKET);
        lan_receive(peers[k],bytes,n,host_addr,1234,1);
        lan_set_ready(peers[k],1);
        n=lan_test_packet(peers[k],bytes);
        assert(n>0 && n<=LAN_PACKET);
        lan_receive(peers[0],bytes,n,from,1234,1);
        assert(lan_player(peers[0],k)->ready);
    }
    assert(lan_start(peers[0],&settings) && lan_state(peers[0])==LAN_LOADING);

    Fixture state={0};
    state.host_race=(WRace){.active=1,.kind=N2_RACE_URL,.maxlaps=2,.ngate=LAN_LAYOUT_GATES};
    for(int i=0;i<LAN_LAYOUT_GATES;i++)
        state.host_race.gate[i]=(WGate){.x=(float)(i*37-500),.y=(float)(i*11-200),
            .dx=i%2?-1:1,.dy=0,.half=1.0f+i*.25f};
    /* A unit normal at the edge of float roundoff must survive loading. */
    state.host_race.gate[0].dx=1+FLT_EPSILON;
    LanLayout shared;
    assert(lan_course_export(&shared,&state.host_race,1));
    assert(shared.count==LAN_LAYOUT_GATES);
    for(int k=0;k<LAN_PLAYERS;k++)
        assert(lan_course_begin(&state.replay[k],&state.host_race,1,0,0));
    assert(lan_host_course(peers[0],&shared,replay_crossing,&state));
    LanLayout replacement=shared;
    replacement.gate[0].x+=1;
    assert(!lan_host_course(peers[0],&replacement,replay_crossing,&state));
    for(int k=0;k<LAN_PLAYERS;k++) {
        const LanPlayer *p=lan_player(peers[0],k);
        assert(p && !p->has_pose);
    }
    for(int k=1;k<LAN_PLAYERS;k++) {
        size_t n=lan_test_to(peers[0],k,bytes);
        assert(n>0 && n<=LAN_PACKET);
        lan_receive(peers[k],bytes,n,host_addr,1234,2);
        assert(lan_state(peers[k])==LAN_LOADING);
        for(int j=0;j<LAN_PLAYERS;j++) {
            const LanPlayer *p=lan_player(peers[k],j);
            assert(p && !p->has_pose);
        }
        const LanLayout *received=lan_loading_course(peers[k]);
        assert(received && received->count==LAN_LAYOUT_GATES && received->circuit==1);
        for(int i=0;i<LAN_LAYOUT_GATES;i++) {
            const LanGate *a=&shared.gate[i], *b=&received->gate[i];
            assert(a->x==b->x && a->y==b->y && a->dx==b->dx && a->dy==b->dy && a->half==b->half);
        }
    }
    /* Each seat applies the host planes before acknowledging its load. */
    for(int k=0;k<LAN_PLAYERS;k++) {
        WRace local=state.host_race;
        const LanLayout *layout=lan_loading_course(peers[k]);
        assert(layout && lan_course_apply(&local,1,layout));
        lan_loaded(peers[k]);
        if(k) {
            unsigned char from[4]={127,0,0,(unsigned char)k};
            size_t n=lan_test_packet(peers[k],bytes);
            lan_receive(peers[0],bytes,n,from,1234,2);
        }
    }
    double now=2.01;
    lan_update(peers[0],now);
    assert(lan_state(peers[0])==LAN_COUNTDOWN);
    double go=now+lan_go_in(peers[0],now);
    /* Refresh each guest while the host counts down. */
    for(double t=now+.5;t<go;t+=.5) {
        for(int k=1;k<LAN_PLAYERS;k++) {
            unsigned char from[4]={127,0,0,(unsigned char)k};
            size_t n=lan_test_packet(peers[k],bytes);
            lan_receive(peers[0],bytes,n,from,1234,t);
        }
        lan_update(peers[0],t);
    }
    now=go+.01;lan_update(peers[0],now);
    assert(lan_state(peers[0])==LAN_RACE);
    for(int k=1;k<LAN_PLAYERS;k++) {
        size_t n=lan_test_to(peers[0],k,bytes);
        lan_receive(peers[k],bytes,n,host_addr,1234,now);
        assert(lan_state(peers[k])==LAN_RACE);
    }
    for(int k=0;k<3;k++) {
        for(int n=0;n<80;n++) {
            const LanGate *g=&shared.gate[(n+1)%LAN_LAYOUT_GATES];
            uint32_t tick=(uint32_t)(n+1+(k?2:0));
            assert(lan_record_crossing(peers[k],tick,g->x-g->dx,g->y-g->dy,
                                       g->x+g->dx,g->y+g->dy));
        }
        pose(peers[k],k?82:80);
    }
    for(int k=3;k<LAN_PLAYERS;k++)lan_withdraw(peers[k]);
    /* Delay seat 2's queued reports while the other queues advance. */
    now=go+2;
    for(int step=0;step<240 && lan_state(peers[0])!=LAN_RESULTS;step++) {
        now+=.05;
        for(int k=1;k<LAN_PLAYERS;k++) {
            if(k==2 && step<12)continue;
            unsigned char from[4]={127,0,0,(unsigned char)k};
            size_t n=lan_test_packet(peers[k],bytes);
            lan_receive(peers[0],bytes,n,from,1234,now);
        }
        lan_update(peers[0],now);
        if(lan_state(peers[0])==LAN_RESULTS)break;
        for(int k=1;k<LAN_PLAYERS;k++) {
            size_t n=lan_test_to(peers[0],k,bytes);
            lan_receive(peers[k],bytes,n,host_addr,1234,now);
        }
    }
    assert(lan_state(peers[0])==LAN_RESULTS);
    uint32_t revision=lan_race(peers[0])->revision;
    const LanStandings *board=lan_timed_results(peers[0],revision);
    assert(board && lan_standings_valid(board,1));
    assert(board->row[0].status==LAN_ROW_FINISHED && board->row[0].tick==80);
    for(int k=1;k<3;k++)assert(board->row[k].status==LAN_ROW_FINISHED && board->row[k].tick==82);
    for(int k=3;k<LAN_PLAYERS;k++)assert(board->row[k].status==LAN_ROW_QUIT);
    assert(lan_standings_after(board,1,0) && lan_standings_after(board,2,1));
    size_t n=lan_test_to(peers[0],1,bytes);
    lan_receive(peers[1],bytes,n,host_addr,1234,now);
    const LanStandings *first=lan_timed_results(peers[1],revision);
    assert(first && first->row[0].tick==80 && first->row[1].tick==82 && first->row[2].tick==82);
    lan_lobby(peers[0]);
    n=lan_test_to(peers[0],2,bytes);
    lan_receive(peers[2],bytes,n,host_addr,1234,now);
    const LanStandings *second=lan_timed_results(peers[2],revision);
    assert(second && second->row[0].tick==80 && second->row[1].tick==82 && second->row[2].tick==82);
    assert(lan_standings_after(second,2,1));
    for(int k=0;k<LAN_PLAYERS;k++)lan_destroy(peers[k]);
}

int main(void) {
    finish_tie_and_lost_ack();
    wrong_gate_withdraws();
    drag_failure_precedes_crossing();
    finished_guest_timeout();
    departure_in_flight();
    maximum_loading_layout();
    puts("lan_timing_test: PASS");
    return 0;
}
