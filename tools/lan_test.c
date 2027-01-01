/* Room/race coverage over loopback, plus socket-free readers and malformed packets. */
#include "lan_visual.h"
#include "lan_timed_fixture.h"
void lan_test_key(const Lan *, unsigned char[4]);
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
static double now;
static Lan *all[LAN_PLAYERS+1]; static int count;
static void run(double seconds) {
    for (double end = now + seconds; now < end; now += .01) {
        struct timespec t = {0, 200000};
        for (int k = 0; k < count; k++) lan_update(all[k], now);
        for (int k = 1; k < count; k++) lan_fixture_confirm(all[0],all[k]);
        nanosleep(&t, NULL);
    }
}
static LanPose at(int tick, float speed) { LanPose p = {.tick = (uint32_t)tick, .pos = {speed * tick / 60.f, 5, 1}, .vel = {speed, 0, 0}, .heading = 3.1f, .rpm = 4000}; return p; }
void lan_test_pair(Lan *, Lan *);
size_t lan_test_packet(Lan *, unsigned char *);
size_t lan_test_full_packet(Lan *, unsigned char *);
void lan_test_lobby(Lan *, Lan *);
void lan_test_searcher(Lan *);
size_t lan_test_visual_packet(Lan *,int,int,int,unsigned char *);
unsigned lan_test_visual_ack(Lan *,int,int);
unsigned lan_test_visual_pump(Lan *,double);
size_t lan_test_sent(Lan *,unsigned char *);
void lan_test_guest(Lan *,Lan *,int);
size_t lan_test_to(Lan *,int,unsigned char *);
static void visuals(void) {
    Lan *host=lan_create(),*guest=lan_create();
    unsigned char b[LAN_PACKET+1],first[LAN_PACKET],second[LAN_PACKET],ack[LAN_PACKET],old[LAN_PACKET],from[4]={127,0,0,1};
    LanVisual v={.car=0x1234,.kit=2,.rim=0x6789,.rim_style=3,.paint={42,43,44,45},
        .vinyl={{1,2,3,4},{5,6,7,8},{9,10,11,12},{13,14,15,16}}},got;
    lan_test_lobby(host,guest);
    v.hood=1;v.widebody=3;v.carbon=8;v.body_rgb=0x1234567;
    for(int k=0;k<11;k++)v.parts[k]=(uint32_t)(101+k);
    for(int k=0;k<7;k++)v.decal_model[k]=(uint32_t)(201+k);
    for(int k=0;k<56;k++){v.decal_texture[k]=(uint32_t)(301+k);v.decal_colour[k]=(uint32_t)(401+k);}
    assert(lan_set_visual(guest,&v));
    assert(lan_test_visual_pump(guest,1)==LAN_VISUAL_CHUNKS); /* initial send */
    assert(!lan_test_visual_pump(guest,1.1));
    assert(lan_test_visual_pump(guest,1.3)==LAN_VISUAL_CHUNKS); /* lost fragments retry */
    size_t n0=lan_test_visual_packet(guest,0,1,0,first),n1=lan_test_visual_packet(guest,0,1,LAN_VISUAL_CHUNKS-1,second);
    assert(n0==126 && n1==30+LAN_VISUAL_BYTES-(LAN_VISUAL_CHUNKS-1)*LAN_VISUAL_CHUNK && n0<=512 && n1<=512);
    size_t n=lan_test_packet(guest,b);lan_receive(host,b,n,from,1234,1);
    assert(!lan_visual(host,1,&got));
    /* Split; lose the first chunk; last arrives first and is repeated. */
    lan_receive(host,second,n1,from,1234,1);lan_receive(host,second,n1,from,1234,1);
    assert(!lan_visual(host,1,&got));
    for(size_t cut=0;cut<n0;cut++)lan_receive(host,first,cut,from,1234,1);
    memcpy(b,first,n0);b[n0]=0;lan_receive(host,b,n0+1,from,1234,1);
    assert(!lan_visual(host,1,&got));
    for(int c=1;c<LAN_VISUAL_CHUNKS-1;c++){n=lan_test_visual_packet(guest,0,1,c,b);lan_receive(host,b,n,from,1234,1);}
    lan_receive(host,first,n0,from,1234,1);
    assert(lan_visual(host,1,&got) && !memcmp(&v,&got,sizeof v));
    n=lan_test_sent(host,ack);lan_receive(guest,ack,n,from,1234,1);
    assert(lan_test_visual_ack(guest,0,1)==1);
    /* Lost ACK: re-send a completed chunk and get another ACK. */
    lan_receive(host,second,n1,from,1234,2);n=lan_test_sent(host,ack);
    lan_receive(guest,ack,n,from,1234,2);lan_receive(guest,ack,n,from,1234,2);
    for(int c=1;c<LAN_VISUAL_CHUNKS-1;c++) {
        n=lan_test_visual_packet(guest,0,1,c,b);lan_receive(host,b,n,from,1234,2);
        n=lan_test_sent(host,ack);lan_receive(guest,ack,n,from,1234,2);
    }
    assert(lan_test_visual_ack(guest,0,1)==(1u<<LAN_VISUAL_CHUNKS)-1);
    assert(!lan_test_visual_pump(guest,2));
    /* Unchanged local state has the same revision and exact wire bytes. */
    assert(lan_set_visual(guest,&v));n=lan_test_visual_packet(guest,0,1,0,b);
    assert(n==n0 && !memcmp(b,first,n));memcpy(old,first,n0);
    /* In-room edit announces its revision before the replacement is complete. */
    v.paint[0]=77;assert(lan_set_visual(guest,&v));n=lan_test_packet(guest,b);
    lan_receive(host,b,n,from,1234,3);assert(!lan_visual(host,1,&got));
    n0=lan_test_visual_packet(guest,0,1,0,first);n1=lan_test_visual_packet(guest,0,1,LAN_VISUAL_CHUNKS-1,second);
    lan_receive(host,first,n0,from,1234,3);lan_receive(host,old,n0,from,1234,3);
    for(int c=1;c<LAN_VISUAL_CHUNKS-1;c++){n=lan_test_visual_packet(guest,0,1,c,b);lan_receive(host,b,n,from,1234,3);}
    assert(!lan_visual(host,1,&got));
    /* Impossible total length and checksum damage refuse the whole document. */
    memcpy(b,second,n1);b[27]=0xff;b[28]=0xff;lan_receive(host,b,n1,from,1234,3);
    assert(!lan_visual(host,1,&got));
    memcpy(b,second,n1);b[40]^=1;lan_receive(host,b,n1,from,1234,3);
    assert(!lan_visual(host,1,&got));
    for(int c=1;c<LAN_VISUAL_CHUNKS-1;c++){n=lan_test_visual_packet(guest,0,1,c,b);lan_receive(host,b,n,from,1234,3);}
    lan_receive(host,second,n1,from,1234,3);lan_receive(host,first,n0,from,1234,3);
    assert(lan_visual(host,1,&got) && !memcmp(&v,&got,sizeof v));
    /* Host relay to another guest, followed by a byte-identical return trip. */
    Lan *third=lan_create();lan_test_guest(host,third,2);
    n=lan_test_to(host,2,b);lan_receive(third,b,n,from,1234,4);
    for(int c=LAN_VISUAL_CHUNKS-1;c>=0;c--){n=lan_test_visual_packet(host,2,1,c,b);lan_receive(third,b,n,from,1234,4);}
    assert(lan_visual(third,1,&got) && !memcmp(&v,&got,sizeof v));
    assert(lan_set_visual(third,&got));
    unsigned char third_addr[4]={127,0,0,2};
    for(int c=0;c<LAN_VISUAL_CHUNKS;c++){n=lan_test_visual_packet(third,0,2,c,b);lan_receive(host,b,n,third_addr,1234,4);}
    assert(lan_visual(host,2,&got) && !memcmp(&v,&got,sizeof v));
    /* A player leaves halfway: stored partial data and stale relays are unusable. */
    v.kit=3;assert(lan_set_visual(guest,&v));
    n=lan_test_packet(host,b);lan_receive(guest,b,n,from,1234,5);
    n=lan_test_visual_packet(guest,0,1,0,b);lan_receive(host,b,n,from,1234,5);
    assert(!lan_visual(host,1,&got));
    uint32_t identity=lan_player_id(host,1);assert(lan_kick(host,1,identity));
    n=lan_test_visual_packet(guest,0,1,1,b);lan_receive(host,b,n,from,1234,5);
    assert(!lan_visual(host,1,&got));
    n=lan_test_to(host,2,b);lan_receive(third,b,n,from,1234,5);assert(!lan_visual(third,1,&got));
    /* Range-valid but absent local part values are still refused before assembly. */
    static GarageCatalog catalog;memset(&catalog,0,sizeof catalog);
    for(int k=0;k<GARAGE_SLOTS;k++){catalog.menu[k].count=1;catalog.menu[k].options[0].value=0;}
    LanVisual plain={.car=1};assert(lan_visual_parts_valid(&plain,&catalog));
    plain.parts[N2_PART_FRONT]=2;assert(lan_visual_valid(&plain) && !lan_visual_parts_valid(&plain,&catalog));
    plain.parts[N2_PART_FRONT]=UINT32_MAX;assert(!lan_set_visual(third,&plain));
    plain.parts[N2_PART_FRONT]=0;plain.hood=1;assert(!lan_visual_parts_valid(&plain,&catalog));
    CdPaint paint_parts[3]={{.key=1,.group=CD_PAINT_GLOSS},{.key=2,.group=CD_PAINT_VINYL},{.key=3,.group=CD_PAINT_RIM}};
    assert(lan_visual_paint(paint_parts,3,1,0) && !lan_visual_paint(paint_parts,3,2,0));
    assert(!lan_visual_paint(paint_parts,3,77,4) && !lan_visual_paint(paint_parts,3,3,4));
    CdVinylPart vinyl_parts[1]={{.key=5}};
    assert(lan_visual_vinyl_part(vinyl_parts,1,5)==0 && lan_visual_vinyl_part(vinyl_parts,1,6)<0);
    lan_destroy(host);lan_destroy(guest);lan_destroy(third);
    /* Appearance never gates the race: an incomplete current revision stays plain. */
    host=lan_create();guest=lan_create();lan_test_lobby(host,guest);
    assert(lan_set_visual(guest,&v));lan_set_ready(guest,1);
    n=lan_test_packet(guest,b);lan_receive(host,b,n,from,1234,6);
    n=lan_test_visual_packet(guest,0,1,0,b);lan_receive(host,b,n,from,1234,6);
    assert(!lan_visual(host,1,&got));
    assert(lan_start(host,lan_race(host)) && lan_state(host)==LAN_LOADING);
    assert(!lan_visual(host,1,&got));
    lan_destroy(host);lan_destroy(guest);
}
static void events(void) {
    Lan *host = lan_create(), *guest = lan_create();
    const unsigned char from[4] = {127,0,0,1};
    unsigned char b[LAN_PACKET], old[LAN_PACKET], stale[LAN_PACKET];
    lan_test_lobby(host, guest);
    lan_set_ready(host, 1); lan_set_ready(guest, 1);
    size_t before = lan_test_packet(guest, stale);
    lan_receive(host, stale, before, from, 1234, 1);
    assert(lan_player(host, 1)->ready);
    size_t previous = lan_test_packet(host, old);
    uint32_t identity = lan_player_id(host, 1);
    LanRace race = *lan_race(host); race.event = 4242; race.laps = 5; race.reverse = 1;
    assert(!lan_set_race(guest, &race));
    assert(lan_race(guest)->event == 4142 && lan_player(guest, 1)->ready);
    assert(lan_set_race(host, &race));
    assert(!lan_player(host, 1)->ready && lan_player(host, 0)->ready);
    assert(lan_state(host) == LAN_LOBBY && lan_start_in(host, -1) < 0);
    assert(lan_player_id(host, 1) == identity && !strcmp(lan_player(host, 1)->car, "GOLF"));
    lan_receive(host, stale, before, from, 1234, 2);
    assert(!lan_player(host, 1)->ready); /* old Ready cannot undo the edit */
    size_t n = lan_test_packet(host, b);
    for (size_t cut = 0; cut < n; cut++) lan_receive(guest, b, cut, from, 1234, 2);
    assert(lan_race(guest)->event == 4142);
    lan_receive(guest, b, n, from, 1234, 2);
    assert(lan_race(guest)->event == 4242 && lan_race(guest)->laps == 5 && lan_race(guest)->reverse);
    assert(!lan_player(guest, 1)->ready && lan_state(guest) == LAN_LOBBY && lan_start_in(guest, -1) < 0);
    lan_receive(guest, old, previous, from, 1234, 3);
    lan_receive(guest, b, n, from, 1234, 3);
    assert(lan_race(guest)->event == 4242 && !lan_player(guest, 1)->ready);
    lan_set_ready(guest, 1); n = lan_test_packet(guest, b);
    lan_receive(host, b, n, from, 1234, 4); assert(lan_player(host, 1)->ready);
    race = *lan_race(host); race.laps = 0;
    assert(!lan_set_race(host, &race) && lan_player(host, 1)->ready);
    race = *lan_race(host); race.reverse = 2; assert(!lan_set_race(host, &race));
    assert(lan_set_race(host, lan_race(host)) && lan_player(host, 1)->ready); /* unchanged Apply */
    race = *lan_race(host); race.reverse = 0;
    assert(lan_set_race(host, &race) && !lan_player(host, 1)->ready); /* direction alone */
    n = lan_test_packet(host, b); lan_receive(guest, b, n, from, 1234, 4);
    assert(!lan_race(guest)->reverse && !lan_player(guest, 1)->ready);
    lan_set_ready(guest, 1); n = lan_test_packet(guest, b); lan_receive(host, b, n, from, 1234, 4);
    assert(lan_player(host, 1)->ready);
    race = *lan_race(host); race.laps = 6; assert(lan_set_race(host, &race));
    assert(!lan_player(host, 1)->ready); /* laps alone */
    assert(lan_start(host, lan_race(host)) && lan_start_in(host, -1) == 10);
    race.laps = 7; assert(!lan_set_race(host, &race) && lan_race(host)->laps == 6);
    assert(!lan_set_race(guest, &race));
    n = lan_test_packet(host, b); lan_receive(guest, b, n, from, 1234, 5);
    assert(lan_start_in(guest, 5) == 10);
    lan_destroy(host); lan_destroy(guest);
}
static void effects(void) {
    for(unsigned mask=0;mask<16;mask++) {
        unsigned flags=lan_tyre_flags(mask);
        assert(lan_tyre_mask(flags)==((mask&3?3u:0)|(mask&12?12u:0)));
    }
    Lan *host=lan_create(), *client=lan_create();
    const unsigned char from[4]={127,0,0,1};
    unsigned char b[LAN_PACKET], saved[LAN_PACKET];
    uint32_t seen=0;
    LanPose p=at(10,20), sample;
    lan_test_pair(host,client);
    assert(!lan_bottle_flags(0,0) && !lan_bottle_flags(0,1));
    assert(lan_bottle_flags(1,0)==LAN_NITROUS);
    p.revs=255; p.load=127; p.flags=LAN_BRAKE|lan_bottle_flags(1,1)|LAN_LIGHTS|LAN_SLIDING|LAN_PURGING|LAN_SMOKE_FRONT|LAN_SMOKE_REAR;
    p.flame_count=1; p.flame_strength=.75f; p.purge_key=0x12345678u;
    lan_pose(client,&p);
    size_t n=lan_test_packet(client,b);
    assert(n==131 && b[4]==LAN_PROTOCOL);
    lan_receive(host,b,n,from,1234,1);
    const LanPlayer *remote=lan_player(host,1);
    assert(lan_sample(remote,10,60,&sample));
    assert(sample.revs==255 && sample.load==127 && sample.flags==p.flags);
    assert(lan_bottle_at(remote,10,60)==(LAN_NITROUS|LAN_NITROUS_STRONG));
    assert(!lan_bottle_at(remote,9,60) && !lan_bottle_at(remote,26,60));
    assert(lan_bottle_at(remote,25,60)==lan_bottle_flags(1,1));
    LanPlayer copy=*remote;
    copy.finished=1;assert(!lan_bottle_at(&copy,10,60));
    copy=*remote;copy.quit=1;assert(!lan_bottle_at(&copy,10,60));
    copy=*remote;copy.failed=LAN_FAIL_ENGINE;assert(!lan_bottle_at(&copy,10,60));
    copy=*remote;copy.present=0;assert(!lan_bottle_at(&copy,10,60));
    copy=*remote;copy.has_pose=0;assert(!lan_bottle_at(&copy,10,60));
    copy=*remote;copy.pose.tick=12;copy.pose.flags=LAN_NITROUS;
    assert(lan_bottle_at(&copy,11,60)==lan_bottle_flags(1,1));
    assert(lan_bottle_at(&copy,12,60)==LAN_NITROUS);
    copy.pose.flags=LAN_PURGING;assert(!lan_bottle_at(&copy,12,60));
    assert(sample.purge_key==p.purge_key && sample.flame_count==1 && sample.flame_strength==.75f);
    assert(lan_flame(&sample,&seen)==.75f && lan_flame(&sample,&seen)==0);
    /* The event packet is lost; its count and strength persist in the next pose. */
    p.tick=11; p.flame_count=2; p.flame_strength=.5f; lan_pose(client,&p);
    p.tick=12; lan_pose(client,&p); n=lan_test_packet(client,b);
    lan_receive(host,b,n,from,1234,2);
    assert(lan_flame(&remote->pose,&seen)==.5f);
    lan_receive(host,b,n,from,1234,3); assert(lan_flame(&remote->pose,&seen)==0);
    memcpy(saved,b,n);
    p.tick=13; p.revs=0; p.load=255; lan_pose(client,&p); n=lan_test_packet(client,b);
    lan_receive(host,b,n,from,1234,4);
    lan_receive(host,saved,n,from,1234,5);
    assert(remote->pose.tick==13 && remote->pose.revs==0 && remote->pose.load==255);
    /* Bad duration, flags and truncation must leave the accepted pose intact. */
    const uint32_t bad[]={0xbf000000u,0x3f800001u,0x7fc00000u,0x7f800000u};
    p.tick=14; lan_pose(client,&p); n=lan_test_packet(client,saved);
    for(int k=0;k<4;k++) {
        memcpy(b,saved,n);
        for(int j=0;j<4;j++)b[123+j]=(unsigned char)(bad[k]>>(8*j));
        lan_receive(host,b,n,from,1234,6); assert(remote->pose.tick==13);
    }
    memcpy(b,saved,n); b[116]=128;
    lan_receive(host,b,n,from,1234,6); assert(remote->pose.tick==13);
    for(size_t cut=66;cut<n;cut++) { lan_receive(host,saved,cut,from,1234,6); assert(remote->pose.tick==13); }
    /* Each axle combination survives the actual pose reader independently. */
    for(unsigned mask=0;mask<16;mask++) {
        p.tick=20+mask; p.flags=(uint8_t)lan_tyre_flags(mask);
        lan_pose(client,&p); n=lan_test_packet(client,b);
        lan_receive(host,b,n,from,1234,6);
        assert(remote->pose.tick==p.tick && remote->pose.flags==p.flags);
    }
    /* Host snapshots relay the same fields, including a full six-car snapshot. */
    lan_set_score(client, 12345); n=lan_test_packet(client,b);
    lan_receive(host,b,n,from,1234,7); assert(lan_player(host,1)->score==12345);
    memcpy(saved,b,n);
    uint32_t bad_score = LAN_SCORE_MAX+1;
    for(int k=0;k<4;k++)b[67+k]=(unsigned char)(bad_score>>(8*k));
    lan_receive(host,b,n,from,1234,7); assert(lan_player(host,1)->score==12345);
    lan_set_score(client, 100); n=lan_test_packet(client,b);
    lan_receive(host,b,n,from,1234,7); assert(lan_player(host,1)->score==12345);
    lan_set_score(client, 20000); lan_finished(client, 90); n=lan_test_packet(client,b);
    lan_receive(host,b,n,from,1234,7); assert(lan_player(host,1)->score==20000 && lan_player(host,1)->finished);
    lan_receive(host,saved,n,from,1234,7); assert(lan_player(host,1)->score==20000 && lan_player(host,1)->finished);
    lan_set_score(host, LAN_SCORE_MAX); lan_set_score(host, LAN_SCORE_MAX+1);
    assert(lan_player(host,0)->score==LAN_SCORE_MAX);
    p.tick=20; p.flags|=lan_bottle_flags(1,1); lan_pose(host,&p); n=lan_test_packet(host,b);
    lan_receive(client,b,n,from,1234,7);
    assert(lan_player(client,0)->score==LAN_SCORE_MAX);
    assert(lan_bottle_at(lan_player(client,0),20,60)==lan_bottle_flags(1,1));
    assert(lan_player(client,0)->pose.flame_strength==.5f && lan_player(client,0)->pose.purge_key==p.purge_key);
    n=lan_test_full_packet(host,b); assert(n==726 && n<=sizeof b);
    lan_receive(client,b,n,from,1234,8);
    for(int k=0;k<LAN_PLAYERS;k++)assert(lan_player(client,k)->pose.revs==p.revs && lan_player(client,k)->pose.purge_key==p.purge_key);
    lan_finished(host, 100); lan_set_score(host, 5); assert(lan_player(host,0)->score==LAN_SCORE_MAX);
    assert(lan_score_after(0, 100, 0, 200) && !lan_score_after(0, 200, 0, 100));
    assert(!lan_score_after(0, 100, 0, 100) && lan_score_after(2, 200, 0, 100));
    seen=UINT32_MAX; p.flame_count=0; assert(lan_flame(&p,&seen)==.5f && seen==0);
    p.flame_count=UINT32_MAX; assert(lan_flame(&p,&seen)==0);
    lan_destroy(host); lan_destroy(client);
}
void lan_test_joining(Lan *, Lan *);
void lan_test_fill(Lan *);
size_t lan_test_sent(Lan *, unsigned char *);
static void passwords(void) {
    Lan *a=lan_create(),*b=lan_create();unsigned char packet[LAN_PACKET+1],from[4]={127,0,0,1};
    lan_test_joining(a,b);
    assert(!lan_set_password(a,"ab") && !lan_set_password(a,"1234567890123") && !lan_set_password(a,"bad\n"));
    assert(lan_set_password(a,"a %/secret"));
    size_t n=lan_test_packet(b,packet);assert(n==79 && packet[5]==8 && packet[4]==LAN_PROTOCOL);
    lan_receive(a,packet,n,from,1234,1);assert(!lan_player(a,1));
    unsigned char reply[LAN_PACKET];size_t rn=lan_test_sent(a,reply);
    assert(rn==15 && reply[14]==LAN_WHY_PASSWORD);
    lan_receive(b,reply,rn,from,1234,1);assert(lan_why(b)==LAN_WHY_PASSWORD);
    lan_test_joining(a,b);assert(lan_set_password(a,"a %/secret"));n=lan_test_packet(b,packet);
    memcpy(packet+n-LAN_PASSWORD,"a %/secret",11);
    for(size_t cut=0;cut<n;cut++){lan_receive(a,packet,cut,from,1234,2);assert(!lan_player(a,1));}
    packet[n]=1;lan_receive(a,packet,n+1,from,1234,2);assert(!lan_player(a,1));
    unsigned char saved=packet[n-LAN_PASSWORD];packet[n-LAN_PASSWORD]=31;
    lan_receive(a,packet,n,from,1234,2);assert(!lan_player(a,1));packet[n-LAN_PASSWORD]=saved;
    lan_receive(a,packet,n,from,1234,2);assert(lan_player(a,1));
    assert(!lan_set_password(a,"other"));
    unsigned char ask[LAN_DISCOVERY_BYTES]={'O','U','G','2',LAN_PROTOCOL,1};
    lan_receive(a,ask,sizeof ask,from,1234,2);rn=lan_test_sent(a,reply);
    assert(rn==51 && (reply[27]&2)); /* only the lock flag, never the password */
    for(size_t k=0;k+10<=rn;k++)assert(memcmp(reply+k,"a %/secret",10));
    n=lan_test_packet(a,packet);lan_receive(b,packet,n,from,1234,3);assert(lan_state(b)==LAN_LOBBY);
    lan_destroy(a);lan_destroy(b);
    a=lan_create();b=lan_create();lan_test_joining(a,b);assert(lan_set_password(a,"abcdefghijkl"));
    n=lan_test_packet(b,packet);memcpy(packet+n-LAN_PASSWORD,"abcdefghijkl",LAN_PASSWORD);
    lan_test_fill(a);lan_receive(a,packet,n,from,1234,5);rn=lan_test_sent(a,reply);
    assert(rn==15 && reply[14]==LAN_WHY_FULL);
    lan_receive(b,reply,rn,from,1234,5);assert(lan_why(b)==LAN_WHY_FULL);
    lan_receive(a,ask,sizeof ask,from,1234,5);rn=lan_test_sent(a,reply);assert(rn==51 && !(reply[27]&1) && (reply[27]&2));
    lan_destroy(a);lan_destroy(b);
}
void lan_test_clock(Lan *, double);
size_t lan_test_chat_packet(Lan *, int, unsigned char *);
void lan_test_guest(Lan *, Lan *, int);
size_t lan_test_to(Lan *, int, unsigned char *);
static void chat_deliver(Lan *a, Lan *b, int slot, double time) {
    unsigned char packet[LAN_PACKET],ack[LAN_PACKET],host[4]={127,0,0,1},peer[4]={127,0,0,(unsigned char)slot};
    size_t n=lan_test_chat_packet(a,slot,packet);assert(n==197);
    int count=lan_chat_count(b);lan_receive(b,packet,n,host,1234,time);
    assert(lan_chat_count(b)==count+1);
    size_t an=lan_test_sent(b,ack);assert(an==19);
    lan_receive(b,packet,n,host,1234,time);assert(lan_chat_count(b)==count+1);
    lan_receive(a,ack,an,peer,1234,time);
}
static void chat(void) {
    Lan *a=lan_create(),*b=lan_create(),*c=lan_create();unsigned char packet[LAN_PACKET+1],saved[LAN_PACKET],ack[LAN_PACKET];
    unsigned char host[4]={127,0,0,1},third[4]={127,0,0,2};
    lan_test_lobby(a,b);lan_test_guest(a,c,2);
    size_t n=lan_test_to(a,1,packet);lan_receive(b,packet,n,host,1234,1);
    n=lan_test_to(a,2,packet);lan_receive(c,packet,n,host,1234,1);
    lan_test_clock(b,1);lan_test_clock(a,1);lan_test_clock(c,1);
    char long_text[LAN_CHAT+1];memset(long_text,'x',sizeof long_text);long_text[LAN_CHAT]=0;
    assert(!lan_chat_send(b,-1,long_text) && !lan_chat_send(b,-1,"bad\n") && !lan_chat_send(b,-1,"\177") && !lan_chat_send(b,-1,""));
    assert(lan_chat_send(b,-1,"first %s /room ^$~") && !lan_chat_send(b,-1,"busy"));
    n=lan_test_chat_packet(b,0,packet);assert(n==184 && packet[5]==9);memcpy(saved,packet,n);
    for(size_t cut=0;cut<n;cut++){lan_receive(a,packet,cut,host,1234,1);assert(!lan_chat_count(a));}
    packet[n]=1;lan_receive(a,packet,n+1,host,1234,1);assert(!lan_chat_count(a));
    packet[23]=31;lan_receive(a,packet,n,host,1234,1);assert(!lan_chat_count(a));memcpy(packet,saved,n);
    packet[n-1]='x';lan_receive(a,packet,n,host,1234,1);assert(!lan_chat_count(a));memcpy(packet,saved,n);
    lan_receive(a,packet,n,third,1234,1);assert(!lan_chat_count(a)); /* source alone is insufficient */
    lan_receive(a,packet,513,host,1234,1);assert(!lan_chat_count(a));
    lan_receive(a,packet,n,host,1234,1);assert(lan_chat_count(a)==1);
    size_t an=lan_test_sent(a,ack);assert(an==19 && ack[18]);
    lan_receive(a,packet,n,host,1234,1.1);assert(lan_chat_count(a)==1); /* lost ACK */
    lan_receive(b,ack,an,host,1234,1);chat_deliver(a,b,1,1);chat_deliver(a,c,2,1);
    assert(!strcmp(lan_chat_line(b,0)->text,"first %s /room ^$~"));
    assert(!lan_chat_send(b,-1,"too soon"));lan_test_clock(b,2);assert(lan_chat_send(b,-1,"second"));
    n=lan_test_chat_packet(b,0,packet);packet[14]++;lan_receive(a,packet,n,host,1234,2);assert(lan_chat_count(a)==1); /* out of order */
    packet[14]--;lan_receive(a,packet,n,host,1234,1.1);assert(lan_chat_count(a)==1); /* host rate limit */
    lan_receive(a,packet,n,host,1234,2);assert(lan_chat_count(a)==2);
    an=lan_test_sent(a,ack);lan_receive(b,ack,an,host,1234,2);chat_deliver(a,b,1,2);chat_deliver(a,c,2,2);
    assert(!strcmp(lan_chat_line(c,1)->text,"second"));
    /* Private messages reach just sender and target, through the same ordered queues. */
    lan_test_clock(b,3);assert(lan_chat_private(b,2,lan_roster(b),"private"));
    n=lan_test_chat_packet(b,0,packet);lan_receive(a,packet,n,host,1234,3);assert(lan_chat_count(a)==2);
    an=lan_test_sent(a,ack);lan_receive(b,ack,an,host,1234,3);chat_deliver(a,b,1,3);chat_deliver(a,c,2,3);
    assert(lan_chat_line(c,2)->target==2 && lan_chat_line(c,2)->sender==1);
    /* A stale recipient is refused and acknowledged; retry cannot retarget the line. */
    lan_test_clock(b,4);assert(lan_chat_private(b,2,lan_roster(b),"stale"));
    Lan *d=lan_create();lan_test_guest(a,d,3);
    n=lan_test_chat_packet(b,0,packet);lan_receive(a,packet,n,host,1234,4);
    an=lan_test_sent(a,ack);assert(!ack[18]);lan_receive(b,ack,an,host,1234,4);assert(lan_chat_failed(b));
    assert(lan_chat_count(a)==2 && !lan_test_chat_packet(a,2,packet));
    /* Bounded queues apply backpressure; no accepted broadcast is partly dropped. */
    for(int k=0;k<16;k++){lan_test_clock(a,5+k);assert(lan_chat_send(a,-1,"queued"));}
    lan_test_clock(a,25);assert(!lan_chat_send(a,-1,"full"));
    for(int k=0;k<16;k++){chat_deliver(a,b,1,25);chat_deliver(a,c,2,25);chat_deliver(a,d,3,25);}
    assert(lan_chat_send(a,-1,"space again"));
    /* Kicked source cannot inject or receive any more chat. */
    lan_test_clock(b,30);assert(lan_chat_send(b,-1,"removed"));n=lan_test_chat_packet(b,0,saved);
    assert(lan_kick(a,1,lan_player_id(a,1)));int before=lan_chat_count(a);
    lan_receive(a,saved,n,host,1234,30);assert(lan_chat_count(a)==before && !lan_test_chat_packet(a,1,packet));
    lan_destroy(a);lan_destroy(b);lan_destroy(c);lan_destroy(d);
    a=lan_create();b=lan_create();lan_test_lobby(a,b);lan_test_clock(a,1);
    long_text[LAN_CHAT-1]=0;assert(lan_chat_send(a,-1,long_text));
    n=lan_test_chat_packet(a,1,packet);assert(n==197);
    for(size_t cut=0;cut<n;cut++){lan_receive(b,packet,cut,host,1234,1);assert(!lan_chat_count(b));}
    packet[n]=1;lan_receive(b,packet,n+1,host,1234,1);assert(!lan_chat_count(b));
    packet[14]++;lan_receive(b,packet,n,host,1234,1);assert(!lan_chat_count(b));packet[14]--;
    packet[10]^=1;lan_receive(b,packet,n,host,1234,1);assert(!lan_chat_count(b));packet[10]^=1;
    chat_deliver(a,b,1,1);assert(strlen(lan_chat_line(b,0)->text)==160);
    lan_destroy(a);lan_destroy(b);
}
/* The race results table uses these comparators; run without opening sockets. */
static void result_order(void) {
    int keys[]={lan_result_key(0,0,1),lan_result_key(0,1,0),
        lan_result_key(1,0,0),lan_result_key(1,0,0)};
    double times[]={0,0,500,480};int order[]={0,1,2,3};
    for(int a=1;a<4;a++) {
        int v=order[a],b=a;
        while(b && lan_result_after(keys[order[b-1]],times[order[b-1]],0,keys[v],times[v],0)) {
            order[b]=order[b-1];b--;
        }
        order[b]=v;
    }
    assert(order[0]==3 && order[1]==2 && order[2]==1 && order[3]==0);
    assert(!lan_result_after(0,100,0,0,100,0));
}
/* Full-course admission/edit and failure transport, with real packet readers. */
static void drag_room(void) {
    Lan *a=lan_create(),*b=lan_create(),*c=lan_create(),*d=lan_create();
    unsigned char packet[LAN_PACKET],reply[LAN_PACKET],old[LAN_PACKET],from[4]={127,0,0,1};
    lan_test_lobby(a,b);lan_test_guest(a,c,2);lan_test_guest(a,d,3);
    lan_set_ready(a,1);lan_set_ready(b,1);
    LanRace before=*lan_race(a),short_course={.event=4402,.laps=1};
    assert(!lan_set_race(a,&short_course));
    assert(!memcmp(&before,lan_race(a),sizeof before) && lan_player(a,0)->ready);
    assert(lan_set_race(a,&(LanRace){.event=4201,.laps=1}));
    lan_destroy(a);lan_destroy(b);lan_destroy(c);lan_destroy(d);
    a=lan_create();b=lan_create();c=lan_create();d=lan_create();
    lan_test_joining(a,b);assert(lan_set_race(a,&short_course));
    lan_test_guest(a,c,2);lan_test_guest(a,d,3); /* three occupants, vacant slot 1 */
    size_t n=lan_test_packet(b,packet);lan_receive(a,packet,n,from,1234,1);
    size_t rn=lan_test_sent(a,reply);assert(rn==15 && reply[14]==LAN_WHY_FULL && !lan_player(a,1));
    unsigned char ask[LAN_DISCOVERY_BYTES]={'O','U','G','2',LAN_PROTOCOL,1};
    lan_receive(a,ask,sizeof ask,from,1234,1);rn=lan_test_sent(a,reply);
    assert(rn==51 && !(reply[27]&1) && reply[26]==3);
    lan_destroy(a);lan_destroy(b);lan_destroy(c);lan_destroy(d);
    for(int reason=LAN_FAIL_ENGINE;reason<=LAN_FAIL_CRASH;reason++) {
        a=lan_create();b=lan_create();lan_test_pair(a,b);
        LanPose pose=at(10,20);lan_pose(b,&pose);
        n=lan_test_packet(b,old);lan_failure(b,reason);lan_failure(b,3-reason);
        lan_finished(b,20); /* a failed car cannot subsequently finish */
        n=lan_test_packet(b,packet);assert(packet[4]==LAN_PROTOCOL && (packet[18]&64));
        for(size_t cut=0;cut<n;cut++){lan_receive(a,packet,cut,from,1234,1);assert(!lan_player(a,1)->failed);}
        lan_receive(a,packet,n,from,1234,1);lan_receive(a,old,n,from,1234,2);
        lan_receive(a,packet,n,from,1234,3);
        assert(lan_player(a,1)->failed==reason && !lan_player(a,1)->finished && lan_player(a,1)->has_pose);
        /* A contradictory later finish cannot promote a latched DNF. */
        packet[18]=(packet[18] & ~(64|128)) | 8;
        lan_receive(a,packet,n,from,1234,3);assert(lan_player(a,1)->failed==reason);
        c=lan_create();lan_test_guest(a,c,2);
        n=lan_test_to(a,2,reply);lan_receive(c,reply,n,from,1234,3);
        assert(lan_player(c,1)->failed==reason && !lan_player(c,1)->finished);
        /* Third peer relays its failure before the host's own failure. */
        lan_failure(c,reason);n=lan_test_packet(c,reply);
        unsigned char third[4]={127,0,0,2};lan_receive(a,reply,n,third,1234,3);
        assert(lan_player(a,2)->failed==reason);
        lan_update(a,0);assert(lan_state(a)==LAN_RACE);
        n=lan_test_packet(a,reply);lan_receive(b,reply,n,from,1234,3);
        assert(lan_player(b,1)->failed==reason); /* own state is retained */
        lan_failure(a,reason);n=lan_test_packet(a,packet);
        lan_receive(b,packet,n,from,1234,4);assert(lan_player(b,0)->failed==reason);
        packet[37]=1|128; /* crash bit without failure bit is malformed */
        lan_receive(b,packet,n,from,1234,5);assert(lan_player(b,0)->failed==reason);
        lan_update(a,0);assert(lan_state(a)==LAN_RESULTS);
        lan_lobby(a);n=lan_test_packet(a,packet);lan_receive(b,packet,n,from,1234,6);
        assert(!lan_player(a,0)->failed && !lan_player(b,1)->failed);
        lan_destroy(a);lan_destroy(b);lan_destroy(c);
    }
}
/* Six-owner relay checks use the real readers without sockets. */
static void url_room(void) {
    Lan *p[LAN_PLAYERS];unsigned char b[LAN_PACKET],from[4]={127,0,0,1};
    for(int k=0;k<LAN_PLAYERS;k++)p[k]=lan_create();
    lan_test_lobby(p[0],p[1]);
    assert(lan_set_race(p[0],&(LanRace){.event=4701,.kind=N2_RACE_URL,.laps=2}));
    for(int k=2;k<LAN_PLAYERS;k++)lan_test_guest(p[0],p[k],k);
    LanRace before=*lan_race(p[0]);
    assert(!lan_set_race(p[0],&(LanRace){.event=4142,.kind=N2_RACE_CIRCUIT,.laps=2}));
    assert(!memcmp(&before,lan_race(p[0]),sizeof before));
    for(int k=1;k<LAN_PLAYERS;k++) {
        size_t n=lan_test_to(p[0],k,b);lan_receive(p[k],b,n,from,1234,1);
        assert(lan_capacity(lan_race(p[k])->event,lan_race(p[k])->kind)==6);
    }
    for(int owner=0;owner<LAN_PLAYERS;owner++) {
        LanVisual v={.car=(uint32_t)(100+owner)};assert(lan_set_visual(p[owner],&v));
        if(owner) {
            size_t n=lan_test_packet(p[owner],b);unsigned char peer[4]={127,0,0,(unsigned char)owner};
            lan_receive(p[0],b,n,peer,1234,2);
            for(int c=0;c<LAN_VISUAL_CHUNKS;c++) {
                n=lan_test_visual_packet(p[owner],0,owner,c,b);lan_receive(p[0],b,n,peer,1234,2);
            }
        }
        for(int dest=1;dest<LAN_PLAYERS;dest++)if(dest!=owner) {
            size_t n=lan_test_to(p[0],dest,b);lan_receive(p[dest],b,n,from,1234,2);
            for(int c=0;c<LAN_VISUAL_CHUNKS;c++) {
                n=lan_test_visual_packet(p[0],dest,owner,c,b);lan_receive(p[dest],b,n,from,1234,2);
            }
        }
        for(int dest=0;dest<LAN_PLAYERS;dest++) {
            LanVisual got;assert(lan_visual(p[dest],owner,&got) && !memcmp(&got,&v,sizeof v));
        }
    }
    for(int sender=0;sender<LAN_PLAYERS;sender++) {
        lan_test_clock(p[sender],10+sender);assert(lan_chat_send(p[sender],-1,"six people"));
        if(sender) {
            size_t n=lan_test_chat_packet(p[sender],0,b);unsigned char peer[4]={127,0,0,(unsigned char)sender};
            assert(n==184);lan_receive(p[0],b,n,peer,1234,10+sender);
            n=lan_test_sent(p[0],b);lan_receive(p[sender],b,n,from,1234,10+sender);
        }
        for(int dest=1;dest<LAN_PLAYERS;dest++)chat_deliver(p[0],p[dest],dest,10+sender);
    }
    for(int k=0;k<LAN_PLAYERS;k++)assert(lan_chat_count(p[k])==6);
    lan_test_clock(p[1],20);assert(lan_chat_private(p[1],5,lan_roster(p[1]),"private to sixth"));
    size_t n=lan_test_chat_packet(p[1],0,b);lan_receive(p[0],b,n,from,1234,20);
    n=lan_test_sent(p[0],b);lan_receive(p[1],b,n,from,1234,20);
    chat_deliver(p[0],p[1],1,20);chat_deliver(p[0],p[5],5,20);
    for(int k=0;k<LAN_PLAYERS;k++)assert(lan_chat_count(p[k])==(k==1 || k==5?7:6));
    assert(lan_kick(p[0],5,lan_player_id(p[0],5)) && !lan_player(p[0],5));
    assert(!lan_set_race(p[0],&(LanRace){.event=4142,.kind=N2_RACE_CIRCUIT,.laps=2}));
    assert(lan_kick(p[0],4,lan_player_id(p[0],4)));
    assert(lan_set_race(p[0],&(LanRace){.event=4142,.kind=N2_RACE_CIRCUIT,.laps=2}));
    for(int k=0;k<LAN_PLAYERS;k++)lan_destroy(p[k]);
}
/* Owner-run only: six people on URL, then downhill in the retained room. */
static void socket_modes(void) {
    LanGame game; int active=LAN_PLAYERS;
    for(int k=0;k<LAN_PLAYERS;k++)all[k]=lan_create();
    count=LAN_PLAYERS;assert(lan_host(all[0],"Host","GOLF",0));
    assert(lan_set_race(all[0],&(LanRace){.event=4701,.kind=N2_RACE_URL,.laps=10}));
    for(int k=1;k<LAN_PLAYERS;k++)assert(lan_search(all[k],lan_port(all[0])));
    run(.3);
    for(int k=1;k<LAN_PLAYERS;k++) {
        assert(lan_games(all[k],&game,1)==1 && game.race.event==4701 && game.race.laps==10);
        assert(lan_join(all[k],&game,"Guest","GOLF"));run(.3);
    }
    all[LAN_PLAYERS]=lan_create();count=LAN_PLAYERS+1;
    assert(lan_search(all[LAN_PLAYERS],lan_port(all[0])));run(.3);
    assert(lan_games(all[LAN_PLAYERS],&game,1)==1 && game.players==6 && !game.open);
    assert(lan_join(all[LAN_PLAYERS],&game,"Seventh","GOLF"));run(.3);
    assert(lan_state(all[LAN_PLAYERS])==LAN_LOST && lan_why(all[LAN_PLAYERS])==LAN_WHY_FULL);
    lan_leave(all[5]);run(.3);assert(!lan_player(all[0],5));
    assert(lan_search(all[5],lan_port(all[0])));run(.3);
    assert(lan_games(all[5],&game,1)==1 && game.open && game.players==5);
    assert(lan_join(all[5],&game,"Sixth","GOLF"));run(.3);assert(lan_slot(all[5])==5);
    for(int k=0;k<LAN_PLAYERS;k++) {
        LanVisual v={.car=(uint32_t)(100+k)};assert(lan_set_visual(all[k],&v));
        assert(lan_chat_send(all[k],-1,"six people"));
    }
    run(3);
    for(int k=0;k<LAN_PLAYERS;k++) {
        assert(lan_chat_count(all[k])==6);
        for(int j=0;j<LAN_PLAYERS;j++){LanVisual v;assert(lan_visual(all[k],j,&v) && v.car==(uint32_t)(100+j));}
    }
    for(int mode=0;mode<3;mode++) {
        if(mode==1) {
            assert(!lan_set_race(all[0],&(LanRace){.event=4174,.kind=N2_RACE_DRIFT,.laps=1}));
            lan_leave(all[4]);lan_leave(all[5]);run(.3);active=4;
        }
        LanRace race={.event=mode==2?4201:mode?4174:4701,.kind=mode==0?N2_RACE_URL:mode==1?N2_RACE_DRIFT:N2_RACE_DRAG,.laps=mode?1:10};
        assert(lan_set_race(all[0],&race));run(.3);
        for(int k=0;k<active;k++){lan_set_ready(all[k],1);run(.2);}
        assert(lan_start(all[0],&race));run(.3);
        LanTimedFixture timing;
        if(lan_replay_mode(race.kind)) { lan_fixture_host(&timing,all[0],race.kind,race.laps);run(.3); }
        for(int k=0;k<active;k++) {
            assert(lan_state(all[k])==LAN_LOADING && lan_race(all[k])->laps==race.laps);
            if(lan_replay_mode(race.kind))lan_fixture_loaded(&timing,all[k]);
            else lan_loaded(all[k]);
        }
        run(6);
        for(int k=0;k<active;k++)assert(lan_state(all[k])==LAN_RACE);
        uint32_t expected_score[LAN_PLAYERS]={0};
        /* Score winner finishes later; the two result policies must differ. */
        for(int k=0;k<active;k++) {
            if(mode!=1)lan_set_score(all[k],(unsigned)(k+1)*1000);
            if(mode==2 && k>=2)lan_failure(all[k],k==2?LAN_FAIL_ENGINE:LAN_FAIL_CRASH);
            else if(mode==1)expected_score[k]=lan_fixture_drift(&timing,all[k],(unsigned)(k+1)*100);
            else if(lan_replay_mode(race.kind))lan_fixture_finish(&timing,all[k],(unsigned)(k+1)*100);
            else lan_finished(all[k],(unsigned)(k+1)*100);
        }
        run(lan_replay_mode(race.kind)?12:.4);
        for(int k=0;k<active;k++) {
            assert(lan_state(all[k])==LAN_RESULTS);
            for(int j=0;j<active;j++) {
                const LanPlayer *p=lan_player(all[k],j);
                assert(p && p->score==(mode==1?expected_score[j]:(unsigned)(j+1)*1000));
                if(mode==2 && j>=2)assert(!p->finished && p->failed==(j==2?LAN_FAIL_ENGINE:LAN_FAIL_CRASH));
                else assert(p->finished && p->finish_tick==(unsigned)(j+1)*100);
            }
            const LanPlayer *first=lan_player(all[k],0),*last=lan_player(all[k],3);
            assert(lan_result_after(lan_result_key(last->finished,last->failed,0),last->finish_tick,0,0,first->finish_tick,0));
            assert(lan_score_after(0,first->score,0,last->score));
        }
        lan_lobby(all[0]);run(.3);
        for(int k=0;k<active;k++)assert(lan_state(all[k])==LAN_LOBBY && !lan_player(all[k],k)->finished);
    }
    assert(!lan_set_race(all[0],&(LanRace){.event=4402,.laps=1}));
    lan_leave(all[3]);run(.3);
    assert(lan_set_race(all[0],&(LanRace){.event=4402,.laps=1}));
    assert(lan_search(all[3],lan_port(all[0])));run(.3);
    assert(lan_games(all[3],&game,1)==1 && !game.open && game.players==3);
    assert(lan_join(all[3],&game,"Fourth","GOLF"));run(.3);
    assert(lan_state(all[3])==LAN_LOST && lan_why(all[3])==LAN_WHY_FULL);
    for(int k=0;k<3;k++)assert(!lan_player(all[k],3));
    for(int k=0;k<3;k++)lan_set_ready(all[k],1);
    run(.3);
    assert(lan_start(all[0],lan_race(all[0])));run(.3);
    for(int k=0;k<3;k++){assert(lan_state(all[k])==LAN_LOADING);lan_loaded(all[k]);}
    run(6);lan_failure(all[0],LAN_FAIL_CRASH);lan_failure(all[1],LAN_FAIL_ENGINE);lan_finished(all[2],200);
    run(.4);
    for(int k=0;k<3;k++)assert(lan_state(all[k])==LAN_RESULTS && lan_player(all[k],0)->failed==LAN_FAIL_CRASH &&
        lan_player(all[k],1)->failed==LAN_FAIL_ENGINE && lan_player(all[k],2)->finished);
    lan_lobby(all[0]);run(.3);lan_leave(all[1]);run(.3);
    assert(!lan_player(all[0],1) && lan_state(all[2])==LAN_LOBBY);
    for(int k=0;k<=LAN_PLAYERS;k++)lan_destroy(all[k]);
}
/* Exercise the public round adapter through the real wire readers, no sockets. */
static void outrun_deliver(Lan **p, int n, double t) {
    unsigned char b[LAN_PACKET],host[4]={127,0,0,1};
    for(int k=1;k<n;k++){
        int slot=lan_slot(p[k]);size_t bytes=lan_test_to(p[0],slot,b);
        assert(bytes<LAN_PACKET);lan_receive(p[k],b,bytes,host,1234,t);
    }
}
static void outrun_report(Lan **p, int n, double t) {
    unsigned char b[LAN_PACKET];
    for(int k=1;k<n;k++){
        unsigned char peer[4]={127,0,0,(unsigned char)lan_slot(p[k])};
        size_t bytes=lan_test_packet(p[k],b);lan_receive(p[0],b,bytes,peer,1234,t);
    }
}
static void outrun_ready(Lan **p,int n,double *t) {
    outrun_deliver(p,n,*t);
    for(int k=0;k<n;k++){
        assert(lan_state(p[k])==LAN_LOADING);
        uint32_t district=lan_outrun_load(p[k]);assert(district>=4091 && district<=4094);
        assert(!lan_outrun_load(p[k]));lan_loaded(p[k]);
    }
    outrun_report(p,n,*t);
    *t+=.1;lan_update(p[0],*t);assert(lan_state(p[0])==LAN_COUNTDOWN);
    for(int tick=0;tick<52;tick++){
        *t+=.1;outrun_report(p,n,*t);lan_update(p[0],*t);outrun_deliver(p,n,*t);
    }
    for(int k=0;k<n;k++)assert(lan_state(p[k])==LAN_RACE);
}
static void outrun_equal(Lan *a,Lan *b) {
    unsigned char x[LOR_STATE_BYTES],y[LOR_STATE_BYTES];
    assert(lan_outrun_write(lan_outrun_state(a),x,sizeof x));
    assert(lan_outrun_write(lan_outrun_state(b),y,sizeof y));
    assert(!memcmp(x,y,sizeof x));
}
static void outrun_transport(void) {
    Lan *p[4];for(int k=0;k<4;k++)p[k]=lan_create();
    lan_test_lobby(p[0],p[1]);lan_test_guest(p[0],p[2],2);lan_test_guest(p[0],p[3],3);
    LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.target=30,.minutes=2,.seed=77};
    double t=1;
    static const uint8_t targets[]={10,20,30,40,50,100,0},minutes[]={0,2,5,8,10};
    for(unsigned a=0;a<sizeof targets;a++)for(unsigned b=0;b<sizeof minutes;b++){
        race.target=targets[a];race.minutes=minutes[b];assert(lan_set_race(p[0],&race));
        outrun_deliver(p,4,t);
        for(int k=1;k<4;k++)assert(lan_race(p[k])->target==targets[a] && lan_race(p[k])->minutes==minutes[b]);
    }
    race.target=30;race.minutes=2;assert(lan_set_race(p[0],&race));
    outrun_deliver(p,4,t);
    for(int k=1;k<4;k++){
        assert(lan_race(p[k])->target==30 && lan_race(p[k])->minutes==2);
        lan_set_ready(p[k],1);
    }
    assert(!lan_outrun_units(p[1],1) && !lan_outrun_units(p[0],2));
    assert(lan_outrun_units(p[0],1));
    outrun_report(p,4,t);assert(lan_start(p[0],lan_race(p[0])));
    assert(!lan_outrun_units(p[0],0) && lan_outrun_state(p[0])->imperial==1);
    unsigned char old[LAN_PACKET],stale_loaded[LAN_PACKET],host[4]={127,0,0,1};
    lan_outrun_sample samples[LAN_PLAYERS]={0};
    for(int k=0;k<4;k++){samples[k].present=1;samples[k].position.x=k*400;}
    uint32_t previous=0;
    for(int round=1;round<=3;round++){
        outrun_ready(p,4,&t);
        const lan_outrun *s=lan_outrun_state(p[0]);assert(s->round==(unsigned)round && s->district!=previous);
        previous=s->district;
        for(int k=0;k<4;k++){LanPose pose=at(10,30);pose.pos[0]=k*400;lan_pose(p[k],&pose);}
        outrun_report(p,4,t);
        size_t stale=lan_test_packet(p[1],stale_loaded),bytes=lan_test_to(p[0],1,old);
        assert(lan_outrun_tick(p[0],samples)>0);
        assert(lan_state(p[0])==(round==3?LAN_RESULTS:LAN_LOADING));
        assert(lan_outrun_state(p[0])->points[0]==(unsigned)round*10);
        unsigned char full[LAN_PACKET];size_t full_bytes=lan_test_full_packet(p[0],full);
        assert(full_bytes<LAN_PACKET); /* even six fully populated player records */
        if(round==3)assert(full_bytes==1043);
        size_t latest=lan_test_to(p[0],1,full);if(round==3)assert(latest==913);
        for(size_t cut=0;cut<latest;cut++){
            lan_receive(p[1],full,cut,host,1234,t);
            assert(lan_outrun_state(p[1])->round==(unsigned)round);
        }
        outrun_deliver(p,4,t+.01); /* all intermediate datagrams may be lost */
        for(int k=1;k<4;k++)outrun_equal(p[0],p[k]);
        lan_receive(p[1],old,bytes,host,1234,t+.02); /* late old-round race */
        outrun_equal(p[0],p[1]);
        lan_receive(p[1],full,latest,host,1234,t+.03); /* duplicate latest, older envelope */
        outrun_equal(p[0],p[1]);
        if(round<3){
            lan_receive(p[0],stale_loaded,stale,host,1234,t+.02);
            assert(!lan_player(p[0],1)->loaded); /* previous district's report */
        }
        if(round==1){
            LanOutrunEvent events[LAN_OUTRUN_EVENTS];int resync;
            for(int k=0;k<4;k++){
                assert(lan_outrun_events(p[k],events,&resync)==5 && !resync);
                assert(events[4].kind==LOR_NEXT);
                assert(!lan_outrun_events(p[k],events,&resync) && !resync);
            }
        }
    }
    for(int k=0;k<4;k++){
        LanOutrunEvent events[LAN_OUTRUN_EVENTS];int resync;
        assert(lan_outrun_done(p[k]) && !lan_outrun_load(p[k]));
        assert(lan_outrun_events(p[k],events,&resync)==8 && resync);
        assert(!lan_outrun_events(p[k],events,&resync) && !resync);
    }
    for(int k=0;k<4;k++)lan_destroy(p[k]);

    /* Sparse slots, a mid-round leaver, no re-entry, and host departure. */
    p[0]=lan_create();p[1]=lan_create();p[2]=lan_create();
    lan_test_lobby(p[0],p[1]);lan_test_guest(p[0],p[2],5);race.target=100;
    assert(lan_set_race(p[0],&race));t=1;outrun_deliver(p,3,t);
    lan_set_ready(p[1],1);lan_set_ready(p[2],1);outrun_report(p,3,t);
    assert(lan_start(p[0],lan_race(p[0])));outrun_ready(p,3,&t);
    assert(lan_outrun_slot(p[0],2)==5);
    memset(samples,0,sizeof samples);samples[0].present=samples[1].present=samples[5].present=1;
    assert(lan_outrun_tick(p[0],samples)>0);
    size_t bytes=lan_test_packet(p[1],old);old[5]=6; /* MSG_BYE */
    lan_receive(p[0],old,14,host,1234,t);t+=.1;lan_update(p[0],t);
    assert(!lan_player(p[0],1));assert(lan_outrun_tick(p[0],samples)>0);
    assert(lan_outrun_state(p[0])->left[1] && !lan_outrun_state(p[0])->live[1]);
    old[5]=3;lan_receive(p[0],old,bytes,host,1234,t);assert(!lan_player(p[0],1));
    samples[5].position.x=400;assert(lan_outrun_tick(p[0],samples)>0);
    assert(lan_state(p[0])==LAN_LOADING && lan_outrun_state(p[0])->points[1]==0);
    bytes=lan_test_to(p[0],5,old);lan_receive(p[2],old,bytes,host,1234,t);
    outrun_equal(p[0],p[2]);old[5]=6;lan_receive(p[2],old,14,host,1234,t);
    assert(lan_state(p[2])==LAN_LOST && lan_why(p[2])==LAN_WHY_HOST_LEFT && lan_outrun_done(p[2]));
    assert(lan_outrun_state(p[2])->phase==LOR_ABORTED);
    LanOutrunEvent events[LAN_OUTRUN_EVENTS];int resync,n=lan_outrun_events(p[2],events,&resync);
    assert(n && events[n-1].kind==LOR_HOST_LEFT);
    for(int k=0;k<3;k++)lan_destroy(p[k]);
}

