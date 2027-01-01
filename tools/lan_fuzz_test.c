/* Deterministic in-memory mutations of packets emitted by the LAN test hooks. */
#include "lan.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

void lan_test_lobby(Lan *, Lan *);
void lan_test_pair(Lan *, Lan *);
void lan_test_joining(Lan *, Lan *);
void lan_test_guest(Lan *, Lan *, int);
void lan_test_searcher(Lan *);
void lan_test_clock(Lan *, double);
size_t lan_test_packet(Lan *, unsigned char *);
size_t lan_test_to(Lan *, int, unsigned char *);
size_t lan_test_sent(Lan *, unsigned char *);
size_t lan_test_chat_packet(Lan *, int, unsigned char *);
size_t lan_test_visual_packet(Lan *, int, int, int, unsigned char *);
unsigned lan_test_visual_ack(Lan *, int, int);
void lan_test_key(const Lan *, unsigned char[4]);

static uint32_t rng, initial;
static unsigned long packet_no, accepted[13];
static const unsigned char addr[4] = {127,0,0,1};
static uint32_t next_random(void) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng; }
static void fail(const char *s) { fprintf(stderr, "seed=%u packet=%lu: %s\n",initial,packet_no,s); exit(1); }
/* the memory checker calls this before it stops the program */
void __asan_on_error(void);
void __asan_on_error(void) { fprintf(stderr,"seed=%u packet=%lu\n",initial,packet_no); }
#define CHECK(x) do { if (!(x)) fail(#x); } while (0)
static int pose_finite(const LanPose *p) {
    for (int k=0;k<3;k++) if (!isfinite(p->pos[k]) || !isfinite(p->vel[k])) return 0;
    return isfinite(p->heading) && isfinite(p->pitch) && isfinite(p->roll) && isfinite(p->steer) && isfinite(p->lift) && isfinite(p->flame_strength);
}
static void inspect(Lan *l) {
    int slot=lan_slot(l), count=0, chats=lan_chat_count(l);
    CHECK(slot>=-1 && slot<LAN_PLAYERS); CHECK(lan_state(l)>=LAN_OFF && lan_state(l)<=LAN_LOST);
    CHECK(chats>=0 && chats<=LAN_CHAT_HISTORY);
    for(int k=0;k<LAN_PLAYERS;k++) {
        const LanPlayer *p=lan_player(l,k); LanVisual v; LanPose pose;
        (void)lan_visual(l,k,&v);
        if(!p) continue;
        count++; CHECK(memchr(p->name,0,sizeof p->name)); CHECK(memchr(p->car,0,sizeof p->car));
        for(int j=0;j<3;j++) CHECK(isfinite(p->paint[j]));
        CHECK(pose_finite(&p->pose) && pose_finite(&p->before) && isfinite(p->heard));
        if(lan_sample(p,120,60,&pose)) CHECK(pose_finite(&pose));
    }
    CHECK(count<=LAN_PLAYERS);
    for(int k=0;k<chats;k++) { const LanChat *c=lan_chat_line(l,k); CHECK(c); CHECK(c->sender>=0 && c->sender<LAN_PLAYERS); CHECK(c->target>=-1 && c->target<LAN_PLAYERS); CHECK(memchr(c->name,0,sizeof c->name)); CHECK(memchr(c->text,0,sizeof c->text)); }
    LanGame games[LAN_FOUND]; int n=lan_games(l,games,LAN_FOUND); CHECK(n>=0 && n<=LAN_FOUND);
    for(int k=0;k<n;k++) { CHECK(memchr(games[k].name,0,sizeof games[k].name)); CHECK(games[k].players>=1 && games[k].players<=LAN_PLAYERS); CHECK(isfinite(games[k].heard)); }
    CHECK(isfinite(lan_go_in(l,2)) && isfinite(lan_race_time(l,2)) && isfinite(lan_start_in(l,-1)));
}
static void deliver(Lan *to, const unsigned char *b, size_t n, double t) {
    packet_no++;
    lan_receive(to,b,n,addr,1234,t); inspect(to);
}
static void pair(Lan **h,Lan **g,Lan **third,int joining) {
    *h=lan_create(); *g=lan_create(); *third=lan_create(); CHECK(*h && *g && *third);
    if(joining) lan_test_joining(*h,*g); else lan_test_lobby(*h,*g);
    if(!joining) {   /* the second player must hear of the third, or its packets carry an old roster */
        unsigned char b[LAN_PACKET+1]; lan_test_guest(*h,*third,2); size_t n=lan_test_to(*h,1,b); lan_receive(*g,b,n,addr,1234,1);
    }
}
static void done(Lan *h,Lan *g,Lan *third) { lan_destroy(h);lan_destroy(g);lan_destroy(third); }
static void header(unsigned char *out,const unsigned char *base,int type) { memcpy(out,base,14);out[5]=(unsigned char)type; }

