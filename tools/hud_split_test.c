/* hud_split_test — the M11 2-player HUD layouts (task BO).
 *
 * Checks, per the design section 4 "T3", against the locally installed retail data:
 * every 2P package loads through the game's own loader, the speed and gear readouts
 * resolve in each, and the minimap nodes appear only in the three Top variants. It
 * drives `hud_set_split` -> `load_layout` -> `hud_audit` on a real Hud, so it tests
 * the shipped code path rather than a copy of it; that path needs a GL context to
 * upload the layout textures, hence the hidden window (like tools/hud_asset_probe.c).
 *
 * Exit codes: 0 = all checks passed, 1 = a check failed, 77 = SKIP (no $OPENUG2_DATA
 * or no GL context): never a pass for something untested.
 */
#include "hud.h"
#include "hud_race.h"
#include "hud_outcome.h"
#include "race.h"
#include "rhi_gl.h"   /* the probe context: render.h is GL-free on purpose */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks = 0, failed = 0;
static void check(int ok, const char *what) {
    checks++;
    if (!ok) failed++;
    fprintf(stderr, "%s: %s\n", ok ? "ok" : "FAIL", what);
}

/* Test the actual HUD font reader and pen calculation before any GL setup. */
extern int hud_test_font_layout(const unsigned char *,size_t,const char *,float,unsigned,float *,float *,size_t);
static void put16(unsigned char *p,unsigned v){p[0]=(unsigned char)v;p[1]=(unsigned char)(v>>8);}
static void put32(unsigned char *p,unsigned v){put16(p,v);put16(p+2,v>>16);}
static void font_pairs(void){
    unsigned char data[1024]={0};unsigned char *h=data+512,*g=h+128,*pairs=g+64;
    memcpy(data,"test",5);memcpy(data+256,"atlas",6);memcpy(h,"FNTF",4);
    put16(h+8,0x19e);put16(h+10,4);h[18]=12;put32(h+20,128);put32(h+24,192);put32(h+36,12);
    float inverse=1.0f/256.0f;memcpy(h+64,&inverse,4);memcpy(h+68,&inverse,4);
    put16(g,'A');put16(g+14,10);
    put16(g+16,'B');put16(g+16+14,8);g[16+11]=2;put16(g+16+12,0);
    put16(g+32,0xe9);put16(g+32+14,12);g[32+11]=1;put16(g+32+12,2);
    put16(g+48,'?');put16(g+48+14,6);g[48+11]=1;put16(g+48+12,3);
    put32(pairs,4);put16(pairs+4,'A');pairs[6]=(unsigned char)-2;
    put16(pairs+8,'B');pairs[10]=1;put16(pairs+12,'B');pairs[14]=(unsigned char)-3;
    put16(pairs+16,'A');pairs[18]=(unsigned char)-1;
    size_t len=512+192+4+16;put32(h+28,(unsigned)(len-512));
    float width=0,pos[8]={0};
    int n=hud_test_font_layout(data,len,"ABB\xc3\xa9",2.0f,1,&width,pos,8);
    check(n==4 && width==34 && pos[0]==-34 && pos[1]==-18 && pos[2]==0 && pos[3]==10,
          "signed pair spacing, UTF-8 and centered draw positions agree");
    n=hud_test_font_layout(data,len,"BB",2,2,&width,pos,8);
    check(n==2 && width==17 && pos[0]==-34 && pos[1]==-16,
          "positive spacing keeps right-aligned text at its anchor");
    n=hud_test_font_layout(data,len,"A\xe2\x98\x83" "B",1,0,&width,pos,8);
    check(n==3 && width==23 && pos[0]==0 && pos[1]==9 && pos[2]==15,
          "missing glyph uses the question-mark advance and pair identity");
    put32(pairs,0x40000000u);
    n=hud_test_font_layout(data,len,"ABB\xc3\xa9",2,1,&width,pos,8);
    check(n==4 && width==38 && pos[0]==-38 && pos[1]==-18 && pos[2]==-2 && pos[3]==14,
          "malformed pair table keeps original unkerned metrics");
    put32(pairs,4);put32(h+20,0);
    n=hud_test_font_layout(data,len,"AB",1,0,&width,pos,8);
    check(n==2 && width==18 && pos[1]==10,"mismatched glyph offset leaves font unkerned");
    put32(h+20,128);put16(g+16+12,4);
    n=hud_test_font_layout(data,len,"AB",1,0,&width,pos,8);
    check(n==2 && width==18 && pos[1]==10,"out-of-range glyph pairs are ignored");
    put32(h+28,(unsigned)(192));
    n=hud_test_font_layout(data,512+192,"AB",1,0,&width,pos,8);
    check(n==2 && width==18 && pos[1]==10,"missing pair table leaves font unkerned");
    check(hud_test_font_layout(data,100,"AB",1,0,&width,pos,8)==-1,"short font payload is rejected");
}