/* The same three rounds over real loopback; run by the socket test target. */
static void outrun_sockets(void) {
    count=4;
    for(int k=0;k<count;k++)all[k]=lan_create();
    assert(lan_host(all[0],"Host","GOLF",0));
    LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.target=30,.minutes=2,.seed=77};
    assert(lan_set_race(all[0],&race));
    for(int k=1;k<count;k++){
        assert(lan_search(all[k],lan_port(all[0])));run(.3);LanGame game;
        assert(lan_games(all[k],&game,1)==1 && game.race.target==30 && game.race.minutes==2);
        assert(lan_join(all[k],&game,"Guest","GOLF"));run(.3);lan_set_ready(all[k],1);
    }
    run(.3);assert(lan_start(all[0],lan_race(all[0])));run(.3);
    lan_outrun_sample samples[LAN_PLAYERS]={0};
    for(int k=0;k<count;k++){samples[k].present=1;samples[k].position.x=k*400;}
    uint32_t previous=0;
    for(int round=1;round<=3;round++){
        for(int k=0;k<count;k++){
            if(round>=3 && k==3)continue;
            assert(lan_state(all[k])==LAN_LOADING);
            uint32_t district=lan_outrun_load(all[k]);assert(district!=previous);lan_loaded(all[k]);
        }
        previous=lan_race(all[0])->event;run(5.5);
        for(int k=0;k<count;k++)if(round<2 || k!=3)assert(lan_state(all[k])==LAN_RACE);
        if(round==2){lan_leave(all[3]);run(.3);assert(!lan_player(all[0],3));}
        assert(lan_outrun_tick(all[0],samples)>0);run(.3);
        for(int k=1;k<count;k++)if(k!=3 || round==1)outrun_equal(all[0],all[k]);
        if(round>=2)assert(lan_outrun_state(all[0])->left[3]);
    }
    for(int k=0;k<3;k++)assert(lan_state(all[k])==LAN_RESULTS && lan_outrun_done(all[k]));
    assert(lan_state(all[3])==LAN_OFF);
    /* A second match proves that host loss also ends a running round. */
    lan_lobby(all[0]);run(.3);
    lan_set_ready(all[1],1);lan_set_ready(all[2],1);run(.3);
    assert(lan_start(all[0],lan_race(all[0])));run(.3);
    for(int k=0;k<3;k++)lan_loaded(all[k]);
    run(5.5);
    for(int k=0;k<3;k++)assert(lan_state(all[k])==LAN_RACE);
    lan_leave(all[0]);run(.2);
    for(int k=1;k<3;k++)assert(lan_state(all[k])==LAN_LOST && lan_outrun_done(all[k]));
    for(int k=0;k<count;k++)lan_destroy(all[k]);
    count=0;
}
/* Loading time is separate from the room countdown and guest keepalives. */
static void loading_deadlines(void) {
    for(int scenario=0;scenario<3;scenario++) {
        int n=scenario==0?3:2;
        Lan *p[3]={lan_create(),lan_create(),NULL};
        if(n==3)p[2]=lan_create();
        lan_test_lobby(p[0],p[1]);
        if(n==3)lan_test_guest(p[0],p[2],5);
        double t=1;
        for(int k=0;k<n;k++)lan_test_clock(p[k],t);
        assert(lan_start(p[0],lan_race(p[0])) && lan_state(p[0])==LAN_LOBBY);
        assert(lan_start_in(p[0],t)>9.9);
        outrun_deliver(p,n,t);
        for(int tick=0;tick<9;tick++) {
            t+=1;for(int k=0;k<n;k++)lan_test_clock(p[k],t);
            outrun_report(p,n,t);lan_update(p[0],t);outrun_deliver(p,n,t);
            assert(lan_state(p[0])==LAN_LOBBY);
        }
        for(int k=1;k<n;k++)lan_set_ready(p[k],1);
        outrun_report(p,n,t);t+=1;lan_update(p[0],t);outrun_deliver(p,n,t);
        assert(lan_state(p[0])==LAN_LOADING);
        uint32_t revision=lan_race(p[0])->revision;
        if(scenario!=2)lan_loaded(p[0]);
        if(scenario!=1)lan_loaded(p[1]);
        for(int tick=0;tick<59;tick++) {
            t+=1;for(int k=0;k<n;k++)lan_test_clock(p[k],t);
            outrun_report(p,n,t);lan_update(p[0],t);outrun_deliver(p,n,t);
            assert(lan_state(p[0])==LAN_LOADING && lan_race(p[0])->revision==revision);
        }
        t+=1;for(int k=0;k<n;k++)lan_test_clock(p[k],t);
        outrun_report(p,n,t);lan_update(p[0],t);
        if(scenario==0) {
            assert(lan_state(p[0])==LAN_COUNTDOWN && lan_player(p[0],0) && lan_player(p[0],1));
            assert(!lan_player(p[0],5) && lan_race(p[0])->revision==revision);
        } else if(scenario==1) {
            assert(lan_state(p[0])==LAN_LOBBY && !lan_player(p[0],1));
            assert(lan_start_failed(p[0])==LAN_WHY_TOO_FEW && !lan_start_failed(p[0]));
            /* The removed guest missed the notice and is still loading. */
            outrun_report(p,n,t+.1);
            assert(!lan_player(p[0],1) && lan_state(p[0])==LAN_LOBBY);
            /* A deliberate join still works immediately. */
            lan_leave(p[1]);lan_test_searcher(p[1]);
            LanGame room={.id=77,.addr={127,0,0,1},.port=1234};
            assert(lan_join(p[1],&room,"Guest","GOLF"));
            unsigned char b[LAN_PACKET];
            size_t bytes=lan_test_packet(p[1],b);
            lan_receive(p[0],b,bytes,room.addr,room.port,t+.2);
            assert(lan_player(p[0],1) && !lan_player(p[0],1)->loaded);
            bytes=lan_test_to(p[0],1,b);
            lan_receive(p[1],b,bytes,room.addr,room.port,t+.3);
            assert(lan_state(p[1])==LAN_LOBBY && lan_slot(p[1])==1);
        } else {
            assert(lan_state(p[0])==LAN_LOBBY && lan_why(p[0])==LAN_WHY_TIMEOUT && lan_player(p[0],1));
            assert(lan_race(p[0])->revision!=revision);
            assert(lan_start_failed(p[0])==LAN_WHY_TIMEOUT && !lan_start_failed(p[0]));
            outrun_deliver(p,n,t);
            assert(lan_start_failed(p[1])==LAN_WHY_TIMEOUT && !lan_start_failed(p[1]));
            lan_set_ready(p[1],1);outrun_report(p,n,t);
            assert(lan_start(p[0],lan_race(p[0])));
            t+=.1;lan_update(p[0],t);outrun_deliver(p,n,t);
            assert(lan_state(p[0])==LAN_LOADING);
            lan_loaded(p[0]);lan_loaded(p[1]);outrun_report(p,n,t);
            t+=.1;lan_update(p[0],t);assert(lan_state(p[0])==LAN_COUNTDOWN);
        }
        for(int k=0;k<n;k++)lan_destroy(p[k]);
    }
}
/* The five-second countdown still needs an opponent. A Loaded message
 * near the start of a long wait does not guarantee a current player. */