/* Each accepted counter is backed by an observable state change or reply. */
static void exercise(unsigned type, unsigned mode) {
    Lan *h,*g,*third; unsigned char b[LAN_PACKET+1], base[LAN_PACKET+1], reply[LAN_PACKET+1]; size_t n=0; int ok=0;
    pair(&h,&g,&third,type==5 || type==8);
    if(type==1 || type==2) {
        lan_test_searcher(third);
        n=lan_test_packet(g,base); header(b,base,1); memset(b+6,0,4); b[10]=(unsigned char)(1+next_random()%254); memset(b+11,0,3); n=14;
        if(type==2) { deliver(h,b,n,1); n=lan_test_sent(h,b); CHECK(n && b[5]==2); b[n-1]^=1; }
    } else if(type==3 || type==8) {
        n=lan_test_packet(g,b); b[19]=(unsigned char)('A'+next_random()%26);
    } else if(type==4) {
        n=lan_test_to(h,1,b); b[40]=(unsigned char)('A'+next_random()%26);
    } else if(type==5 || type==6 || type==7) {
        n=lan_test_packet(g,base); header(b,base,type==7?6:7); n=14;
        b[5]=(unsigned char)type; if(type==5) b[n++]=LAN_WHY_FULL;
    } else if(type==9 || type==10) {
        lan_test_clock(g,1); CHECK(lan_chat_send(g,-1,"message"));
        n=lan_test_chat_packet(g,0,b); CHECK(n);
        if(type==9) b[23]=(unsigned char)('A'+next_random()%26);
        else { deliver(h,b,n,1); n=lan_test_sent(h,b); CHECK(n==19 && b[5]==10); b[18]=0; }
    } else if(type==11 || type==12) {
        LanVisual v={.car=1}; CHECK(lan_set_visual(g,&v));
        n=lan_test_packet(g,b); deliver(h,b,n,1);
        for(int c=0;c<LAN_VISUAL_CHUNKS-1;c++) { n=lan_test_visual_packet(g,0,1,c,b); deliver(h,b,n,1); }
        n=lan_test_visual_packet(g,0,1,LAN_VISUAL_CHUNKS-1,b);
        if(type==11) { /* Reorder the last two fragments; the earlier fragment is delivered again. */
            unsigned char tmp[LAN_PACKET]; size_t m=lan_test_visual_packet(g,0,1,LAN_VISUAL_CHUNKS-2,tmp); deliver(h,b,n,1); n=lan_test_sent(h,b); CHECK(n==30 && b[5]==12); memcpy(b,tmp,m); n=m;
        } else { deliver(h,b,n,1); n=lan_test_sent(h,b); CHECK(n==30 && b[5]==12); b[29]=0; }
    }
    CHECK(n>0 && n<=LAN_PACKET);
    size_t m=n;
    if(mode==1 && n>15) b[14+next_random()%(n-14)]^=(unsigned char)(1u<<(next_random()%8));
    if(mode==2) m=next_random()%n;
    if(mode==3) { m=n+next_random()%(LAN_PACKET-n+1); memset(b+n,0xa5,m-n); }
    if(mode==4) b[5]=(unsigned char)(1+next_random()%12);
    Lan *dest=(type==2?third:(type==4 || type==5 || type==7 || type==10 || type==12)?g:h);
    deliver(dest,b,m,2);
    if(mode==0) {
        if(type==1) { size_t r=lan_test_sent(h,reply); ok=r && reply[5]==2; }
        if(type==2) { LanGame games[LAN_FOUND]; ok=lan_games(third,games,LAN_FOUND)==1; }
        if(type==3 || type==8) { const LanPlayer *p=lan_player(h,1);ok=p && p->name[0]==b[19]; }
        if(type==4) { const LanPlayer *p=lan_player(g,0);ok=p && p->name[0]==b[40]; }
        if(type==5 || type==7) ok=lan_state(g)==LAN_LOST;
        if(type==6) { lan_update(h,2.1); inspect(h);ok=!lan_player(h,1); }
        if(type==9) ok=lan_test_sent(h,reply)==19 && reply[5]==10;
        if(type==10) ok=lan_chat_failed(g);
        if(type==11) ok=lan_test_sent(h,reply)==30 && reply[5]==12;
        if(type==12) ok=!!(lan_test_visual_ack(g,0,1)&1);
        if(ok) accepted[type]++;
    }
    done(h,g,third);
}
/* A room that hears a long run of damaged packets: valid ones of every kind, a few bytes changed after the header and key. */
static void storm(int turns) {
    Lan *h,*g,*third; unsigned char pool[8][LAN_PACKET+1]; size_t len[8]={0}; int count=0;
    pair(&h,&g,&third,0); LanVisual v={.car=1}; CHECK(lan_set_visual(g,&v)); lan_test_clock(g,1); CHECK(lan_chat_send(g,-1,"message"));
    len[count]=lan_test_packet(g,pool[count]); count++;
    len[count]=lan_test_to(h,1,pool[count]); count++;
    len[count]=lan_test_chat_packet(g,0,pool[count]); count++;
    for(int c=0;c<3;c++) { len[count]=lan_test_visual_packet(g,0,1,c,pool[count]); count++; }
    for(int i=0;i<turns;i++) {
        unsigned char b[LAN_PACKET+1]={0}; int k=(int)(next_random()%(unsigned)count); size_t n=len[k]; if(!n || n>LAN_PACKET) continue;
        memcpy(b,pool[k],n);
        for(int f=(int)(next_random()%6);f>0 && n>14;f--) {
            size_t at=14+next_random()%(n-14); static const unsigned char edge[]={0,1,0x7f,0x80,0xff};
            b[at]=next_random()&1?edge[next_random()%5]:(unsigned char)next_random();
        }
        if(next_random()%16==0) n=next_random()%(n+1);
        if(next_random()%16==0) b[5]=(unsigned char)(1+next_random()%12);
        double t=2+i/60.;
        deliver(next_random()&1?h:g,b,n,t);
        if(i%30==0) { lan_update(h,t); lan_update(g,t); inspect(h); inspect(g); }
    }
    done(h,g,third);
}
int main(int argc,char **argv) {
    char *end=NULL; unsigned long seed=argc>1?strtoul(argv[1],&end,0):0x38f022u;
    if(argc>2 || (argc>1 && (!*argv[1] || *end || seed>UINT32_MAX)) || !seed) { fprintf(stderr,"usage: %s [nonzero 32-bit seed]\n",argv[0]); return 2; }
    initial=rng=(uint32_t)seed; fprintf(stderr,"seed=%u\n",initial);
    for(unsigned type=1;type<=12;type++) for(unsigned i=0;i<500;i++) exercise(type,i%5);
    for(int i=0;i<10000;i++) storm(300);
    printf("packets: %lu\n",packet_no);
    fputc('\n',stderr);
    int missing=0; for(int t=1;t<=12;t++) { printf("type %d accepted: %lu\n",t,accepted[t]); if(!accepted[t])missing=1; }
    if(missing) { fprintf(stderr,"Some types have no observable accepted mutation.\n"); return 1; }
    return 0;
}