/* hud_split_package over the whole design matrix. */
static void package_names(void) {
    static const struct { int kind, outrun, slot; const char *want; } table[] = {
        {N2_RACE_CIRCUIT, 0, 0, "2PHudTop.fng"},
        {N2_RACE_CIRCUIT, 0, 1, "2PHudBot.fng"},
        {N2_RACE_SPRINT,  0, 0, "2PHudTop.fng"},
        {N2_RACE_SPRINT,  0, 1, "2PHudBot.fng"},
        {N2_RACE_STREETX, 0, 0, "2PHudTop.fng"},   /* no 2P short-track package */
        {N2_RACE_STREETX, 0, 1, "2PHudBot.fng"},
        {N2_RACE_DRAG,    0, 0, "2PHudTop_DRAG.fng"},
        {N2_RACE_DRAG,    0, 1, "2PHudBot_DRAG.fng"},
        {N2_RACE_DRIFT,   0, 0, "2PHudTop_DRIFT.fng"},
        {N2_RACE_DRIFT,   0, 1, "2PHudBot_DRIFT.fng"},
        {N2_RACE_CIRCUIT, 1, 0, "2PHudTop_OUTRUN.fng"},
        {N2_RACE_CIRCUIT, 1, 1, "2PHudBot_OUTRUN.fng"},
        {N2_RACE_DRAG,    1, 0, "2PHudTop_OUTRUN.fng"},   /* outrun wins over kind */
        {N2_RACE_DRIFT,   1, 1, "2PHudBot_OUTRUN.fng"},
    };
    for (size_t i = 0; i < sizeof table / sizeof table[0]; i++) {
        const char *got = hud_split_package(table[i].kind, table[i].outrun, table[i].slot);
        char what[128];
        snprintf(what, sizeof what, "name kind=%d outrun=%d slot=%d -> %s",
                 table[i].kind, table[i].outrun, table[i].slot, got);
        check(got && !strcmp(got, table[i].want), what);
    }
    /* Never NULL, whatever comes in: the loader must still have a name to report. */
    check(hud_split_package(-1, 0, 0) && hud_split_package(99, 1, 7), "name never NULL for odd input");
}

/* The design's expectation list, one line per package. speed/gear resolve everywhere.
 * The minimap (map/ring/player1/player2) exists only in the three Top variants — and
 * only outside drag, where even the 1P HUD has no map. `outrun` marks the pair selected
 * through the test-only outrun flag; `getaway` is the Getaway_Distance group, which the
 * data carries in both halves of that pair only. */
typedef struct { const char *pkg; int kind, slot, outrun; unsigned nodes;
                 int speed, gear, getaway, map, ring, player1, player2; } Expect;