static void countdown_quorum(void) {
    for (int late=0;late<=1;late++) {
        Lan *p[3]={lan_create(),lan_create(),lan_create()};
        lan_test_lobby(p[0],p[1]);
        if (late) lan_test_guest(p[0],p[2],5);
        int n=2+late;
        double t=1;
        lan_test_clock(p[0],t);outrun_deliver(p,n,t);
        for (int k=1;k<n;k++) lan_set_ready(p[k],1);
        outrun_report(p,n,t);
        assert(lan_start(p[0],lan_race(p[0])) && lan_state(p[0])==LAN_LOADING);
        outrun_deliver(p,n,t);lan_loaded(p[0]);lan_loaded(p[1]);outrun_report(p,n,t);
        if (late) {
            Lan *waiting[2]={p[0],p[2]};
            for (int k=1;k<=60;k++) {
                if (k<=50) outrun_report(p,2,t+k);
                outrun_report(waiting,2,t+k);
                lan_update(p[0],t+k);
                if (k<60) assert(lan_state(p[0])==LAN_LOADING);
            }
        } else {
            for (int k=1;k<=6;k++) {
                lan_update(p[0],t+k);
                if (k<6) assert(lan_state(p[0])==LAN_COUNTDOWN);
            }
        }
        assert(lan_state(p[0])==LAN_LOBBY && lan_start_failed(p[0])==LAN_WHY_TOO_FEW);
        assert(!lan_player(p[0],1) && !lan_player(p[0],5));
        for (int k=0;k<3;k++) lan_destroy(p[k]);
    }
}
static void district_deadline(void) {
    for (int alone=0;alone<=1;alone++) {
        Lan *p[3]={lan_create(),lan_create(),lan_create()};
        lan_test_lobby(p[0],p[1]);lan_test_guest(p[0],p[2],5);
        double t=1;
        LanRace race={.event=4091,.kind=LAN_RACE_OUTRUN,.laps=1,.target=30,.minutes=2,.seed=77};
        assert(lan_set_race(p[0],&race));
        outrun_deliver(p,3,t);
        for(int k=1;k<3;k++)lan_set_ready(p[k],1);
        outrun_report(p,3,t);
        assert(lan_start(p[0],lan_race(p[0])));
        outrun_ready(p,3,&t);
        lan_outrun_sample samples[LAN_PLAYERS]={0};
        samples[0].present=samples[1].present=samples[5].present=1;
        samples[1].position.x=400; samples[5].position.x=800;
        assert(lan_outrun_tick(p[0],samples)>0 && lan_state(p[0])==LAN_LOADING);
        lan_outrun before=*lan_outrun_state(p[0]);
        assert(before.round==2 && before.points[0]==10 && !before.tick);
        outrun_deliver(p,3,t);lan_loaded(p[0]);
        if(!alone)lan_loaded(p[1]);
        for (int k=1;k<=60;k++) {
            double now=t+k;
            outrun_report(p,3,now);lan_update(p[0],now);
            if(k<60)assert(lan_state(p[0])==LAN_LOADING);
        }
        const lan_outrun *after=lan_outrun_state(p[0]);
        assert(after && !after->tick && after->round==2 && after->left[2]);
        assert(!memcmp(before.points,after->points,sizeof before.points));
        assert(!memcmp(before.grid,after->grid,sizeof before.grid));
        assert(lan_outrun_slot(p[0],2)==5 && !lan_player(p[0],5));
        if(alone) {
            assert(lan_state(p[0])==LAN_RESULTS && after->phase==LOR_ABORTED);
            assert(lan_outrun_done(p[0]));
        } else {
            assert(lan_state(p[0])==LAN_COUNTDOWN && after->phase==LOR_RUNNING);
            outrun_deliver(p,2,t+60);outrun_equal(p[0],p[1]);
            assert(lan_state(p[1])==LAN_COUNTDOWN);
        }
        for(int k=0;k<3;k++)lan_destroy(p[k]);
    }
}
int main(int argc, char **argv) {
    loading_deadlines(); countdown_quorum(); district_deadline(); outrun_transport();
    visuals(); effects(); events(); passwords(); chat(); result_order(); drag_room(); url_room();
    if(argc==2 && !strcmp(argv[1],"--no-sockets")) { puts("lan-test: socket-free Outrun rounds/recovery, visuals, passwords, chat, effects, room events and scores ok"); return 0; }
    outrun_sockets(); socket_modes();
    LanGame g[LAN_FOUND]; LanRace race = {.event = 4001, .seed = 77, .laps = 3}; LanPose s;
    for (int k = 0; k < 5; k++) all[k] = lan_create();
    count = 1; assert(lan_host(all[0], "Host", "RX8", 0)); assert(lan_state(all[0]) == LAN_LOBBY);
    assert(!lan_start(all[0], &race));                                   /* alone */
    assert(lan_set_race(all[0], &race));
    for (int k = 1; k < 5; k++) assert(lan_search(all[k], lan_port(all[0])));
    count = 5; run(.3);
    for (int k = 1; k < 5; k++) { assert(lan_games(all[k], g, LAN_FOUND) == 1); assert(!strcmp(g[0].name, "Host") && g[0].open && g[0].players == 1); }
    assert(lan_join(all[1], &g[0], "Second", "GOLF")); lan_set_paint(all[1], (float[]){.1f, .4f, .9f}); run(.3); assert(lan_join(all[2], &g[0], "A name that is too long", "SUPRA")); run(.3);
    assert(fabsf(lan_player(all[2], 1)->paint[2] - .9f) <= 1.f/255);
    assert(lan_slot(all[1]) == 1 && lan_slot(all[2]) == 2 && lan_state(all[2]) == LAN_LOBBY);
    assert(!strcmp(lan_player(all[1], 2)->car, "SUPRA") && strlen(lan_player(all[1], 2)->name) == LAN_NAME - 1);
    assert(lan_join(all[3], &g[0], "Fourth", "RX8")); run(.3); assert(lan_slot(all[3]) == 3);
    assert(lan_join(all[4], &g[0], "Fifth", "RX8")); run(.3); assert(lan_state(all[4]) == LAN_LOST && lan_why(all[4]) == LAN_WHY_FULL);
    lan_leave(all[3]); run(.3); assert(!lan_player(all[0], 3) && !lan_player(all[1], 3));
    /* Version 10 quantizes fallback RGB to three bytes; all 256 values are valid.
     * Local float input still refuses non-finite/out-of-range channels. */
    {
        float kept=lan_player(all[1],1)->paint[0];
        lan_set_paint(all[1],(float[]){NAN,0,0});
        assert(lan_player(all[1],1)->paint[0]==kept);
        lan_set_paint(all[1],(float[]){-1,0,0});
        assert(lan_player(all[1],1)->paint[0]==kept);
    }
    count = 3;
    for (int k = 0; k < 3; k++) { lan_set_ready(all[k], 1); run(.3); }
    assert(lan_start(all[0], &race)); run(.3);
    assert(lan_state(all[1]) == LAN_LOADING && lan_race(all[1])->event == 4001 && lan_race(all[2])->seed == 77);
    lan_loaded(all[0]); lan_loaded(all[1]); run(.5); assert(lan_state(all[0]) == LAN_LOADING);   /* waits for the slowest */
    lan_loaded(all[2]); run(.5); assert(lan_state(all[2]) == LAN_COUNTDOWN);
    assert(fabs(lan_go_in(all[0], now) - lan_go_in(all[1], now)) < .05 && lan_go_in(all[0], now) > 4);
    run(5); for (int k = 0; k < 3; k++) assert(lan_state(all[k]) == LAN_RACE);
    for (int tick = 0; tick < 120; tick++) { for (int k = 0; k < 3; k++) { s = at(tick, 10.f * (k + 1)); lan_pose(all[k], &s); } run(.0166); }
    assert(lan_sample(lan_player(all[1], 2), 119, 60, &s) && fabsf(s.pos[0] - 30.f * 119 / 60) < .05f);      /* relayed by the host */
    assert(lan_sample(lan_player(all[0], 1), 125, 60, &s) && fabsf(s.pos[0] - 20.f * 125 / 60) < .05f);      /* ahead of the news */
    assert(lan_sample(lan_player(all[0], 1), 9999, 60, &s) && s.pos[0] < 20.f * 119 / 60 + 5.1f);            /* but not far */
    lan_finished(all[0], 500); lan_finished(all[1], 480); run(.2); assert(lan_state(all[0]) == LAN_RACE && lan_player(all[2], 1)->finish_tick == 480);
    lan_failed(all[2]); run(.3); for (int k = 0; k < 3; k++) {
        assert(lan_state(all[k]) == LAN_RESULTS);
        if (k != 2) assert(lan_player(all[k], 2)->failed && !lan_player(all[k], 2)->finished);
    }
    assert(lan_result_key(1, 0, 0) < lan_result_key(0, 1, 0));
    assert(lan_result_key(0, 1, 0) < lan_result_key(0, 0, 1));
    assert(lan_result_key(1, 1, 1) == lan_result_key(1, 0, 0));
    {
        int keys[] = {lan_result_key(0, 0, 1), lan_result_key(0, 1, 0),
                      lan_result_key(1, 0, 0), lan_result_key(1, 0, 0)};
        double times[] = {0, 0, 500, 480}; int order[] = {0, 1, 2, 3};
        for (int a = 1; a < 4; a++) {
            int v = order[a], b = a;
            while (b && lan_result_after(keys[order[b-1]], times[order[b-1]], 0, keys[v], times[v], 0)) {
                order[b] = order[b-1]; b--;
            }
            order[b] = v;
        }
        assert(order[0] == 3 && order[1] == 2 && order[2] == 1 && order[3] == 0);
    }
    lan_lobby(all[0]); run(.3); assert(lan_state(all[2]) == LAN_LOBBY && !lan_player(all[0], 2)->ready && !lan_player(all[1], 0)->finished && !lan_player(all[0], 2)->failed);
    /* damaged input: nothing may crash or change the game */
    unsigned char b[700], from[4] = {127, 0, 0, 1}; srand(1);
    for (int n = 0; n < 200000; n++) {
        size_t len = (size_t)(rand() % 700);
        for (size_t k = 0; k < len; k++) b[k] = (unsigned char)rand();
        memcpy(b, "OUG2", len < 4 ? len : 4); if (len > 4) b[4] = LAN_PROTOCOL; if (len > 5) b[5] = (unsigned char)(1 + rand() % 7);
        if (len > 9 && rand() % 4) for (int k = 0; k < 4; k++) b[6 + k] = (unsigned char)(g[0].id >> 8 * k);
        lan_receive(all[n % 3], b, len, from, (uint16_t)(n & 1 ? lan_port(all[0]) : 9), now);
    }
    assert(lan_state(all[0]) == LAN_LOBBY && lan_state(all[1]) == LAN_LOBBY && lan_player(all[0], 1) && lan_player(all[0], 2));
    count = 2; run(5.5); assert(!lan_player(all[0], 2) && lan_player(all[0], 1));     /* the third fell silent */
    lan_leave(all[0]); run(.1); assert(lan_state(all[1]) == LAN_LOST && lan_why(all[1]) == LAN_WHY_HOST_LEFT);
    /* asked address by address, in the network of 127.0.0.x, which is this machine: an answer names the address that was asked */
    { static const unsigned char near[4] = {127, 0, 0, 9}; LanGame found;
      count = 2; assert(lan_host(all[0], "Host", "RX8", 0) && lan_set_race(all[0], &race) && lan_search(all[1], lan_port(all[0]))); lan_ask_near(all[1], near); run(.5);
      assert(lan_games(all[1], &found, 1) == 1 && found.ms < 100 && lan_join(all[1], &found, "Second", "GOLF"));
      now += 7; run(.3); assert(lan_state(all[1]) == LAN_LOBBY && lan_player(all[0], 1));     /* a machine that stood still while loading is not lost */ }
    /* A peer can send both result bits; both host and client must keep only finished. */
    {
        unsigned char packet[66] = {0}, from[4] = {127, 0, 0, 2};
        LanGame found;
        assert(lan_games(all[1], &found, 1) == 1);
        memcpy(packet, "OUG2", 4); packet[4] = LAN_PROTOCOL; packet[5] = 3;
        for (int k = 0; k < 4; k++) packet[6+k] = (unsigned char)(found.id >> (8*k));
        packet[10] = 42; packet[18] = 3; packet[19] = 'X'; packet[35] = 'X';
        for (int k = 0; k < 4; k++) packet[14+k] = (unsigned char)(lan_race(all[0])->revision >> (8*k));
        lan_receive(all[0], packet, sizeof packet, from, 1234, now);
        lan_set_ready(all[0], 1); lan_set_ready(all[1], 1); run(.3);
        assert(lan_start(all[0], &race)); run(.2);
        lan_loaded(all[0]); lan_loaded(all[1]); packet[18] = 7;
        lan_receive(all[0], packet, sizeof packet, from, 1234, now); run(4);
        lan_receive(all[0], packet, sizeof packet, from, 1234, now); run(1.5);
        assert(lan_state(all[0]) == LAN_RACE);
        packet[18] = 0x4f; packet[54] = 123;
        lan_receive(all[0], packet, sizeof packet, from, 1234, now); run(.2);
        assert(lan_player(all[0], 2)->finished && !lan_player(all[0], 2)->failed);
        assert(lan_player(all[1], 2)->finished && !lan_player(all[1], 2)->failed);
        assert(lan_player(all[1], 2)->finish_tick == 123);
    }
    /* Fresh room: room countdown is independent of the loaded-track countdown. */
    for (int k = 0; k < 5; k++) lan_leave(all[k]);
    count = 3;
    assert(lan_host(all[0], "Host", "RX8", 0));
    for (int k = 1; k < 3; k++) assert(lan_search(all[k], lan_port(all[0])));
    run(.3); assert(lan_games(all[1], g, LAN_FOUND) == 1);
    for (int k = 1; k < 3; k++) { assert(lan_join(all[k], &g[0], "Guest", "GOLF")); run(.3); }
    assert(lan_start(all[0], &race));
    assert(lan_start_in(all[0], now) > 9.9 && !lan_start(all[0], &race));
    assert(!lan_start(all[1], &race)); run(.3);
    assert(lan_state(all[1]) == LAN_LOBBY && fabs(lan_start_in(all[0], now) - lan_start_in(all[1], now)) < .05);
    /* Readiness completes it early, without dropping anyone (0x4d290e). */
    lan_set_ready(all[1], 1); lan_set_ready(all[2], 1); run(.3);
    assert(lan_state(all[0]) == LAN_LOADING && lan_start_in(all[0], now) < 0 && lan_player(all[0], 2));
    for (int k = 0; k < 3; k++) lan_loaded(all[k]);
    run(5.5); assert(lan_state(all[0]) == LAN_RACE);
    for (int k = 0; k < 3; k++) lan_finished(all[k], 100);
    run(.3); lan_lobby(all[0]); run(.3);
    /* At zero only ready players remain, with the host implicitly ready. */
    lan_set_ready(all[1], 1); run(.3);
    assert(lan_start(all[0], &race)); run(9.5);
    assert(lan_state(all[0]) == LAN_LOBBY && lan_player(all[0], 2));
    run(.8); assert(lan_state(all[0]) == LAN_LOADING && !lan_player(all[0], 2));
    assert(lan_state(all[2]) == LAN_LOST && lan_why(all[2]) == LAN_WHY_KICKED);
    /* A fresh room resets its bans. Cancellation at too few also clears the clock. */
    for (int k = 0; k < 3; k++) lan_leave(all[k]);
    count = 2; assert(lan_host(all[0], "Host", "RX8", 0));
    assert(lan_search(all[1], lan_port(all[0]))); run(.3); assert(lan_games(all[1], g, LAN_FOUND) == 1);
    assert(lan_join(all[1], &g[0], "Guest", "GOLF")); run(.3);
    assert(lan_start(all[0], &race)); lan_leave(all[1]); run(.3);
    assert(lan_state(all[0]) == LAN_LOBBY && lan_start_in(all[0], now) < 0);
    assert(lan_start_failed(all[0]) && !lan_start_failed(all[0]));
    assert(lan_search(all[1], lan_port(all[0]))); run(.3);
    assert(lan_join(all[1], &g[0], "Guest", "GOLF")); run(.3);
    assert(lan_start(all[0], &race)); run(10.3);
    assert(lan_state(all[0]) == LAN_LOBBY && !lan_player(all[0], 1) && lan_start_failed(all[0]));
    assert(lan_why(all[1]) == LAN_WHY_KICKED);
    /* Refused after reopening the socket (and hence with another UDP source port). */
    assert(lan_search(all[1], lan_port(all[0]))); run(.3);
    assert(lan_join(all[1], &g[0], "Guest", "GOLF")); run(.3);
    assert(lan_state(all[1]) == LAN_LOST && lan_why(all[1]) == LAN_WHY_KICKED);
    run(60.1);
    assert(lan_search(all[1], lan_port(all[0]))); run(.3);
    assert(lan_join(all[1], &g[0], "Guest", "GOLF")); run(.3);
    assert(lan_state(all[1]) == LAN_LOBBY);
    {
        uint32_t identity = lan_player_id(all[0], 1);
        unsigned char packet[14] = {0}, from[4] = {127, 0, 0, 1};
        assert(identity && !lan_kick(all[1], 1, identity));
        assert(!lan_kick(all[0], 0, identity) && !lan_kick(all[0], LAN_PLAYERS, identity));
        assert(!lan_kick(all[0], 1, identity ^ 1));
        memcpy(packet, "OUG2", 4); packet[4] = LAN_PROTOCOL; packet[5] = 7; /* MSG_KICK from a client must be ignored */
        for (int k = 0; k < 4; k++) { packet[6+k] = (unsigned char)(g[0].id >> (8*k)); packet[10+k] = (unsigned char)(identity >> (8*k)); }
        lan_receive(all[0], packet, sizeof packet, from, lan_port(all[1]), now);
        lan_receive(all[1], packet, sizeof packet, from, lan_port(all[1]), now);
        assert(lan_player(all[0], 1) && lan_state(all[1]) == LAN_LOBBY);
        /* Even from the host address, malformed / mismatched removals are ignored. */
        lan_receive(all[1], packet, 13, from, lan_port(all[0]), now);
        packet[10] ^= 1; lan_receive(all[1], packet, sizeof packet, from, lan_port(all[0]), now); packet[10] ^= 1;
        packet[4] = 4; lan_receive(all[1], packet, sizeof packet, from, lan_port(all[0]), now); packet[4] = LAN_PROTOCOL;
        packet[6] ^= 1; lan_receive(all[1], packet, sizeof packet, from, lan_port(all[0]), now); packet[6] ^= 1;
        from[3] = 2; lan_receive(all[1], packet, sizeof packet, from, lan_port(all[0]), now); from[3] = 1;
        assert(lan_state(all[1]) == LAN_LOBBY);
        /* A peer cannot remove another peer by sending BYE with their identity. */
        packet[5] = 6; lan_receive(all[0], packet, sizeof packet, from, 9, now); run(.2);
        assert(lan_player(all[0], 1));
        assert(lan_kick(all[0], 1, identity)); run(.3);
        assert(!lan_player(all[0], 1) && lan_why(all[1]) == LAN_WHY_KICKED);
        assert(!lan_kick(all[0], 1, identity));
        assert(lan_search(all[1], lan_port(all[0]))); run(.3);
        assert(lan_join(all[1], &g[0], "Guest", "GOLF")); run(.3);
        assert(lan_why(all[1]) == LAN_WHY_KICKED);
    }
    /* A host with another version answers with its own version number; the joining player must hear it. */
    { static const unsigned char here[4] = {127, 0, 0, 1}; LanGame other = {.id = 77, .addr = {127, 0, 0, 1}, .port = 9, .players = 1, .open = 1};
      unsigned char no[15] = "OUG2\3\5\115"; memset(no + 11, 0, 4); no[14] = LAN_WHY_VERSION;
      lan_leave(all[1]); lan_test_searcher(all[1]); assert(lan_join(all[1], &other, "Second", "GOLF"));
      lan_receive(all[1], no, sizeof no, here, 9, now); assert(lan_state(all[1]) == LAN_JOINING);              /* not for this player's key */
      lan_test_key(all[1], no + 10); lan_receive(all[1], no, sizeof no, here, 9, now);
      assert(lan_state(all[1]) == LAN_LOST && lan_why(all[1]) == LAN_WHY_VERSION); }
    for (int k = 0; k < 5; k++) lan_destroy(all[k]);
    puts("lan-test: ok"); return 0;
}
