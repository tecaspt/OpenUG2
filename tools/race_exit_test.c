/* Offscreen return-to-Main regression with retail packages and a bounded fake music stream. */
#include "fe_menu.h"
#include "game_flow.h"
#include "music_player.h"
#include "music.h"
#include "fe_trace.h"
#include "rhi_gl.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

struct MusicStream { int index; };
int music_open(MusicFile *m, const char *root) { (void)root; m->nsongs=ST_TRAX_COUNT; return 1; }
void music_close(MusicFile *m) { (void)m; }
int music_song_stream(const MusicFile *m, int song) { (void)m; return song; }
MusicStream *music_stream_open(MusicFile *m, int index, int *rate, int *channels) {
    (void)m; *rate=44100; *channels=1;
    MusicStream *s=malloc(sizeof *s); assert(s); s->index=index; return s;
}
int music_stream_read(MusicStream *s, int16_t *out, int frames) {
    (void)s; for(int i=0;i<frames;i++)out[i]=1000; return frames;
}
void music_stream_close(MusicStream *s) { free(s); }

static unsigned serial(MusicPlayer *p) {
    unsigned n=0; music_player_song(p,&n); return n;
}
static void draw(FeMenu *m) {
    assert(rhi_frame_begin(NULL)==RHI_OK);
    fem_set_showroom(m,1); /* Background readiness is supplied by the render host. */
    fem_draw(m,640,480);
    if (fem_screen(m)==FEM_SCR_MAIN) {
        unsigned char pixels[640*480*3];
        assert(rhi_read_pixels(0,0,640,480,RHI_READ_RGB8,pixels,0)==RHI_OK);
        int bright=0;
        for(int y=75;y<145;y++)for(int x=120;x<520;x++) {
            size_t at=((size_t)y*640+x)*3;
            if(pixels[at]>80 || pixels[at+1]>80 || pixels[at+2]>80)bright++;
        }
        fe_trace("main carousel pixels=%d",bright);
        assert(bright>1000); /* top selection bar present on the first revealed frame */
    }
    rhi_frame_end();
}
int main(int argc, char **argv) {
    assert(argc==2);
    assert(SDL_Init(SDL_INIT_VIDEO)==0);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win=SDL_CreateWindow("return test",0,0,640,480,
        rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN);
    assert(win);
    RhiDeviceDesc dev={RHI_BACKEND_DEFAULT,0,win};
    assert(rhi_device_create(&dev)==RHI_OK);
    FeMenu *m=fem_create(argv[1],NULL,1); assert(m);
    StProfile profile={0};
    for(int i=0;i<ST_TRAX_COUNT;i++)profile.trax[i]=(StTraxEntry){i,3};
    MusicPlayer *music=music_player_create("",44100); assert(music);
    music_player_configure(music,&profile);
    fem_open(m,FEM_SCR_MAIN);
    for(int i=0;i<60;i++)fem_update(m,1.0f/30);
    draw(m);
    for(int route=0;route<3;route++) {
        fe_trace_frame(100+route*100);
        fem_close(m);
        music_player_mode(music,MUSIC_WORLD);
        if(route)music_player_ambient(music,1);
        GameFlow flow; gf_init(&flow,1);
        flow.state=route?GF_RESULTS:GF_RUNNING;
        GfHost host={.race_active=1};
        assert(gf_pause_action(&flow,FE_ACTION_QUIT));
        assert(gf_step(&flow,&host,.016f).kind==GF_CMD_SHOW_LOADING);
        music_player_hold(music,1);
        fem_set_loading(m,-1); draw(m);
        assert(gf_step(&flow,&host,.016f).kind==GF_CMD_STOP_RACE);
        for(int i=0;i<4;i++)assert(gf_step(&flow,&host,.016f).kind==GF_CMD_NONE);
        host.race_active=0;
        assert(gf_step(&flow,&host,.016f).kind==GF_CMD_OPEN_MAIN);
        unsigned before=serial(music);
        /* Profile/car restore happens while loading, including changes to career availability. */
        fem_set_career(m,route!=1,route==2);
        for(int i=0;i<4;i++) {
            fe_trace_frame(110+route*100+i);
            music_player_configure(music,&profile);
            music_player_ambient(music,0);
            music_player_pump(music);
            int16_t sample=0; music_player_render(music,&sample,1,1);
            assert(sample==0 && serial(music)==before);
            assert(music_player_song(music,NULL)==-1);
            assert(fem_screen(m)==FEM_SCR_LOADING); draw(m);
        }
        assert(fem_prepare_main(m));
        assert(fem_screen(m)==FEM_SCR_MAIN);
        assert(serial(music)==before);
        draw(m);
        fe_trace("main presented");
        music_player_menu_ready(music);
        assert(serial(music)==before+1);
        music_player_menu_ready(music); /* repeated readiness is harmless */
        assert(serial(music)==before+1);
        int16_t output[64]={0};
        music_player_render(music,output,64,1); /* acknowledge the playlist flush */
        music_player_pump(music);
        music_player_render(music,output,64,1);
        assert(output[63]!=0);
        for(int i=0;i<10;i++) {
            fem_update(m,.033f);
            fem_set_career(m,route!=1,route==2);
            music_player_configure(music,&profile);
            music_player_ambient(music,0);
            music_player_mode(music,MUSIC_FRONT);
            assert(gf_step(&flow,&host,.016f).kind==GF_CMD_NONE);
            assert(serial(music)==before+1);
        }
    }
    fem_destroy(m); music_player_destroy(music);
    fe_trace_frame(-2);
    m=fem_create("/nonexistent-return-assets",NULL,1); assert(m);
    fem_set_loading(m,-1);
    assert(!fem_prepare_main(m));
    assert(fem_screen(m)==FEM_SCR_LOADING);
    fem_destroy(m);
    rhi_device_destroy(); SDL_DestroyWindow(win); SDL_Quit();
    puts("race_exit_test: PASS (pause quit, results continue/quit, failed assets)");
    return 0;
}