static const Expect expectation[] = {
    {"2PHudTop.fng",        N2_RACE_CIRCUIT, 0, 0, 116, 1, 1, 0, 1, 1, 1, 1},
    {"2PHudBot.fng",        N2_RACE_CIRCUIT, 1, 0,  51, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_DRAG.fng",   N2_RACE_DRAG,    0, 0,  38, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudBot_DRAG.fng",   N2_RACE_DRAG,    1, 0,  39, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_DRIFT.fng",  N2_RACE_DRIFT,   0, 0, 137, 1, 1, 0, 1, 1, 1, 1},
    {"2PHudBot_DRIFT.fng",  N2_RACE_DRIFT,   1, 0,  72, 1, 1, 0, 0, 0, 0, 0},
    {"2PHudTop_OUTRUN.fng", N2_RACE_CIRCUIT, 0, 1, 117, 1, 1, 1, 1, 1, 1, 1},
    {"2PHudBot_OUTRUN.fng", N2_RACE_CIRCUIT, 1, 1,  53, 1, 1, 1, 0, 0, 0, 0},
};

static void layouts(Hud *owner, Hud *view) {
    char what[160];
    for (size_t i = 0; i < sizeof expectation / sizeof expectation[0]; i++) {
        const Expect *e = expectation + i;
        Hud *h = e->slot ? view : owner;
        hud_set_split(h, e->slot);
        hud_set_split_outrun(h, e->outrun);
        HudState s;
        memset(&s, 0, sizeof s);
        s.racing = 1; s.race_kind = e->kind; s.circuit = 1;
        s.speed_kmh = 137; s.gear = 4;
        hud_draw(h, NULL, NULL, &s, 640, 240);
        HudAudit a; hud_audit(h, &a);
        /* Both halves of this variant are loaded here (top on the owner, bottom on the
         * view), so this is where the host would report the pair. */
        if (!e->slot) hud_split_report(owner, view);
        snprintf(what, sizeof what, "%s loads (%u nodes)", e->pkg, a.nodes);
        check(a.nodes == e->nodes, what);
        snprintf(what, sizeof what, "%s speed node", e->pkg);      check(a.hud2_speed == e->speed, what);
        snprintf(what, sizeof what, "%s gear node", e->pkg);       check(a.hud2_gear == e->gear, what);
        snprintf(what, sizeof what, "%s PLAYERCARINDICATOR_1", e->pkg);   check(a.hud2_player1 == e->player1, what);
        snprintf(what, sizeof what, "%s PLAYERCARINDICATOR_2", e->pkg);   check(a.hud2_player2 == e->player2, what);
        snprintf(what, sizeof what, "%s TrackMapTargetRing", e->pkg);     check(a.hud2_ring == e->ring, what);
        snprintf(what, sizeof what, "%s minimap trio", e->pkg);    check(a.hud2_map == e->map, what);
        snprintf(what, sizeof what, "%s Getaway_Distance group", e->pkg); check(a.hud2_getaway == e->getaway, what);
    }
}

static void read_gauges(Hud *h, const HudState *s, unsigned char *pixels) {
    glViewport(0, 0, 640, 480);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    hud_draw(h, NULL, NULL, s, 640, 480);
    glReadPixels(0, 0, 640, 480, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
}

extern int hud_test_text_pixels(Hud *,const char *,int,int,int,int,int,unsigned *);
static void text_batch_pixels(Hud *h) {
    static unsigned char reference[640*480*4],batched[640*480*4];
    const int lengths[]={63,64,65,129};
    HudState state={0};state.racing=1;state.race_kind=N2_RACE_CIRCUIT;state.circuit=1;
    hud_set_split(h,2);hud_set_split_outrun(h,0);
    glViewport(0,0,640,480);hud_draw(h,NULL,NULL,&state,640,480);
    for(int tint=0;tint<2;tint++)for(int k=0;k<5;k++) {
        char value[140],label[128];int missing=k==4;
        if(missing)snprintf(value,sizeof value,"AAAAA \xf4\x8f\xbf\xbf AAA AAA");
        else {memset(value,'A',(size_t)lengths[k]);value[lengths[k]]=0;}
        unsigned draws[2]={0};int ok[2];
        for(int pass=0;pass<2;pass++) {
            glViewport(0,0,640,480);glDisable(GL_SCISSOR_TEST);
            glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
            glClearColor(0,0,0,1);glClear(GL_COLOR_BUFFER_BIT);
            ok[pass]=hud_test_text_pixels(h,value,tint,missing,pass==0,640,480,&draws[pass]);
            glReadPixels(0,0,640,480,GL_RGBA,GL_UNSIGNED_BYTE,pass?batched:reference);
        }
        snprintf(label,sizeof label,"text %d tint %d resolves installed font",missing?0:lengths[k],tint);
        check(ok[0] && ok[1],label);
        size_t lit=0;for(size_t i=0;i<sizeof reference;i+=4)
            lit+=(reference[i] || reference[i+1] || reference[i+2])!=0;
        snprintf(label,sizeof label,"text %d tint %d draws visible pixels",missing?0:lengths[k],tint);
        check(lit>0,label);
        snprintf(label,sizeof label,"text %d tint %d matches one-glyph draws",missing?0:lengths[k],tint);
        check(!memcmp(reference,batched,sizeof reference),label);
        if(!missing) {
            snprintf(label,sizeof label,"text %d tint %d uses expected draw counts",lengths[k],tint);
            check(draws[0]==(unsigned)lengths[k] && draws[1]==(unsigned)(lengths[k]+63)/64,label);
        }
    }
}

/* 1P must be untouched: the same handle without hud_set_split loads the 1P packages
 * again, with the needle and the free-roam minimap the 2P layouts do not carry. */
static void one_player(Hud *h) {
    char what[160];
    HudAudit a;
    hud_set_split(h, 2);            /* any value outside {0,1} returns to 1P */
    const int kinds[] = {N2_RACE_CIRCUIT, N2_RACE_DRAG, N2_RACE_DRIFT};
    const unsigned counts[] = {258, 95, 137};   /* pinned by tools/hud_asset_probe.c */
    const int has_map[] = {1, 0, 1};             /* 1P drag has no minimap either */
    for (size_t i = 0; i < 3; i++) {
        HudState s;
        memset(&s, 0, sizeof s);
        s.racing = 1; s.race_kind = kinds[i]; s.circuit = kinds[i] != N2_RACE_DRAG;
        s.speed_kmh = 137; s.gear = 4; s.rpm = 5000; s.rpm_maximum = 9000; s.have_rpm = 1;
        hud_draw(h, NULL, NULL, &s, 960, 720);
        hud_audit(h, &a);
        snprintf(what, sizeof what, "1P kind=%d loads (%u nodes)", kinds[i], a.nodes);
        check(a.nodes == counts[i], what);
        snprintf(what, sizeof what, "1P kind=%d keeps needle%s", kinds[i], has_map[i] ? "+map targets" : "");
        check(a.gauge_targets && (!has_map[i] || a.map_targets), what);
        snprintf(what, sizeof what, "1P kind=%d reports no 2P fields", kinds[i]);
        check(!a.hud2_speed && !a.hud2_gear && !a.hud2_player2 && !a.hud2_ring &&
              !a.hud2_getaway && !a.hud2_map, what);
    }
    /* Share buffers between the two installed-art comparisons. */
    static unsigned char off[640 * 480 * 4], on[640 * 480 * 4], other[640 * 480 * 4];
    {
        HudState s = {0};
        s.racing = 1; s.race_kind = N2_RACE_CIRCUIT;
        s.have_rpm = 1; s.rpm_maximum = 9000;
        read_gauges(h, &s, off);
        s.have_turbo = 1;
        read_gauges(h, &s, on);
        check(memcmp(off, on, sizeof off) != 0, "1P fitted turbo draws the boost gauge");
        s.hide_gauge = 1;
        read_gauges(h, &s, other);
        s.have_turbo = 0;
        read_gauges(h, &s, off);
        check(!memcmp(off, other, sizeof off), "hidden gauge suppresses fitted turbo");
    }
    /* The Drag heat fill is a top-level image, separate from the tachometer. */
    {
        HudState s = {0};
        s.racing = 1; s.race_kind = N2_RACE_DRAG; s.gauge_only = 1;
        s.have_rpm = 1; s.rpm_maximum = 9000;
        read_gauges(h, &s, off);
        s.engine_heat = .5f;
        read_gauges(h, &s, other);
        s.engine_heat = 1;
        read_gauges(h, &s, on);
        size_t partial = 0, full = 0;
        for (size_t i = 0; i < sizeof off; i += 4) {
            partial += memcmp(off + i, other + i, 3) != 0;
            full += memcmp(off + i, on + i, 3) != 0;
        }
        check(partial > 0, "1P Drag countdown heat draws pixels");
        check(full > partial, "1P Drag countdown heat fills progressively");
        s.hide_gauge = 1;
        read_gauges(h, &s, on);
        s.engine_heat = 0;
        read_gauges(h, &s, off);
        check(!memcmp(off, on, sizeof off), "1P Drag hidden gauge suppresses heat");
    }
    /* The three rank labels share the top-right backing, above the clock.
     * Compare against the same panel without a valid rank. */
    {
        HudState s = {0};
        s.racing = 1; s.race_kind = N2_RACE_DRAG; s.cars = 4;
        s.have_race_time = 1;
        read_gauges(h, &s, off);
        for (int place = 1; place <= 4; place++) {
            s.position = place;
            read_gauges(h, &s, on);
            int left = 640, right = -1, top = 480, bottom = -1;
            for (int y = 0; y < 480; y++) for (int x = 0; x < 640; x++) {
                int i = ((479 - y) * 640 + x) * 4;
                if (!memcmp(off + i, on + i, 3)) continue;
                if (x < left) left = x;
                if (x > right) right = x;
                if (y < top) top = y;
                if (y > bottom) bottom = y;
            }
            snprintf(what, sizeof what, "1P Drag rank %d fits the corner (%d,%d to %d,%d)",
                     place, left, top, right, bottom);
            check(left >= 466 && left < 507 && right > 542 && right < 590 &&
                  top >= 25 && bottom <= 72, what);
        }
    }
    HudState free_roam;
    memset(&free_roam, 0, sizeof free_roam);
    free_roam.speed_kmh = 60; free_roam.gear = 3;
    hud_draw(h, NULL, NULL, &free_roam, 960, 720);
    hud_audit(h, &a);
    check(a.nodes > 0, "1P free roam still loads its own layout");
}

/* The banner node (0xa7806ddb, "Race Over Message Goes Here") is HR_BANNER: the host
 * override is its text, and it must not disturb 1P. Pure check, no data needed. */
static void race_over_text(void) {
    char out[64];
    HudState s;
    memset(&s, 0, sizeof s);
    s.racing = 1; s.race_phase = HUD_RACE_FINISHED; s.position = 1; s.cars = 4;
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "1P banner unchanged");
    s.race_over_text = "";
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "empty override ignored");
    s.race_over_text = "RACE OVER";
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "RACE OVER"), "override wins");
    s.race_over_text = NULL;
    check(hud_race_text(&s, HR_BANNER, out) && !strcmp(out, "WINNER"), "override released");
}

