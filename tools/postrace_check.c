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
    if(strstr(path,"stats-lap.png") && w==960 && h==720) {
        /* Lap numbers stay inside the panel, clear of its green border. */
        for(int y=225;y<345;y++)for(int x=0;x<48;x++) {
            const unsigned char *p=px+((size_t)y*w+x)*3;
            assert(!(p[0]>230 && p[1]>230 && p[2]>230));
        }
    }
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
        info.imperial_units=scenario==0 || scenario==2;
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
                assert(!strcmp(pr_bound_text(p,(url?0x9b483b03u:0x9b483b04u)),info.imperial_units?"67.1 mph":"108.0 km/h"));
                assert(!strcmp(pr_bound_text(p,(url?0x9b483b04u:0x9b483b05u)),info.imperial_units?"45.6 mph":"73.4 km/h"));checks+=2;
                key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_STATS);key(p,SDLK_ESCAPE);assert(pr_screen(p)==PR_SCREEN_MENU);checks++;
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
    for(int imperial=0;imperial<2;imperial++) {
        PostRaceInfo missing={.kind=N2_RACE_SPRINT,.imperial_units=imperial};
        pr_open(p,&missing);key(p,SDLK_r);
        assert(pr_screen(p)==PR_SCREEN_STATS);
        assert(!strcmp(pr_bound_text(p,0x9b483b04u),""));
        assert(!strcmp(pr_bound_text(p,0x9b483b03u),""));checks+=3;
    }
    {
        PostRaceInfo known={.kind=N2_RACE_SPRINT,.have_course_type=1,.point_to_point=0,.laps_total=2};
        pr_open(p,&known);key(p,SDLK_r);assert(pr_screen(p)==PR_SCREEN_STATS);
        assert(!strcmp(pr_bound_text(p,0xb2980bacu),"BEST LAP TIME:"));
        assert(!strcmp(pr_bound_text(p,0x9b483b05u),"0.00"));
        assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"1   0.00"));
        assert(!strcmp(pr_bound_text(p,0xa3ea9c38u),"2   0.00"));
        key(p,SDLK_ESCAPE);
        known.laps_total=known.lap_count=10;known.lap_seconds[9]=62.34;known.lap_place[9]=2;
        pr_open(p,&known);key(p,SDLK_r);
        assert(!strcmp(pr_bound_text(p,ug_hash_upper("TIME_DATA_10")),"10   1:02.34"));
        assert(!strcmp(pr_bound_text(p,ug_hash_upper("POSITION_DATA_10")),"2"));
        assert(!pr_node_hidden(p,ug_hash_upper("TIME_DATA_10")));checks+=3;
        key(p,SDLK_ESCAPE);
        known.kind=N2_RACE_CIRCUIT;known.point_to_point=1;
        pr_open(p,&known);key(p,SDLK_r);
        assert(pr_node_hidden(p,0xb2980bacu) && pr_node_hidden(p,0x16ee2626u));
        checks+=6;
    }
    static const char *row_labels[6][6]={
        {"FINISH TIME:","TIME BEHIND:","TOP SPEED:","AVERAGE SPEED:","BEST LAP TIME:","LAPS LED:"},
        {"FINISH TIME:","TIME BEHIND:","TOP SPEED:","AVERAGE SPEED:"},
        {"FINISH TIME:","TIME BEHIND:","TOP SPEED:","AVERAGE SPEED:","PERFECT SHIFTS:"},
        {"SCORE:","BEST DRIFT SCORE:","LONGEST DRIFT:","TOP SPEED:","AVERAGE SPEED:"},
        {"FINISH TIME:","TIME BEHIND:","TOP SPEED:","AVERAGE SPEED:","BEST LAP TIME:","LAPS LED:"},
        {"FINISH TIME:","TIME BEHIND:","TOP SPEED:","AVERAGE SPEED:","BEST LAP TIME:","LAPS LED:"}
    };
    static const int rows[]={6,4,5,5,6,6};
    for(int kind=N2_RACE_CIRCUIT;kind<=N2_RACE_URL;kind++)for(int imperial=0;imperial<2;imperial++) {
        PostRaceInfo stats={.kind=kind,.finish_place=kind==N2_RACE_DRAG?4:2,.seconds=27.35,
            .imperial_units=imperial,.have_top_speed=1,.have_average_speed=1,.top_speed_kmh=108,.average_speed_kmh=72,
            .have_time_behind=1,.time_behind=3.25,.have_best_lap=1,.best_lap=30.25,
            .have_shift_counts=1,.perfect_shifts=2,.shifts=4,.have_laps_led=1,.laps_led=1,.laps_total=3,
            .have_drift_points=1,.drift_points=12345,.have_drift_details=1,.best_drift_points=4321,.longest_drift=4.5,
            .lap_count=2,.lap_seconds={30.25,32},.lap_place={1,2}};
        strcpy(stats.profile,"Driver");strcpy(stats.car,"RX8");
        if(kind==N2_RACE_DRAG)stats.failed=RR_FAIL_CRASH;
        pr_open(p,&stats);key(p,SDLK_r);assert(pr_screen(p)==PR_SCREEN_STATS && !pr_status(p)[0]);
        for(int i=0;i<rows[kind-1];i++)assert(!strcmp(pr_bound_text(p,0xb2980ba8u+(unsigned)i),row_labels[kind-1][i]));
        assert(pr_node_hidden(p,0xb2980ba8u+(unsigned)rows[kind-1]));
        int speed=kind==N2_RACE_DRIFT?3:2;
        assert(!strcmp(pr_bound_text(p,0x9b483b01u+(unsigned)speed),imperial?"67.1 mph":"108.0 km/h"));
        assert(!strcmp(pr_bound_text(p,0x9b483b02u+(unsigned)speed),imperial?"44.7 mph":"72.0 km/h"));
        int laps=kind==N2_RACE_CIRCUIT || kind==N2_RACE_STREETX || kind==N2_RACE_URL;
        assert(pr_node_hidden(p,0x16ee2626u)==!laps && pr_node_hidden(p,0x16ee2627u)==!laps);
        if(laps) {
            assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"1   30.25"));
            assert(!strcmp(pr_bound_text(p,0x004bfc1du),"1"));
            assert(!strcmp(pr_bound_text(p,0xa3ea9c39u),"3   0.00"));
            assert(!strcmp(pr_bound_text(p,0x004bfc1fu),"0"));
            assert(!strcmp(pr_bound_text(p,0x9b483b06u),"1/3"));
        } else assert(pr_node_hidden(p,0xa3ea9c37u));
        if(kind==N2_RACE_DRAG) {
            assert(!strcmp(pr_bound_text(p,0x9b483b01u),"27.35"));
            assert(!strcmp(pr_bound_text(p,0x9b483b02u),"Totaled"));
            assert(!strcmp(pr_bound_text(p,0x9b483b05u),"2/4"));
        }
        if(kind==N2_RACE_DRIFT) {
            assert(!strcmp(pr_bound_text(p,0x9b483b01u),"12345"));
            assert(!strcmp(pr_bound_text(p,0x9b483b02u),"4321"));
            assert(!strcmp(pr_bound_text(p,0x9b483b03u),"4.50"));
        }
        assert(strstr(pr_bound_text(p,0xb4701445u),"Driver - RX8"));
        key(p,SDLK_RETURN);assert(pr_screen(p)==PR_SCREEN_STATS);
        if(!imperial && (kind==N2_RACE_DRAG || kind==N2_RACE_CIRCUIT))for(int f=0;f<60;f++) {
            assert(pr_update(p,1.0f/30)==0);rhi_frame_begin(NULL);
            static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);pr_draw(p,960,720);
            if(f==59){char out[768];snprintf(out,sizeof out,"%s/stats-%s.png",argv[2],kind==N2_RACE_DRAG?"drag":"lap");save(out,960,720);}
            rhi_frame_end();assert(!pr_status(p)[0]);
        }
        key(p,SDLK_ESCAPE);assert(pr_screen(p)==PR_SCREEN_RESULTS);checks+=rows[kind-1]+9;
    }
    PostRaceInfo field={.kind=N2_RACE_SPRINT,.career=1,.have_standings=1,.standing_count=4,
                        .finish_place=1,.seconds=65.72};
    strcpy(field.profile,"Driver 1");
    for(int i=0;i<4;i++) {
        snprintf(field.standing[i].name,32,"Driver %d",i+1);
        snprintf(field.standing[i].car,32,"Car %d",i+1);
        field.standing[i].place=i+1;field.standing[i].seconds=65.72+i;
    }
    field.kind=N2_RACE_DRAG;field.failed=RR_FAIL_ENGINE;
    field.standing[0].status=PR_STAND_OUT;field.standing[0].failure=RR_FAIL_ENGINE;
    field.standing[1].status=PR_STAND_OUT;field.standing[1].failure=RR_FAIL_CRASH;
    field.standing[2].status=PR_STAND_OUT;field.standing[2].failure=PR_FAIL_DISCONNECTED;
    pr_open(p,&field);
    assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"Blown Engine"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c38u),"Totaled"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c39u),"Disconnected"));checks+=3;
    RrRound projected={.count=4,.seconds=60,.done={1,1,0,0},.failed={1,0,0,0},
                       .finish_time={60,58,0,0},.progress={.5f,1,.75f,.5f}};
    assert(rr_round_project(&projected,1));
    field.standing[0].place=4;field.standing[0].seconds=projected.finish_time[0];
    for(int i=1;i<4;i++) {
        field.standing[i].place=i;field.standing[i].seconds=projected.finish_time[i];
        field.standing[i].status=PR_STAND_FINISHED;
    }
    pr_open(p,&field);
    assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"58.00"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c38u),"1:20.00"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c39u),"2:00.00"));
    /* 4.5 s of finish times, 1.75 s of gaps, then finish times again. */
    pr_update(p,4.4f);assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"58.00"));
    pr_update(p,.2f);pr_update(p,.02f);
    assert(!strcmp(pr_bound_text(p,0xa3ea9c37u),"--:--.--"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c38u),"+22.0"));
    assert(!strcmp(pr_bound_text(p,0xa3ea9c39u),"+1:02.00"));
    pr_update(p,1.8f);pr_update(p,.02f);
    assert(!strcmp(pr_bound_text(p,0xa3ea9c38u),"1:20.00"));checks+=5;
    assert(!strcmp(pr_bound_text(p,0xa3ea9c3au),"Blown Engine"));checks+=4;
    for(int f=0;f<60;f++) {
        assert(pr_update(p,1.0f/30)==0);
        rhi_frame_begin(NULL);static const float black[4]={0,0,0,1};rhi_cmd_clear_main(black,1);
        pr_draw(p,960,720);
        if(f==59){char out[768];snprintf(out,sizeof out,"%s/drag-player-dnf.png",argv[2]);save(out,960,720);}
        rhi_frame_end();assert(!pr_status(p)[0]);
    }
    field.kind=N2_RACE_SPRINT;field.failed=0;
    for(int i=0;i<4;i++) {
        field.standing[i].status=PR_STAND_FINISHED;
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
