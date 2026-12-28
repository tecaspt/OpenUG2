#include "style_host.h"
#include "style_popup.h"
#include <assert.h>
#include <stdio.h>

static int last_row,last_phase,awards;
void hud_style_row(Hud *hud,int row,int score,int multiplier,int phase,double now) {
    (void)hud;(void)score;(void)multiplier;(void)now;last_row=row;last_phase=phase;
}
void hud_style_award(Hud *hud,int points,double now) {
    (void)hud;(void)now;awards+=points;
}
static void put(StyleConfig *c,int row,int timed,float value) {
    c->row[row]=(StyleRow){.id=(unsigned char)row,.modes=1,.timed=(unsigned char)timed,
        .max_multiplier=3,.multiplier_step=1,.rate=value,.flags={255}};
}
static void pause_and_restart_test(const StyleConfig *config) {
    StyleHost players[2];style_host_session(players);
    Stage1Drive drive={.nos_capacity=3,.nos_remaining=1};
    StyleHostInput in={.enabled=1,.dt=.1,.speed=30,.grounded=4,.drafting=1,.contact=11};
    awards=0;
    for(int i=0;i<5;i++) {
        in.now_ms=(i+1)*100;
        style_host_step(&players[0],config,1,NULL,&drive,1,&in);
        in.contact=0;
    }
    assert(last_row==36 && last_phase==HUD_STYLE_SHOW && !awards);
    assert(!players[0].clean_section && !players[0].clean_lap);
    {
        StyleHost saved=players[0];
        players[1].best_position=3;players[1].clean_lap=0;players[1].row[36].state=STYLE_VISIBLE;
        players[0].best_position=2;players[0].jturn=1;
        style_host_recover(&players[0]);
        assert(players[0].best_position==2 && !players[0].clean_section && !players[0].clean_lap);
        assert(players[0].last_contact==saved.last_contact && players[0].last_heavy==saved.last_heavy);
        assert(players[0].row[36].state==STYLE_IDLE && !players[0].jturn);
        assert(players[1].best_position==3 && !players[1].clean_lap && players[1].row[36].state==STYLE_VISIBLE);
        players[0]=saved;
    }
    StylePopupQueue queue={0};StylePopupEntry entry;
    assert(style_popup_feed(&queue,36,100,1,HUD_STYLE_SHOW,1,in.now_ms));
    /* No simulation step while paused, even if wall time passes. */
    HudState hud_state={.clock_ms=10000,.style_clock_ms=in.now_ms,.have_style_clock=1};
    assert(style_popup_take(&queue,hud_style_clock(&hud_state),0,0,&entry) && entry.row==36);
    hud_state.have_style_clock=0;assert(hud_style_clock(&hud_state)==10000);
    in.section=1;in.drafting=0;
    for(int i=0;i<6;i++) {
        in.now_ms+=100;
        style_host_step(&players[0],config,1,NULL,&drive,1,&in);
        if(!i)assert(!awards); /* the dirty section stayed dirty while paused */
        in.section=0;
    }
    assert(awards>0 && drive.nos_remaining>1);
    assert(players[0].clean_section && !players[0].clean_lap);
    assert(last_row==36 && last_phase==HUD_STYLE_BANK);
    players[1].clean_section=0;players[1].best_position=2;
    style_host_session(players);
    for(int p=0;p<2;p++)assert(players[p].clean_section && players[p].clean_lap &&
                               !players[p].best_position && players[p].row[36].state==STYLE_IDLE);
}
static void tick_awards_test(void) {
    StyleConfig config={.valid=1};put(&config,23,0,100);put(&config,16,0,-100);
    config.row[23].max_multiplier=1;config.row[16].max_multiplier=1;
    config.row[16].minimum=-100;config.row[23].flags[0]=2;
    StyleHost players[2];style_host_session(players);
    Stage1Drive drive={.nos_capacity=3,.nos_remaining=2};
    StyleHostInput in={.enabled=1,.racing=1,.dt=.1,.grounded=4};
    awards=0;in.lap_end_tick=100;
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(!awards && players[0].best_lap_ticks==100);
    in.lap_end_tick=200;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    in.lap_end_tick=310;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(!awards && players[0].best_lap_ticks==100);
    in.contact=11;in.lap_end_tick=400;
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==100 && last_row==23 && !players[0].clean_lap);
    style_host_recover(&players[0]);
    assert(players[0].last_lap_tick==400 && players[0].best_lap_ticks==90);
    in.lap_end_tick=480;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    in.lap_end_tick=550;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==200 && players[0].best_lap_ticks==70); /* limit */
    in.lap_end_tick=100;style_host_step(&players[1],&config,1,NULL,&drive,1,&in);
    in.lap_end_tick=190;style_host_step(&players[1],&config,4,NULL,&drive,1,&in);
    assert(awards==200 && players[1].best_lap_ticks==90);
    in.lap_end_tick=270;style_host_step(&players[1],&config,1,NULL,&drive,1,&in);
    assert(awards==300 && players[1].row[23].occurrences==1);
    in.lap_end_tick=0;in.contact=0;in.traffic_hit_tick=1;
    float before=drive.nos_remaining;
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==200 && last_row==16 && drive.nos_remaining<before);
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    in.traffic_hit_tick=91;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    in.traffic_hit_tick=181;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==200); /* each contact refreshes the quiet period */
    in.traffic_hit_tick=272;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==100);
    in.traffic_hit_tick=1;style_host_step(&players[1],&config,4,NULL,&drive,1,&in);
    assert(awards==100 && players[1].last_traffic_tick==1);
    in.traffic_hit_tick=92;style_host_step(&players[1],&config,1,NULL,&drive,1,&in);
    assert(!awards);
    in.racing=0;in.lap_end_tick=1000;in.traffic_hit_tick=1000;
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    in.racing=1;in.enabled=0;style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(players[0].last_lap_tick==550 && players[0].last_traffic_tick==272);
    style_host_session(players);
    assert(!players[0].last_lap_tick && !players[0].best_lap_ticks && !players[0].last_traffic_tick &&
           !players[1].last_lap_tick && !players[1].last_traffic_tick);
    in.enabled=1;in.lap_end_tick=100;in.traffic_hit_tick=1;
    style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
    assert(awards==-100 && players[0].best_lap_ticks==100);
}
static void finish_players_test(void) {
    StyleConfig config={.valid=1};put(&config,36,1,160);
    config.row[36].minimum=30;config.row[36].grace=.3f;config.row[36].delay=.1f;
    /* Use exactly representable factors within the live .9 drafting limit. */
    const int finish[][2]={{5,5},{5,6},{6,5}};
    StyleHost players[2];
    Stage1Drive drives[2]={{.nos_capacity=3},{.nos_capacity=3}};
    StyleHostInput in={.enabled=1,.dt=.1,.speed=30,.grounded=4};
    for(int test=0;test<3;test++) {
        style_host_session(players);awards=0;
        drives[0].nos_remaining=drives[1].nos_remaining=1;
        for(int tick=1;tick<=7;tick++) {
            int banked=0;
            for(int p=0;p<2;p++) {
                int end=finish[test][p],rate=p?8:12;
                StyleState *row=&players[p].row[36];
                if(tick<=end) {
                    in.now_ms=tick*100;in.drafting=p?.5f:.75f;
                    style_host_step(&players[p],&config,1,NULL,&drives[p],1,&in);
                }
                if(tick>=end) {
                    if(tick==end)assert(row->state==STYLE_VISIBLE && row->score==rate*end);
                    style_host_finish(&players[p],&config,NULL,&drives[p],1,tick*100);
                    banked+=rate*end;
                    assert(row->state==STYLE_IDLE && row->best_score==rate*end);
                    assert(drives[p].nos_remaining>1);
                } else {
                    assert(!row->best_score && drives[p].nos_remaining==1);
                    if(tick>=5)assert(row->state==STYLE_VISIBLE);
                }
            }
            assert(awards==banked);
        }
    }

    /* Recovery cancels only P2's new draft and preserves both previous banks. */
    int previous=awards;
    float fuel=drives[1].nos_remaining;
    for(int tick=8;tick<=12;tick++)for(int p=0;p<2;p++) {
        in.now_ms=tick*100;in.drafting=p?.5f:.75f;
        style_host_step(&players[p],&config,1,NULL,&drives[p],1,&in);
    }
    assert(players[0].row[36].state==STYLE_VISIBLE && players[1].row[36].state==STYLE_VISIBLE);
    players[1].clean_lap=0;players[1].best_position=2;players[1].best_lap_ticks=400;
    style_host_recover(&players[1]);
    assert(players[1].row[36].state==STYLE_IDLE && players[1].row[36].best_score==40);
    assert(!players[1].clean_lap && players[1].best_position==2 && players[1].best_lap_ticks==400);
    assert(players[0].row[36].state==STYLE_VISIBLE && players[0].row[36].best_score==72);
    style_host_finish(&players[1],&config,NULL,&drives[1],1,1300);
    assert(awards==previous && drives[1].nos_remaining==fuel);
    style_host_finish(&players[0],&config,NULL,&drives[0],1,1300);
    assert(awards>previous);
}
int main(void) {
    StyleConfig config={.valid=1};put(&config,15,0,100);put(&config,18,0,150);
    put(&config,19,0,500);put(&config,36,1,100);
    config.row[36].minimum=50;config.row[36].grace=.3f;config.row[36].delay=.1f;
    pause_and_restart_test(&config);
    tick_awards_test();
    finish_players_test();
    awards=0;
    StyleHost host;style_host_reset(&host);
    Stage1Drive drive={.nos_capacity=3,.nos_remaining=1};
    StyleHostInput in={.enabled=1,.dt=.1,.speed=3,.burning=1,.throttle=0,.grounded=4};
    style_host_step(&host,&config,1,NULL,&drive,1,&in);
    assert(awards==100 && last_row==15 && last_phase==HUD_STYLE_SHOW && drive.nos_remaining>1);
    style_host_step(&host,&config,1,NULL,&drive,1,&in);assert(awards==100);
    in.burning=0;in.section=1;in.contact=11;
    style_host_step(&host,&config,1,NULL,&drive,1,&in);assert(awards==100);
    in.contact=0;style_host_step(&host,&config,1,NULL,&drive,1,&in);assert(awards==250);
    in.section=0;in.lap=1;
    style_host_step(&host,&config,1,NULL,&drive,1,&in);assert(awards==250);
    style_host_step(&host,&config,1,NULL,&drive,1,&in);assert(awards==750);
    style_host_reset(&host);awards=0;in=(StyleHostInput){.enabled=1,.dt=.1,.speed=30,
        .grounded=4,.drafting=1};
    for(int i=0;i<5;i++)style_host_step(&host,&config,1,NULL,&drive,1,&in);
    assert(last_row==36 && last_phase==HUD_STYLE_SHOW && !awards);
    in.drafting=0;for(int i=0;i<6;i++)style_host_step(&host,&config,1,NULL,&drive,1,&in);
    assert(last_row==36 && last_phase==HUD_STYLE_BANK && awards>0);
    style_host_reset(&host);awards=0;in.burning=1;in.speed=0;
    style_host_step(&host,&config,4,NULL,&drive,1,&in);assert(!awards);
    StyleHost second;style_host_reset(&second);awards=0;
    in=(StyleHostInput){.enabled=1,.dt=.1,.speed=3,.burning=1,.grounded=4};
    style_host_step(&host,&config,1,NULL,&drive,1,&in);
    assert(!awards); /* host's nitrous edge was consumed in the disabled mode */
    style_host_step(&second,&config,1,NULL,&drive,1,&in);assert(awards==100);
    in.burning=0;in.contact=10;in.section=1;
    style_host_step(&second,&config,1,NULL,&drive,1,&in);assert(awards==250);
    puts("style_host_test: PASS");return 0;
}