/* Outcome selection does not need installed data or a graphics context. */
static void race_outcomes(void) {
    HudState s = {0};
    char text[128] = "Winner!\nYour time: 1:02.30";
    s.racing=1; s.show_race_outcome=1; s.race_phase=HUD_RACE_FINISHED; s.cars=4;
    const char *const expected[] = {"HUD_FINISH_WIN", "HUD_FINISH_SECOND",
                                     "HUD_FINISH_THIRD", "HUD_FINISH_LAST"};
    for (int i=0;i<4;i++) {
        s.position=i+1;
        const char *key=hud_outcome_key(&s);
        check(hud_outcome_mode(&s)==2 && key && !strcmp(key,expected[i]),"finish place language key");
    }
    s.cars=5;s.position=4;
    check(!strcmp(hud_outcome_key(&s),"HUD_FINISH_FOURTH"),"fourth place before last");
    s.position=0;
    check(!strcmp(hud_outcome_key(&s),"FINISHED"),"unknown position has generic finish");
    s.race_phase=HUD_RACE_FAILED;
    s.race_failure=RR_FAIL_ENGINE;
    check(!strcmp(hud_outcome_key(&s),"HUD_DNF_BLOWN_ENGINE"),"engine failure has its own caption");
    s.race_failure=RR_FAIL_CRASH;
    check(!strcmp(hud_outcome_key(&s),"HUD_DNF_TOTALLED"),"crash has its own caption");
    s.race_failure=RR_FAIL_KNOCKOUT;
    check(!strcmp(hud_outcome_key(&s),"HUD_DNF_KNOCKED_OUT"),"knockout has its own caption");
    s.race_failure=RR_FAIL_DNF;
    check(!hud_outcome_key(&s),"unknown failure retains fallback");
    s.notice="notice";
    check(!hud_outcome_mode(&s) && !hud_outcome_key(&s),"notice precedes ordinary result");
    s.race_over_text="Outrun result";
    check(hud_outcome_mode(&s)==1 && !hud_outcome_key(&s),"host override precedes ordinary result");
    s.race_over_text=NULL;s.notice=NULL;s.race_phase=HUD_RACE_COUNTDOWN;
    check(!hud_outcome_mode(&s),"countdown clears result animation");
    s.race_phase=HUD_RACE_FINISHED;s.network_outrun=1;
    check(!hud_outcome_mode(&s),"LAN Outrun owns its result");
    s.network_outrun=0;
    s.race_phase=HUD_RACE_FINISHED;s.show_race_outcome=0;
    check(!hud_outcome_mode(&s),"nonordinary event keeps existing banner");
    hud_outcome_apply(text,sizeof text,"First place");
    check(!strcmp(text,"First place\nYour time: 1:02.30"),"winner time remains with result words");
    hud_outcome_apply(text,sizeof text,NULL);
    check(!strcmp(text,"First place\nYour time: 1:02.30"),"missing language preserves fallback");
    char oversized[sizeof text+1];
    memset(oversized,'x',sizeof oversized-1);oversized[sizeof oversized-1]='\0';
    hud_outcome_apply(text,sizeof text,oversized);
    check(!strcmp(text,"First place\nYour time: 1:02.30"),"oversize label does not truncate winner time");
    check(hud_ko_notice_visible(1,60,60,60) && hud_ko_notice_visible(1,60,179,60) &&
          !hud_ko_notice_visible(1,60,180,60),"other driver's knockout lasts two racing seconds");
    check(!hud_ko_notice_visible(0,60,60,60) && !hud_ko_notice_visible(1,-1,0,60) &&
          !hud_ko_notice_visible(1,60,0,60),"finish, new grid and rewind suppress a stale knockout notice");
}

