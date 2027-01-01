/* NIS car path decode on the installed ShopEnter1/ShopExit1 bundles (skips when the data root is absent). */
#include "nis_anim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static unsigned char *slurp(const char *p, size_t *n) {
    FILE *f = fopen(p, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long l = ftell(f); fseek(f, 0, SEEK_SET);
    unsigned char *b = malloc((size_t)l); *n = fread(b, 1, (size_t)l, f); fclose(f); return b;
}
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static void at(const NisCarPath *p, int frame, float x, float y, float yawdeg) {
    float pos[3], yaw; nis_car_path_sample(p, frame * 2, pos, &yaw);
    float d = yaw * 57.29578f - yawdeg; while (d > 180) d -= 360; while (d < -180) d += 360;
    printf("  f%-3d (%.4f %.4f %.4f) yaw %.2f\n", frame, pos[0], pos[1], pos[2], yaw * 57.29578f);
    CHECK(fabsf(pos[0] - x) < 2e-3f && fabsf(pos[1] - y) < 2e-3f && fabsf(d) < 0.2f);
}
static void seek_track(const char *root,const char *name,int end_tick) {
    char path[1024];size_t n=0;unsigned char *b;
    snprintf(path,sizeof path,"%s/NIS/Scene_%s_EvtTrk.txt",root,name);
    b=slurp(path,&n);
    CHECK(b!=NULL);if(!b)return;
    NisEventTrack events;
    CHECK(nis_events_parse(&events,(const char *)b,n)>=2);
    free(b);
    if(events.n<2)return;
    const int ticks[]={0,29,30,end_tick};
    for(unsigned i=0;i<sizeof ticks/sizeof ticks[0];i++) {
        NisDoor door={.pos=.25f,.target=.75f,.rate=.01f};float frame=7.5f;int tick=ticks[i];
        NisDoor before=door;float old_frame=frame;int old_tick=tick;
        CHECK(!nis_shop_seek(&door,&events,&frame,&tick,end_tick));
        CHECK(!memcmp(&door,&before,sizeof door) && frame==old_frame && tick==old_tick);
    }
    NisDoor played={0};
    for(int t=0;t<=end_tick;t++)nis_door_step(&played,&events,t?(t-1)*.5f:-1,t*.5f);
    const int valid[]={31,end_tick/2,end_tick-1};
    for(unsigned i=0;i<sizeof valid/sizeof valid[0];i++) {
        NisDoor sought={0};
        int tick=valid[i],presented=i?tick:tick-3;
        float frame=presented*.5f;
        for(int t=0;t<=presented;t++)nis_door_step(&sought,&events,t?(t-1)*.5f:-1,t*.5f);
        CHECK(nis_shop_seek(&sought,&events,&frame,&tick,end_tick));
        CHECK(fabsf(sought.pos-played.pos)<1e-5f && sought.target==played.target &&
              sought.rate==played.rate && frame==end_tick*.5f && tick==end_tick);
    }
    printf("  %s seek ticks 31/%d/%d matched normal play through %d ticks\n",
           name,end_tick/2,end_tick-1,end_tick);
}
static void intro_events(void) {
    static const char text[] = "EVENT: 210 CAR_AUDIO_PATTERN 3 5 1.9f\r\n"
        "EVENT: 0 CAR_TRIGGER_EFFECT 2 CARFX_NITRO 0.25f 3\n"
        "EVENT: 4 SEQ_CAR_NITRO 4 1.0f\n"
        "EVENT: 10 SEQ_CAR_BURNOUT 1 152.5f\n"
        "EVENT: 165 CAR_TRIGGER_EFFECT 1 CARFX_NOS_BLOWOFF 0.0f 3";
    NisEventTrack t;
    CHECK(nis_events_parse(&t, text, sizeof text - 1) == 5);
    CHECK(t.ev[0].frame == 210 && t.ev[0].car == 3 && t.ev[0].pattern == 5 && t.ev[0].param == 1);
    CHECK(t.ev[1].kind == NIS_EV_EFFECT && t.ev[1].effect == NIS_FX_NITRO &&
          t.ev[1].value == 0.25f && t.ev[1].param == 3);
    CHECK(t.ev[2].kind == NIS_EV_NITRO && t.ev[2].car == 4 && t.ev[2].value == 1);
    CHECK(t.ev[3].kind == NIS_EV_BURNOUT && t.ev[3].value == 152.5f);
    CHECK(t.ev[4].effect == NIS_FX_NOS_BLOWOFF && t.ev[4].frame == 165);
    CHECK(nis_events_parse(&t, "", 0) == 0);
}
int main(int argc, char **argv) {
    intro_events();
    const char *root = argc > 1 ? argv[1] : getenv("OPENUG2_DATA");
    char path[1024]; size_t n; unsigned char *b; NisCarPath p;
    if (!root) { puts("nis_anim_test: SKIP (no data root)"); return 0; }
    snprintf(path, sizeof path, "%s/NIS/Scene_ShopEnter1_BundleB.bun", root);
    if (!(b = slurp(path, &n))) { puts("nis_anim_test: SKIP (no ShopEnter1)"); return 0; }
    CHECK(nis_car_path_load(&p, b, n, 1) && p.nkeys == 71 && p.frames == 140);
    at(&p, 0, 1.9690f, -5.2318f, 151.10f); at(&p, 70, 0.0376f, -3.5393f, 122.8f); at(&p, 140, 0.9343f, 6.1551f, 76.7f);
    CHECK(!nis_car_path_load(&p, b, n, 2));                    /* no second car */
    CHECK(!nis_car_path_load(&p, b, n / 2, 1));                /* truncated */
    free(b);
    snprintf(path, sizeof path, "%s/NIS/Scene_ShopExit1_BundleB.bun", root);
    if ((b = slurp(path, &n))) {
        CHECK(nis_car_path_load(&p, b, n, 1) && p.frames == 120);
        at(&p, 0, -1.3455f, 4.2638f, -59.8f); at(&p, 60, 0.0952f, -0.6369f, -86.8f); at(&p, 120, 0.0384f, -4.7785f, -90.6f);
        free(b);
    }
    {   /* event track parse + door controller on the installed ShopEnter1/ShopExit1 tracks */
        static const char demo[] = "// c\r\nEVENT: 0.0f WORLD_MESSAGE DOOR_POSITION 0.0f 0.0f\r\n"
            "EVENT: 21.0f WORLD_MESSAGE DOOR_POSITION 1.0f 140.0f\r\nEVENT: 35.0 CAR_AUDIO_PATTERN \t1 \t3 1.0f\r\n";
        NisEventTrack t; NisDoor d = {0.5f, 0, 0};
        CHECK(nis_events_parse(&t, demo, sizeof demo - 1) == 3);
        CHECK(t.ev[2].kind == NIS_EV_CAR_AUDIO && t.ev[2].car == 1 && t.ev[2].pattern == 3 && t.ev[2].param == 1);
        nis_door_step(&d, &t, -1, 0); CHECK(d.pos == 0.0f);            /* frame-0 snap closed */
        nis_door_step(&d, &t, 0, 21); CHECK(d.pos == 0.0f);
        nis_door_step(&d, &t, 21, 91); CHECK(fabsf(d.pos - 0.5f) < 1e-4f);
        nis_door_step(&d, &t, 91, 300); CHECK(d.pos == 1.0f);
        snprintf(path, sizeof path, "%s/NIS/Scene_ShopExit1_EvtTrk.txt", root);
        if ((b = slurp(path, &n))) {
            CHECK(nis_events_parse(&t, (const char *)b, n) >= 2);
            NisDoor x = {0, 0, 0}; nis_door_step(&x, &t, -1, 0); CHECK(x.pos == 1.0f);   /* exit starts open */
            nis_door_step(&x, &t, 0, 75); CHECK(fabsf(x.pos - 0.5f) < 1e-4f);           /* close at 40 over 70 */
            free(b);
        }
    }
    seek_track(root,"ShopEnter1",280);
    seek_track(root,"ShopExit1",240);
    for (int scene = 1; scene <= 28; ++scene) {
        snprintf(path, sizeof path, "%s/NIS/Scene_IntroNis%02d_EvtTrk.txt", root, scene);
        b = slurp(path, &n); CHECK(b != NULL || scene == 28);
        if (b) {
            NisEventTrack t;
            int expected = 0;
            for (size_t j = 0; j + 6 <= n; ++j)
                if (!memcmp(b + j, "EVENT:", 6)) {
                    size_t end = j;
                    while (end < n && b[end] != '\n') end++;
                    char line[256]; size_t len = end - j;
                    if (len >= sizeof line) len = sizeof line - 1;
                    memcpy(line, b + j, len); line[len] = 0;
                    if (strstr(line, "CAR_AUDIO_PATTERN") || strstr(line, "CAR_TRIGGER_EFFECT") ||
                        strstr(line, "SEQ_CAR_NITRO") || strstr(line, "SEQ_CAR_BURNOUT") ||
                        strstr(line, "CAR_HYDRAULIC_BOUNCE") || strstr(line, "CAR_HYDRAULIC_EXTEND") ||
                        strstr(line, "SCREEN_FLASH") || strstr(line, "CAR_BURNOUT_ADDITIVE") ||
                        strstr(line, "CAR_BRAKE_LOCK")) expected++;
                }
            CHECK(nis_events_parse(&t, (const char *)b, n) == expected);
            if (scene == 8) CHECK(t.ev[t.n - 1].frame == 210 && t.ev[t.n - 1].pattern == 5);
            free(b);
        }
    }
    printf("nis_anim_test: %s\n", fails ? "FAIL" : "PASS"); return fails != 0;
}
