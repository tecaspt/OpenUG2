/* Exercise complete room flows with queued datagrams and no sockets. */
#include "lan.h"
#include "lan_cli.h"
#include "lan_session.h"
#include "lan_timed_fixture.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lan_test_datagrams(Lan *,LanDatagram,void *,uint16_t);
void lan_test_deliver(Lan *,const LanEndpoint *,const unsigned char *,size_t,double);

enum { HOST=0, GUEST=1, NODES=2, QUEUE=512, DRAIN_LIMIT=10000 };
typedef struct Network Network;
typedef struct { Network *net; Lan *lan; LanEndpoint addr; } Node;
typedef struct { LanEndpoint from,to; size_t len; unsigned char data[LAN_SESSION_WIRE]; } Datagram;
struct Network {
    Node node[NODES]; Datagram queue[QUEUE]; unsigned head,count;
    unsigned discovery_requests,discovery_replies,protected_packets;
    size_t max_wire; double now;
};

static int equal_endpoint(const LanEndpoint *a,const LanEndpoint *b) {
    return a->port==b->port && !memcmp(a->addr,b->addr,4);
}
static int broadcast(const LanEndpoint *p) {
    return p->addr[0]==255 && p->addr[1]==255 && p->addr[2]==255 && p->addr[3]==255;
}
static int contains(const unsigned char *p,size_t n,const char *s) {
    size_t len=strlen(s);
    for(size_t k=0;k+len<=n;k++)if(!memcmp(p+k,s,len))return 1;
    return 0;
}
static void emit(void *ctx,const LanEndpoint *to,const unsigned char *data,size_t n) {
    Node *node=ctx;Network *net=node->net;
    assert(to && data && n && n<=LAN_SESSION_WIRE && net->count<QUEUE);
    assert(!contains(data,n,"testpass"));
    if(n>=6 && !memcmp(data,"OUG2",4)) {
        assert(n==LAN_DISCOVERY_BYTES && data[4]==LAN_PROTOCOL);
        if(data[5]==1)net->discovery_requests++;
        else { assert(data[5]==2);net->discovery_replies++; }
    } else net->protected_packets++;
    if(n>net->max_wire)net->max_wire=n;
    Datagram *d=&net->queue[(net->head+net->count++)%QUEUE];
    d->from=node->addr;d->to=*to;d->len=n;memcpy(d->data,data,n);
}
static void drain(Network *net) {
    unsigned delivered=0;
    while(net->count) {
        assert(delivered++<DRAIN_LIMIT);
        Datagram d=net->queue[net->head];net->head=(net->head+1)%QUEUE;net->count--;
        for(int k=0;k<NODES;k++) {
            Node *node=&net->node[k];
            if(!equal_endpoint(&node->addr,&d.from) &&
               (equal_endpoint(&node->addr,&d.to) ||
                (broadcast(&d.to) && d.to.port==node->addr.port)))
                lan_test_deliver(node->lan,&d.from,d.data,d.len,net->now);
        }
    }
}
static void tick(Network *net) {
    net->now+=.05;
    for(int k=0;k<NODES;k++)lan_update(net->node[k].lan,net->now);
    drain(net);
}
static void advance(Network *net,int count) { while(count-->0)tick(net); }
static void wait_state(Network *net,int who,int state) {
    for(int k=0;k<400 && lan_state(net->node[who].lan)!=state;k++)tick(net);
    assert(lan_state(net->node[who].lan)==state);
}
static void wait_step(Network *net,int step) {
    Lan *guest=net->node[GUEST].lan;
    for(int k=0;k<400 && lan_state(guest)==LAN_JOINING && lan_join_step(guest)!=step;k++)tick(net);
    assert(lan_state(guest)==LAN_JOINING && lan_join_step(guest)==step);
}
static void init(Network *net) {
    memset(net,0,sizeof *net);net->now=100;
    for(int k=0;k<NODES;k++) {
        Node *node=&net->node[k];node->net=net;node->lan=lan_create();assert(node->lan);
        node->addr=(LanEndpoint){.addr={192,168,23,(unsigned char)(k+1)},
                                 .port=(uint16_t)(LAN_PORT+k)};
        lan_test_datagrams(node->lan,emit,node,node->addr.port);
    }
}
static void cleanup(Network *net) {
    for(int k=0;k<NODES;k++)lan_destroy(net->node[k].lan);
}
static LanRace sprint(void) {
    return (LanRace){.event=4142,.kind=N2_RACE_SPRINT,.laps=1,.seed=7};
}
static void host_room(Network *net,const LanRace *race,const char *password) {
    Lan *host=net->node[HOST].lan;
    assert(lan_host(host,"Host","GOLF",LAN_PORT));
    assert(lan_set_race(host,race));assert(lan_set_password(host,password));lan_set_ready(host,1);
}
static LanGame discover(Network *net) {
    Lan *guest=net->node[GUEST].lan;LanGame game;
    assert(lan_search(guest,LAN_PORT));
    for(int k=0;k<100 && !lan_games(guest,&game,1);k++)tick(net);
    assert(lan_games(guest,&game,1)==1 && game.open);
    assert(net->discovery_requests && net->discovery_replies);
    return game;
}
static void begin_join(Network *net,const LanGame *game) {
    assert(lan_join(net->node[GUEST].lan,game,"Guest","GOLF"));
    assert(lan_state(net->node[GUEST].lan)==LAN_JOINING);
    assert(!lan_submit_password(net->node[GUEST].lan,"testpass"));
}
static void compare(Network *net) {
    unsigned char host_pin[LAN_PIN_BYTES],guest_pin[LAN_PIN_BYTES];
    Lan *guest=net->node[GUEST].lan;
    wait_step(net,LAN_COMPARE);
    assert(!lan_player(net->node[HOST].lan,1));
    assert(!lan_submit_password(guest,"testpass"));
    assert(lan_room_pin(net->node[HOST].lan,host_pin) && lan_room_pin(guest,guest_pin));
    assert(!memcmp(host_pin,guest_pin,sizeof host_pin));
    assert(lan_confirm_pin(guest,guest_pin));
}
static void finish_join(Network *net,int locked) {
    Lan *guest=net->node[GUEST].lan;
    if(locked) {
        wait_step(net,LAN_NEED_PASSWORD);
        assert(!lan_submit_password(guest,"ab") && lan_join_step(guest)==LAN_NEED_PASSWORD);
        assert(lan_submit_password(guest,"testpass"));
    }
    wait_state(net,GUEST,LAN_LOBBY);
    assert(lan_slot(guest)==1 && lan_player(net->node[HOST].lan,1));
    assert(net->protected_packets);
}
static void leave_guest(Network *net) {
    lan_leave(net->node[GUEST].lan);drain(net);advance(net,4);
    assert(!lan_player(net->node[HOST].lan,1));
}
static void timed_race(Network *net) {
    Lan *host=net->node[HOST].lan,*guest=net->node[GUEST].lan;
    LanRace settings=*lan_race(host);LanTimedFixture fixture;
    lan_set_ready(guest,1);advance(net,8);
    assert(lan_player(host,1) && lan_player(host,1)->ready);
    assert(lan_start(host,&settings));
    assert(lan_state(host)==LAN_LOADING);
    lan_fixture_host(&fixture,host,N2_RACE_SPRINT,1);
    for(int k=0;k<200 && !lan_loading_course(guest);k++)tick(net);
    assert(lan_loading_course(guest));
    lan_fixture_loaded(&fixture,host);lan_fixture_loaded(&fixture,guest);
    wait_state(net,HOST,LAN_RACE);wait_state(net,GUEST,LAN_RACE);
    uint32_t revision=lan_race(host)->revision;
    lan_fixture_finish(&fixture,host,30);lan_fixture_finish(&fixture,guest,35);
    wait_state(net,HOST,LAN_RESULTS);wait_state(net,GUEST,LAN_RESULTS);
    const LanStandings *a=lan_timed_results(host,revision),*b=lan_timed_results(guest,revision);
    assert(a && b && a->row[0].status==LAN_ROW_FINISHED && a->row[1].status==LAN_ROW_FINISHED);
    assert(a->row[0].tick==30 && a->row[1].tick==35 && b->row[0].tick==30 && b->row[1].tick==35);
    lan_lobby(host);wait_state(net,GUEST,LAN_LOBBY);
    assert(lan_timed_results(guest,revision));
}
static void locked_race_and_reconnect(void) {
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    LanRace settings=sprint();host_room(net,&settings,"testpass");
    LanGame game=discover(net);assert(game.locked);begin_join(net,&game);compare(net);finish_join(net,1);
    assert(lan_chat_send(net->node[GUEST].lan,-1,"hello"));
    for(int k=0;k<100 && !lan_chat_count(net->node[HOST].lan);k++)tick(net);
    assert(lan_chat_count(net->node[HOST].lan));
    timed_race(net);leave_guest(net);
    game=discover(net);begin_join(net,&game);
    /* A confirmed pin is reusable only for this same room and endpoint. */
    wait_step(net,LAN_NEED_PASSWORD);finish_join(net,1);leave_guest(net);
    lan_leave(net->node[HOST].lan);drain(net);
    host_room(net,&settings,"");game=discover(net);assert(!game.locked);
    begin_join(net,&game);compare(net);finish_join(net,0);leave_guest(net);
    assert(net->max_wire<=LAN_SESSION_WIRE);
    printf("room packets %u protected, max %zu bytes\n",net->protected_packets,net->max_wire);
    cleanup(net);free(net);
}
static void cancel_before_confirmation(void) {
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    LanRace settings=sprint();host_room(net,&settings,"");
    for(int attempt=0;attempt<12;attempt++) {
        LanGame game=discover(net);begin_join(net,&game);wait_step(net,LAN_COMPARE);
        assert(!lan_player(net->node[HOST].lan,1));
        assert(lan_search(net->node[GUEST].lan,LAN_PORT));drain(net);advance(net,10);
        assert(lan_state(net->node[GUEST].lan)==LAN_SEARCHING && !lan_player(net->node[HOST].lan,1));
    }
    LanGame game=discover(net);begin_join(net,&game);compare(net);finish_join(net,0);
    cleanup(net);free(net);
}
enum { OR_RETURN, OR_NEXT_ROOM, OR_HOST_CLOSE };
static void outrun_districts(int outcome) {
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    Lan *host=net->node[HOST].lan,*guest=net->node[GUEST].lan;
    LanRace settings={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.target=20,.minutes=2,.seed=77};
    host_room(net,&settings,"");
    LanGame game=discover(net);begin_join(net,&game);compare(net);finish_join(net,0);
    lan_set_ready(guest,1);advance(net,8);
    assert(lan_player(host,1) && lan_player(host,1)->ready);
    assert(lan_start(host,lan_race(host)));
    lan_outrun_sample samples[LAN_PLAYERS]={0};
    samples[0].present=1;samples[1].present=1;samples[1].position.x=400;
    uint32_t previous=0;
    for(unsigned round=1;round<=2;round++) {
        wait_state(net,HOST,LAN_LOADING);wait_state(net,GUEST,LAN_LOADING);
        uint32_t host_district=lan_outrun_load(host),guest_district=lan_outrun_load(guest);
        assert(host_district && host_district==guest_district && host_district!=previous);
        previous=host_district;
        lan_loaded(host);lan_loaded(guest);
        wait_state(net,HOST,LAN_RACE);wait_state(net,GUEST,LAN_RACE);
        assert(lan_outrun_state(host)->round==round && lan_outrun_state(guest)->round==round);
        assert(lan_outrun_tick(host,samples)>0);
        if(round==1) {
            wait_state(net,GUEST,LAN_LOADING);
            assert(lan_state(host)==LAN_LOADING);
        } else {
            if(outcome==OR_NEXT_ROOM) {
                /* No result packet reached the guest before Continue.
                 * The next selection is unrelated to the finished race. */
                assert(lan_state(guest)==LAN_RACE && lan_state(host)==LAN_RESULTS);
                uint32_t revision=lan_race(host)->revision;
                lan_lobby(host);
                LanRace next={.event=4174,.kind=N2_RACE_DRIFT,.laps=1};
                assert(lan_set_race(host,&next));
                wait_state(net,GUEST,LAN_LOBBY);
                assert(lan_race(guest)->kind==N2_RACE_DRIFT && !lan_outrun_state(guest));
                int id=-1;
                const lan_outrun *old=lan_outrun_result(guest,revision,1,&id);
                assert(old && id==1 && lor_valid(old) && old->phase==LOR_MATCH_OVER);
                assert(old->points[0]==20 && old->points[1]==12 && old->winner==0);
                assert(!lan_outrun_result(guest,lan_race(guest)->revision,1,&id));
                lan_set_ready(guest,1);advance(net,8);
                assert(lan_start(host,lan_race(host)));
                wait_state(net,GUEST,LAN_LOADING);
                assert(!lan_outrun_result(host,revision,0,&id));
                assert(!lan_outrun_result(guest,revision,1,&id));
                cleanup(net);free(net);return;
            }
            wait_state(net,GUEST,LAN_RESULTS);
            assert(lan_state(host)==LAN_RESULTS && lan_outrun_done(host) && lan_outrun_done(guest));
        }
        unsigned char a[LOR_STATE_BYTES],b[LOR_STATE_BYTES];
        assert(lan_outrun_write(lan_outrun_state(host),a,sizeof a));
        assert(lan_outrun_write(lan_outrun_state(guest),b,sizeof b));
        assert(!memcmp(a,b,sizeof a));
        assert(lan_outrun_state(host)->points[0]==round*10);
    }
    if(outcome==OR_HOST_CLOSE) {
        lan_leave(host);drain(net);
        const lan_outrun *final=lan_outrun_state(guest);
        assert(lan_state(guest)==LAN_LOST && final && lor_valid(final));
        assert(final->phase==LOR_MATCH_OVER && final->winner==0);
        assert(final->points[0]==20 && final->points[1]==12);
        lan_leave(guest);assert(!lan_outrun_state(guest));
    } else {
        lan_lobby(host);wait_state(net,GUEST,LAN_LOBBY);
    }
    cleanup(net);free(net);
}
/* Two normal search updates in one second. Delaying the first reply
 * must neither inflate the age of the second nor replace its newer race. */