int main(int argc, char **argv) {
    const char *root = argc > 1 ? argv[1] : getenv("OPENUG2_DATA");
    race_over_text();
    race_outcomes();
    font_pairs();
    package_names();
    if (failed) return 1;
    if (!root || !*root) {
        fprintf(stderr, "hud_split_test: OPENUG2_DATA unavailable: SKIP\n");
        printf("hud_split_test: %d checks, %d failed\n", checks, failed);
        return 77;
    }
    if (SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); return 77; }
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 1);
    SDL_Window *window = SDL_CreateWindow("hud_split_test", 0, 0, 640, 480,
                                          SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
    SDL_GLContext context = window ? SDL_GL_CreateContext(window) : NULL;
    if (!context) { fprintf(stderr, "GL context unavailable: %s\n", SDL_GetError()); return 77; }
    Hud *owner = hud_init(root);
    Hud *view = owner ? hud_init_view(owner) : NULL;
    if (!owner || !view) {
        fprintf(stderr, "FAIL: hud_init/hud_init_view returned NULL\n");
        return 1;
    }
    layouts(owner, view);
    one_player(owner);
    hud_free(&view);
    check(!view, "hud_free(&view) clears the handle and leaves the owner's resources alone");
    one_player(owner);
    text_batch_pixels(owner);
    hud_free(&owner);
    printf("hud_split_test: %d checks, %d failed\n", checks, failed);
    return failed ? 1 : 0;
}
