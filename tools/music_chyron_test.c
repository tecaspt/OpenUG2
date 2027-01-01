#include <stdlib.h>
#include "music_chyron.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
static size_t test_pool(unsigned char *p) {
    size_t n = 0;
    for (int i = 0; i < CHYRON_SONGS; i++) {
        char text[64];
        if (i != 3) {
            snprintf(text, sizeof text, "Album %02d", i);
            size_t len = strlen(text) + 1; memcpy(p + n, text, len); n += len;
        }
        if (i == 9) snprintf(text, sizeof text, "BT");
        else snprintf(text, sizeof text, "Artist %02d", i);
        size_t len = strlen(text) + 1; memcpy(p + n, text, len); n += len;
        snprintf(text, sizeof text, "\"Title %02d\"", i);
        len = strlen(text) + 1; memcpy(p + n, text, len); n += len;
    }
    return n;
}
static void fallback_checks(void) {
    unsigned char data[8192] = {0};
    ChyronSong songs[CHYRON_SONGS], before[CHYRON_SONGS];
    size_t n = test_pool(data);
    assert(chyron_parse_songs(songs, data, n));
    for (int i = 0; i < CHYRON_SONGS; i++) {
        char expected[64]; int source = CHYRON_SONGS - 1 - i;
        snprintf(expected, sizeof expected, "Title %02d", source); assert(!strcmp(songs[i].text[0], expected));
        if (source == 9) snprintf(expected, sizeof expected, "BT");
        else snprintf(expected, sizeof expected, "Artist %02d", source);
        assert(!strcmp(songs[i].text[1], expected));
        if (source == 3) assert(!songs[i].text[2][0]);
        else { snprintf(expected, sizeof expected, "Album %02d", source); assert(!strcmp(songs[i].text[2], expected)); }
    }
    memset(songs, 0x5a, sizeof songs); memcpy(before, songs, sizeof before);
    assert(!chyron_parse_songs(songs, data, n - 1));
    assert(!memcmp(songs, before, sizeof songs));
    assert(!chyron_parse_songs(NULL, data, n));
    assert(!chyron_parse_songs(songs, NULL, n));
    assert(!chyron_parse_songs(songs, data, 0));
    assert(!memcmp(songs, before, sizeof songs));
    unsigned char *first_title = (unsigned char *)strstr((char *)data + strlen((char *)data) + 1 + strlen((char *)data + strlen((char *)data) + 1) + 1, "Title 00");
    assert(first_title && first_title > data); first_title[-1] = 1;
    assert(!chyron_parse_songs(songs, data, n));
    assert(!memcmp(songs, before, sizeof songs)); first_title[-1] = '\"';
    unsigned char malformed[] = {'\"', 0, '\"', '\"', 0};
    assert(!chyron_parse_songs(songs, malformed, sizeof malformed));
    assert(!memcmp(songs, before, sizeof songs));
    memset(data + n, 0, 1024); size_t n2 = test_pool(data + n + 1024);
    assert(!chyron_parse_songs(songs, data, n + 1024 + n2));
    assert(!memcmp(songs, before, sizeof songs));
    char dir[] = "build/scratch/chyron-fallback-XXXXXX";
    assert(mkdtemp(dir)); char path[512];
    assert(snprintf(path, sizeof path, "%s/speed2.exe", dir) < (int)sizeof path);
    FILE *f = fopen(path, "wb"); assert(f);
    size_t file_len = n < 1024 ? 1024 : n;
    assert(fwrite(data, 1, file_len, f) == file_len); assert(!fclose(f));
    assert(chyron_load_songs(songs, dir));
    assert(!strcmp(songs[0].text[0], "Title 26") && !strcmp(songs[26].text[1], "Artist 00"));
    memset(songs, 0x5a, sizeof songs);
    f = fopen(path, "wb"); assert(f);
    assert(fwrite(data, 1, n + 1024 + n2, f) == n + 1024 + n2); assert(!fclose(f));
    assert(!chyron_load_songs(songs, dir)); assert(!memcmp(songs, before, sizeof songs));
    assert(!chyron_load_songs(NULL, dir));
    assert(!unlink(path)); assert(!rmdir(dir));
}
static void installed_pool_check(const char *root) {
    char path[1024];
    assert(snprintf(path, sizeof path, "%s/speed2.exe", root) < (int)sizeof path);
    FILE *f = fopen(path, "rb"); assert(f);
    assert(!fseek(f, 0, SEEK_END)); long len = ftell(f); assert(len > 0);
    assert(!fseek(f, 0, SEEK_SET));
    unsigned char *data = malloc((size_t)len); assert(data);
    assert(fread(data, 1, (size_t)len, f) == (size_t)len); assert(!fclose(f));
    ChyronSong songs[CHYRON_SONGS];
    assert(chyron_parse_songs(songs, data, (size_t)len));
    assert(strstr(songs[0].text[0], "Riders on the Storm"));
    for (int i = 0; i < CHYRON_SONGS; i++)
        assert(songs[i].text[0][0] && songs[i].text[1][0]);
    free(data);
}
int main(int argc,char **argv){
    fallback_checks();
    const char *root=argc>1?argv[1]:(getenv("OPENUG2_DATA")?getenv("OPENUG2_DATA"):".");UgAssets a;char msg[256];MusicChyron c;
    installed_pool_check(root);
    assert(ug_assets_open_ingame(&a,root,0,msg,sizeof msg));assert(chyron_init(&c,&a,root));
    for(int k=0;k<2;k++)for(int j=0;j<3;j++)assert(c.nodes[k][j]>=0 && c.scene[k].nodes[c.nodes[k][j]].obj->is_text);
    {   /* Retail draw order at equal depth (title trace frame 1340): end, mid, tail, logo, ring. */
        static const unsigned want[5]={0xece956c5u,0xece97828u,0x8a1c32b8u,0x5ed3f261u,0x0444e6d0u};
        UgScene *s=&c.scene[1];int next=0;ug_scene_update(s,0);
        for(int i=0;i<s->n && next<5;i++)if(s->nodes[s->order[i]].obj->name_hash==want[next])next++;
        assert(next==5);
    }
    assert(chyron_length_class("12345678901234567","","")==0);
    assert(chyron_length_class("","123456789012345678","")==1);
    assert(chyron_length_class("","","12345678901234567890123456789012345")==1);
    assert(chyron_length_class("","","123456789012345678901234567890123456")==2);
    assert(strstr(c.songs[0].text[0],"Riders on the Storm"));
    assert(strstr(c.songs[0].text[1],"Snoop Dogg"));
    assert(!strcmp(c.songs[0].text[2],"Need for Speed Underground 2 Exclusive"));
    assert(!strcmp(c.songs[13].text[1],"Killing Joke"));
    assert(!strcmp(c.songs[13].text[2],"Killing Joke"));
    chyron_update(&c,0,1,1,4.0f);assert(c.state==1);chyron_update(&c,0,1,1,.01f);assert(c.state==2);
    assert(c.scene[1].nodes[c.nodes[1][0]].text_override==c.songs[0].text[0]);
    assert(c.scene[1].nodes[c.nodes[1][2]].text_override==c.songs[0].text[2]);
    assert(ug_scene_script_id(&c.scene[1],c.handler[1])==ug_hash("LONG"));
    UgCanvas cv; UgCtx ctx; ug_cv_init(&cv); ug_ctx_init(&ctx);
    ug_text_set_face(ug_assets_main_face(&a));
    chyron_update(&c,0,1,1,1.0f); chyron_draw(&c,&ctx,&cv);
    assert(cv.n>0 && ug_cv_visual_status(&cv)==UG_VIS_OK);
    ug_cv_free(&cv); ug_text_set_face(NULL);
    chyron_update(&c,0,1,0,0);assert(c.state==2 && c.mode==0);
    chyron_update(&c,0,1,1,6.2f);assert(c.state==2);
    chyron_update(&c,0,1,1,1.0f);assert(c.state==3);
    chyron_update(&c,0,1,0,0);assert(c.state==3 && c.mode==0);
    chyron_update(&c,0,1,0,.01f);assert(c.state==0);
    chyron_update(&c,0,1,1,0);assert(c.state==0);
    chyron_update(&c,0,2,1,0);assert(c.state==2);
    chyron_update(&c,0,2,1,20);assert(c.state==3);
    chyron_update(&c,0,2,1,0);assert(c.state==0);
    chyron_update(&c,13,3,0,0);assert(c.state==2 && c.mode==0);
    assert(!strcmp(c.scene[0].nodes[c.nodes[0][2]].text_override,"Killing Joke"));
    chyron_update(&c,-1,3,0,0);assert(c.state==0);
    chyron_free(&c);ug_assets_close(&a);puts("music chyron: ok");return 0;
}
