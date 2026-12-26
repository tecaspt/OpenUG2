/* EA TRAX page rules and the credits roll (no game data). */
#include "fe_credits.h"
#include "fe_trax.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static void trax(void) {
    StProfile p;
    FeTrax t;
    GvScreen screen = {0};
    st_profile_defaults(&p, 0);
    assert(p.trax[0].mode == 1 && p.trax[5].mode == 1 && p.trax[6].mode == 2 && p.trax[26].mode == 2);
    ftx_open(&t, &p);
    /* A missing or ambiguous Grab caption must not index the scene. */
    t.scr = &screen;
    t.grab_caption = -1;
    t.header_left = t.header_right = t.up = t.down = -1;
    assert(!ftx_tap(&t, 1000, 1000));
    t.grab_caption = -2;
    assert(!ftx_tap(&t, 1000, 1000));
    t.scr = NULL;
    assert(!ftx_commit(&t, &p));                                /* opening changes nothing */
    ftx_move(&t, -1);
    assert(t.focus == 0 && t.top == 0);                         /* no wrap */
    for (int i = 0; i < 4; i++) ftx_move(&t, 1);
    assert(t.focus == 4 && t.top == 1);                         /* four rows in view */
    for (int i = 0; i < 40; i++) ftx_move(&t, 1);
    assert(t.focus == ST_TRAX_COUNT - 1 && t.top == ST_TRAX_COUNT - FTX_ROWS && ftx_song(&t) == ST_TRAX_COUNT - 1);
    ftx_mode(&t, 1); assert(t.entry[t.focus].mode == 3);
    ftx_mode(&t, 1); assert(t.entry[t.focus].mode == 0);        /* wraps */
    assert(p.trax[t.focus].mode == 2);                          /* until Back */
    uint32_t order = t.order;
    ftx_order(&t);
    assert(t.order == !order);
    assert(ftx_commit(&t, &p) && p.trax[ST_TRAX_COUNT - 1].mode == 0 && (p.audio.trax_order != 0) == !order);
    assert(!ftx_commit(&t, &p));
    ftx_open(&t, &p);
    ftx_grab(&t);
    ftx_move(&t, -1);
    assert(t.focus == 0 && t.entry[0].track == 0);
    ftx_move(&t, 1);
    ftx_move(&t, 1);
    assert(t.focus == 2 && t.entry[0].track == 1 && t.entry[1].track == 2 && t.entry[2].track == 0);
    assert(p.trax[0].track == 1 && p.trax[1].track == 2 && p.trax[2].track == 0);
    ftx_grab(&t);
    ftx_move(&t, -1);
    assert(t.focus == 1 && t.entry[2].track == 0);
    assert(!ftx_commit(&t, &p));
    uint8_t payload[ST_PAYLOAD_SIZE];
    StProfile restored;
    st_profile_pack_payload(&p, payload);
    st_profile_defaults(&restored, 0);
    st_profile_unpack_payload(&restored, payload);
    assert(restored.trax[0].track == 1 && restored.trax[1].track == 2 && restored.trax[2].track == 0);
    uint8_t file[ST_PROFILE_FILE_SIZE];
    assert(st_profile_serialize(&p, file, sizeof file) == sizeof file);
    assert(st_profile_parse(file, sizeof file, &restored) == ST_OK);
    assert(restored.trax[0].track == 1 && restored.trax[1].track == 2 && restored.trax[2].track == 0);
}
static void credits(const char *root) {
    char path[1024];
    static const char text[] = "One\r\n\r\nword word word word word word word word word word word\r\nEnd";
    FeCredits c = {0};
    float y, a;
    snprintf(path, sizeof path, "%s/CREDITS", root); mkdir(path, 0777);
    snprintf(path, sizeof path, "%s/CREDITS/NA_ENGLISH.TXT", root);
    FILE *f = fopen(path, "wb");
    assert(f);
    fwrite("\xff\xfe", 1, 2, f);
    for (const char *s = text; *s; s++) { fputc(*s, f); fputc(0, f); }
    fclose(f);
    assert(fcr_open(&c, root, "English") && c.nlines == 5);
    assert(!strcmp(c.line[0], "One") && !*c.line[1] && strlen(c.line[2]) <= 45 && !strcmp(c.line[4], "End"));
    fcr_close(&c);
    assert(fcr_open(&c, root, "Klingon") && c.nlines == 5);     /* no such file: English */
    fcr_close(&c);
    remove(path);
    assert(!fcr_open(&c, root, "English") && !c.nlines);
    assert(fcr_place(0, &y, &a) && y == 169 && a == 0);
    assert(fcr_place(2600, &y, &a) && fabsf(y - .5f) < .01f && a == 255);
    assert(fcr_place(5200, &y, &a) && y == -168 && a < .01f);
    assert(!fcr_place(5201, &y, &a) && !fcr_place(-1, &y, &a));
}
int main(int argc, char **argv) {
    assert(argc > 1);
    trax();
    credits(argv[1]);
    puts("fe-trax: ok");
    return 0;
}
