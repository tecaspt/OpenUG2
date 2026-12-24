#include "postrace.h"
#include "race.h"
#include "rhi_gl.h"
#include "ugui/ugui_core.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <png.h>
static void save(const char *path, int w, int h) {
    unsigned char *px = malloc((size_t)w * h * 3);
    if (rhi_read_pixels(0, 0, w, h, RHI_READ_RGB8, px, 0) != RHI_OK) { printf("read failed\n"); free(px); return; }
    FILE *f = fopen(path, "wb");
    png_structp p = png_create_write_struct(PNG_LIBPNG_VER_STRING, 0, 0, 0);
    png_infop i = png_create_info_struct(p);
    png_init_io(p, f);
    png_set_IHDR(p, i, w, h, 8, PNG_COLOR_TYPE_RGB, 0, 0, 0);
    png_write_info(p, i);
    for (int y = 0; y < h; y++) png_write_row(p, px + (size_t)y * w * 3);
    png_write_end(p, i);
    png_destroy_write_struct(&p, &i);
    fclose(f); free(px);
    printf("wrote %s\n", path);
}

static void key(PostRace *p,SDL_Keycode key) {
    SDL_Event e={0};e.type=SDL_KEYDOWN;e.key.keysym.sym=key;pr_event(p,&e,NULL);
    pr_update(p,0);
}
/* The action menu is the bound pr_bound_text screen, and its caption node is ICON_TITLE. */
static const char *menu_caption(PostRace *p) {
    assert(pr_screen(p)==PR_SCREEN_MENU);
    return pr_bound_text(p,ug_hash_upper("ICON_TITLE"));
}
int main(int argc,char **argv) {
    assert(argc==3);assert(SDL_Init(SDL_INIT_VIDEO)==0);
    rhi_prepare_window(RHI_BACKEND_DEFAULT);
    SDL_Window *win=SDL_CreateWindow("Post-race check",0,0,960,720,rhi_window_flags(RHI_BACKEND_DEFAULT)|SDL_WINDOW_HIDDEN);
    assert(win);RhiDeviceDesc dev={RHI_BACKEND_DEFAULT,0,win};assert(rhi_device_create(&dev)==RHI_OK);
    PostRace *p=pr_create(argv[1]);assert(p);
    int checks=0;
    for(int scenario=0;scenario<4;scenario++) {   /* quick, career, tournament, career tournament */
        int url=scenario>=2;
        PostRaceInfo info={.kind=url?N2_RACE_URL:N2_RACE_DRIFT,.career=scenario==1 || scenario==3,
            .event_id=4174,.finish_place=1,.seconds=62.34,.have_drift_points=!url,.drift_points=12345,
            .have_drift_chains=1,.drift_banked=12,.drift_cancelled=2,.reward={.available=1,.cash=1000,.reputation=100},
            .have_url_standings=url,.have_round_standings=url,.standing_count=2,.url_round=1,.url_rounds=3};
        PrRaceStats measured={0};pr_stats_start(&measured,url);
        for(int tick=0;tick<62;tick++)assert(pr_stats_step(&measured,tick<60?72:108,1,tick==9 || tick==20));
        assert(pr_stats_step(&measured,108,.34,0));pr_info_stats(&info,&measured);
        strcpy(info.car,"MIATA");
        info.standing[0]=(PostRaceStanding){.name="Player",.car="MIATA",.place=2,.points=8};
        info.standing[1]=(PostRaceStanding){.name="Racer 1",.car="GOLF",.place=1,.points=10};
        info.round_standing[0]=(PostRaceStanding){.name="Player",.car="MIATA",.place=1,.seconds=62.34,.points=10};
        info.round_standing[1]=(PostRaceStanding){.name="Racer 1",.car="GOLF",.place=2,.seconds=64.56,.points=8};
        int screens[7],count=pr_flow(&info,screens);pr_open(p,&info);
        for(int at=0;at<count;at++) {
            assert(pr_screen(p)==screens[at]);checks++;
            for(int f=0;f<60;f++) {
                assert(pr_update(p,1.0f/30)==0);
                rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
                pr_draw(p,960,720);
                if(f==59){char out[768];snprintf(out,sizeof out,"%s/%s-%d.png",argv[2],scenario==0?"quick":scenario==1?"career":scenario==2?"tournament":"career-tournament",screens[at]);save(out,960,720);}
                rhi_frame_end();assert(!pr_status(p)[0]);
            }
            if(screens[at]==PR_SCREEN_REWARD) {
                assert(!strcmp(pr_bound_text(p,0x18d97a23u),"100"));
                assert(!strcmp(pr_bound_text(p,0x18d97a24u),"1000"));checks+=2;
            }
            if(screens[at]==PR_SCREEN_STATS) {
                assert(!strcmp(pr_bound_text(p,0x9b483b01u),"1:02.34"));
                assert(!strcmp(pr_bound_text(p,0x9b483b02u),"108.0"));
                assert(!strcmp(pr_bound_text(p,0x9b483b03u),"73.4"));
                assert(!strcmp(pr_bound_text(p,0x9b483b04u),url?"0:10.00":""));checks+=4;
            }
            if(screens[at]==PR_SCREEN_TOURN_RESULTS) {
                assert(!strcmp(pr_bound_text(p,0xa5cc56b5u),"Player"));
                assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"1:02.34"));checks+=2;
            }
            if(screens[at]==PR_SCREEN_TOURN_STANDINGS) {
                assert(!strcmp(pr_bound_text(p,0xa5cc56b5u),"Racer 1"));
                assert(!strcmp(pr_bound_text(p,0xf2028e7eu),"10"));checks+=2;
            }
            if(screens[at]==PR_SCREEN_WORLD_MAP) {
                key(p,SDLK_ESCAPE);assert(pr_screen(p)==PR_SCREEN_STATS);checks++;
                key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_WORLD_MAP && !pr_status(p)[0]);checks++;
            }
            if(screens[at]==PR_SCREEN_MENU) {
                /* Item 2 with the real package: the carousel writes the focused entry's
                 * caption into ICON_TITLE, so the resolved text names the row the player
                 * is offered. No package authors these captions, so this is the evidence. */
                /* Retail builder 0x4bee10 order: [Next Race], [Explore], Restart, Race Stats, Quit.
                 * The first two belong to career mode only (0x4bee26), so a tournament outside it
                 * starts at Restart like any quick race. */
                static const char *first[4]={"Restart","Return to Explore Mode","Restart","Next Race"};
                static const int entries[4]={3,4,3,5};
                int n=pr_menu_entries(p);assert(n==entries[scenario]);checks++;
                assert(!strcmp(menu_caption(p),first[scenario]));checks++;
                for(int i=1;i<n;i++)key(p,SDLK_RIGHT);
                assert(!strcmp(menu_caption(p),"Quit to Main Menu"));checks++;
                key(p,SDLK_LEFT);assert(!strcmp(menu_caption(p),"Race Stats"));checks++;
                key(p,SDLK_RETURN);assert(pr_is_open(p) && pr_screen(p)==PR_SCREEN_STATS);checks++;
                key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_MENU);checks++;
                for(int i=0;i<n;i++)key(p,SDLK_RIGHT);
                assert(!strcmp(menu_caption(p),"Quit to Main Menu"));checks++;
                key(p,SDLK_RETURN);   /* key() drains the action: the last entry quits to Main */
                assert(!pr_is_open(p));checks++;
                continue;
            }
            if(at<count-1)key(p,SDLK_RETURN);
        }
        if(pr_is_open(p)) {   /* the menu above already closed the flow */
            key(p,SDLK_RIGHT);key(p,SDLK_RETURN);assert(!pr_is_open(p));checks++;
        }
    }
    PostRaceInfo field={.kind=N2_RACE_SPRINT,.career=1,.have_standings=1,.standing_count=4,
                        .finish_place=1,.seconds=65.72};
    strcpy(field.profile,"Driver 1");
    for(int i=0;i<4;i++) {
        snprintf(field.standing[i].name,32,"Driver %d",i+1);
        snprintf(field.standing[i].car,32,"Car %d",i+1);
        field.standing[i].place=i+1;field.standing[i].seconds=65.72+i;
    }
    pr_open(p,&field);assert(!pr_status(p)[0]);
    for(int i=0;i<4;i++) {
        char expected[32];
        snprintf(expected,sizeof expected,"Driver %d",i+1);assert(!strcmp(pr_bound_text(p,0xa5cc56b5u+i),expected));
        snprintf(expected,sizeof expected,"Car %d",i+1);assert(!strcmp(pr_bound_text(p,0xfe58e79eu+i),expected));
        snprintf(expected,sizeof expected,"1:%02d.72",5+i);assert(!strcmp(pr_bound_text(p,0xa3ea9c37u+i),expected));
        checks+=3;
    }
    for(int f=0;f<60;f++) {
        assert(pr_update(p,1.0f/30)==0);
        rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
        pr_draw(p,960,720);
        if(f==59){char out[768];snprintf(out,sizeof out,"%s/four-results.png",argv[2]);save(out,960,720);}
        rhi_frame_end();assert(!pr_status(p)[0]);
    }
    key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_MENU && !pr_status(p)[0]);checks++;
    SDL_Event touch={0};touch.type=SDL_FINGERDOWN;touch.tfinger.x=.16f;touch.tfinger.y=.63f;
    pr_event(p,&touch,NULL);touch.type=SDL_FINGERUP;pr_event(p,&touch,NULL);
    assert(pr_update(p,0)==PR_ACT_NONE && pr_screen(p)==PR_SCREEN_RESULTS);checks++;
    key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_MENU);checks++;
    touch.type=SDL_FINGERDOWN;touch.tfinger.x=.84f;touch.tfinger.y=.63f;
    pr_event(p,&touch,NULL);touch.type=SDL_FINGERUP;pr_event(p,&touch,NULL);
    assert(pr_update(p,0)==PR_ACT_CONTINUE && !pr_is_open(p));checks++;
    field.reward=(RrReward){.available=1,.cash=200,.reputation=300};field.save_prompt=1;
    field.have_bank=1;field.bank=1100;
    strcpy(field.profile,"Somebody");pr_open(p,&field);key(p,SDLK_RETURN);
    assert(pr_screen(p)==PR_SCREEN_REWARD && !pr_status(p)[0]);
    assert(!strcmp(pr_bound_text(p,0xeb406fecu),"Somebody"));
    assert(!strcmp(pr_bound_text(p,0x18d97a23u),"300"));
    assert(!strcmp(pr_bound_text(p,0x18d97a24u),"200"));checks+=4;
    for(int f=0;f<60;f++){assert(pr_update(p,1.0f/30)==0);rhi_frame_begin(NULL);
        static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(p,960,720);
        if(f==59){char out[768];snprintf(out,sizeof out,"%s/reward.png",argv[2]);save(out,960,720);}rhi_frame_end();}
    key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_MENU);key(p,SDLK_RETURN);
    assert(pr_screen(p)==PR_SCREEN_SAVE && !pr_status(p)[0]);checks+=2;
    for(int f=0;f<60;f++){assert(pr_update(p,1.0f/30)==0);rhi_frame_begin(NULL);
        static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(p,960,720);
        if(f==59){char out[768];snprintf(out,sizeof out,"%s/save-prompt.png",argv[2]);save(out,960,720);}rhi_frame_end();}
    SDL_Event accept={0};accept.type=SDL_KEYDOWN;accept.key.keysym.sym=SDLK_RETURN;pr_event(p,&accept,NULL);
    assert(pr_update(p,1)==PR_ACT_CONTINUE && !pr_is_open(p));checks++;
    pr_destroy(p);rhi_device_destroy();SDL_DestroyWindow(win);SDL_Quit();
    printf("postrace_check: %d checks PASS\n",checks);return 0;
}