static void discovery_timing(void) {
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    Lan *host=net->node[HOST].lan,*guest=net->node[GUEST].lan;
    LanRace settings=sprint();host_room(net,&settings,"");
    assert(lan_search(guest,LAN_PORT));
    lan_update(guest,net->now);
    assert(net->count && broadcast(&net->queue[net->head].to));
    Datagram first=net->queue[net->head];net->count=0;
    lan_test_deliver(host,&first.from,first.data,first.len,net->now);
    assert(net->count==1);
    Datagram delayed=net->queue[net->head];net->count=0;
    settings.event=4141;assert(lan_set_race(host,&settings));
    net->now+=.25;
    lan_ask(guest,net->node[HOST].addr.addr);
    lan_update(guest,net->now);
    net->now+=.125;drain(net);
    LanGame game;
    assert(lan_games(guest,&game,1)==1 && game.race.event==4141 && game.ms==125);
    net->now+=.125;
    lan_test_deliver(guest,&delayed.from,delayed.data,delayed.len,net->now);
    assert(lan_games(guest,&game,1)==1 && game.race.event==4141 && game.ms==125);
    cleanup(net);free(net);
}
static void changed_event(void) {
    Network *net=calloc(1,sizeof *net);assert(net);init(net);
    LanRace settings=sprint();host_room(net,&settings,"");
    LanGame game=discover(net);
    settings.event=4141;assert(lan_set_race(net->node[HOST].lan,&settings));
    begin_join(net,&game);compare(net);wait_state(net,GUEST,LAN_LOST);
    assert(lan_why(net->node[GUEST].lan)==LAN_WHY_ROOM && !lan_player(net->node[HOST].lan,1));
    cleanup(net);free(net);
}
static void public_pin_entry(void) {
    unsigned char pin[32];
    assert(!lan_cli_parse_pin("0001 0203",pin));
    assert(lan_cli_parse_pin("0001 0203 0405 0607 0809 0A0B 0C0D 0E0F "
                             "1011 1213 1415 1617 1819 1a1b 1c1d 1e1f",pin));
    for(int k=0;k<32;k++)assert(pin[k]==k);
}
#include "lan_room_drift.h"
#ifdef LAN_ROOM_MENU
#include "lan_room_menu.h"
#endif
int main(void) {
    public_pin_entry();discovery_timing();room_drift();
#ifdef LAN_ROOM_MENU
    room_menu();
#endif
    locked_race_and_reconnect();cancel_before_confirmation();changed_event();
    outrun_districts(OR_RETURN);outrun_districts(OR_NEXT_ROOM);outrun_districts(OR_HOST_CLOSE);
    puts("private room lifecycle checks passed");return 0;
}
