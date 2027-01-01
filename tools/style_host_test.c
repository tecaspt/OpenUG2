#include "style_host.h"
#include "style_popup.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>

static int last_row,last_phase,awards,popups;
void hud_style_row(Hud *hud,int row,int score,int multiplier,int phase,double now) {
    (void)hud;(void)score;(void)multiplier;(void)now;last_row=row;last_phase=phase;popups++;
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
static void shortcut_award_test(void) {
    StyleShortcuts shortcuts={0};
    unsigned char record[100]={11};
    const float bounds[]={1,1,6,6}, corners[]={1,1,6,1,6,6,1,6};
    memcpy(record+0x20,bounds,sizeof bounds);
    record[0x40]=4;record[0x42]=sizeof record;
    memcpy(record+0x44,corners,sizeof corners);
    assert(style_shortcuts_add(&shortcuts,record,sizeof record));

    StyleConfig config={.valid=1};
    put(&config,20,0,200);
    config.row[20].modes=0x49;
    const unsigned modes[]={1,8,64};
    for(size_t i=0;i<sizeof modes/sizeof *modes;i++) {
        StyleHost players[2];style_host_session(players);
        Stage1Drive drive={.nos_capacity=3,.nos_remaining=1};
        float point[2]={0,2};
        StyleHostInput in={.enabled=1,.racing=1,.dt=.1,.grounded=4,
                           .shortcuts=&shortcuts,.position_xy=point};
        awards=0;last_row=-1;
        style_shortcuts_reset(&shortcuts);
        style_host_step(&players[0],&config,modes[i],NULL,&drive,1,&in);
        assert(!awards && last_row==-1);
        point[0]=3;
        style_host_step(&players[0],&config,modes[i],NULL,&drive,1,&in);
        float fill=hud_host_style_nos(1,3,200);
        assert(awards==200 && last_row==20 && last_phase==HUD_STYLE_SHOW);
        assert(fill>1 && drive.nos_remaining==fill);
        style_host_step(&players[1],&config,modes[i],NULL,&drive,1,&in);
        style_host_recover(&players[0]);
        style_host_step(&players[0],&config,modes[i],NULL,&drive,1,&in);
        assert(awards==200 && drive.nos_remaining==fill);
        /* Disabled score rows still consume the region before dispatch. */
        style_shortcuts_reset(&shortcuts);
        style_host_step(&players[0],&config,4,NULL,&drive,1,&in);
        style_host_step(&players[0],&config,1,NULL,&drive,1,&in);
        assert(awards==200 && drive.nos_remaining==fill);
    }
    style_shortcuts_free(&shortcuts);
}
static void burnout_latch_test(void) {
    StyleConfig config={.valid=1};put(&config,26,0,10);
    config.row[26].max_multiplier=1;config.row[26].minimum=30;
    StyleHost players[2];
    Stage1Drive sample={.ready=1,.prepared=1};
    Stage1Drive nos={.nos_capacity=3,.nos_remaining=1};
    StyleHostInput in={.enabled=1,.racing=1,.dt=1,.speed=1,.elapsed=1,
                       .burnout_drive=&sample};
    sample.drivetrain.car.drive_class=DRV_CLASS_A;
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;

    /* A positive release below the row minimum still consumes the attempt. */
    style_host_session(players);awards=popups=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);

    /* Zero travel leaves the marker at zero; a later release can pay. */
    style_host_session(players);awards=popups=0;in.speed=0;
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    in.speed=4;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(awards==40 && popups==1 && last_row==26 && last_phase==HUD_STYLE_SHOW && nos.nos_remaining>1);

    /* Both driven wheels gripping contribute zero until powered slip occurs. */
    style_host_session(players);awards=popups=0;nos.nos_remaining=1;in.speed=1;
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    sample.drivetrain.wheel[0].gripping=sample.drivetrain.wheel[1].gripping=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    sample.drivetrain.wheel[0].gripping=sample.drivetrain.wheel[1].gripping=0;
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(awards==40 && popups==1 && last_row==26 && last_phase==HUD_STYLE_SHOW && nos.nos_remaining>1);
}
static void burnout_recovery_test(void) {
    StyleConfig config={.valid=1};put(&config,26,0,10);
    config.row[26].max_multiplier=1;
    StyleHost players[2];style_host_session(players);
    Stage1Drive sample={.ready=1,.prepared=1};
    Stage1Drive nos={.nos_capacity=3,.nos_remaining=1};
    StyleHostInput in={.enabled=1,.racing=1,.dt=1,.speed=2,.elapsed=1,
                       .burnout_drive=&sample};
    awards=popups=0;
    for(int armed=0;armed<2;armed++) {
        /* Bad samples would arm an idle launch or release an armed one. */
        const float slip=armed?0:1;
        for(int k=0;k<4;k++)sample.drivetrain.wheel[k].slip_speed=slip;
        sample.drivetrain.car.drive_class=-1;
        in.elapsed=1;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        sample.drivetrain.car.drive_class=DRV_CLASS_A;
        sample.drivetrain.wheel[0].slip_speed=NAN;
        style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        sample.drivetrain.wheel[0].slip_speed=slip;
        in.elapsed=NAN;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        in.elapsed=INFINITY;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        in.elapsed=-1;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        assert(players[0].burnout_metres==(armed?0:-1) && !awards && !popups);
        if(!armed) {
            in.elapsed=4.99;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
            assert(players[0].burnout_metres==0);
            style_host_recover(&players[0]);
            assert(players[0].burnout_metres==0);
        }
    }
    in.elapsed=6;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    float carried=players[0].distance;
    assert(awards==(int)(10*carried) && popups==1 && last_row==26);
    style_host_recover(&players[0]);
    in.elapsed=1;sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(awards==(int)(10*carried) && popups==1);

    style_host_session(players);
    assert(players[0].burnout_metres<0 && players[1].burnout_metres<0);
    in.elapsed=1;sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[1],&config,1,NULL,&nos,1,&in);
    assert(players[1].burnout_metres==0);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[1],&config,1,NULL,&nos,1,&in);
    assert(awards==(int)(10*carried)+40 && popups==2);
}
static void burnout_test(void) {
    StyleConfig config={.valid=1};put(&config,26,0,10);
    config.row[26].max_multiplier=1;
    StyleHost players[2];
    Stage1Drive sample={.ready=1,.prepared=1};
    Stage1Drive nos={.nos_capacity=3,.nos_remaining=1};
    StyleHostInput in={.enabled=1,.racing=1,.dt=1,.speed=1,.elapsed=1,
                       .burnout_drive=&sample};
    /* Only the driven wheels count, including gripping wheels as zero. */
    for(int cls=DRV_CLASS_A;cls<=DRV_CLASS_C;cls++) {
        style_host_session(players);awards=popups=0;nos.nos_remaining=1;
        sample.drivetrain.car.drive_class=cls;
        for(int i=0;i<4;i++)sample.drivetrain.wheel[i]=(DrvWheel){0};
        int first=cls==DRV_CLASS_C?2:0, last=cls==DRV_CLASS_A?2:4;
        for(int i=first;i<last;i++)sample.drivetrain.wheel[i].slip_speed=1;
        /* Undriven wheels must not cancel the driven wheels. */
        for(int i=0;i<4;i++)if(i<first || i>=last)sample.drivetrain.wheel[i].slip_speed=-10;
        style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        assert(!awards && !popups && nos.nos_remaining==1);
        for(int i=first;i<last;i++)sample.drivetrain.wheel[i].slip_speed=0;
        in.elapsed=6;
        style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        assert(awards==20 && popups==1 && last_row==26 && last_phase==HUD_STYLE_SHOW && nos.nos_remaining>1);
        style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
        assert(awards==20 && popups==1);
        in.elapsed=1;
    }
    sample.drivetrain.car.drive_class=DRV_CLASS_A;
    for(int i=0;i<4;i++)sample.drivetrain.wheel[i]=(DrvWheel){0};
    style_host_session(players);awards=popups=0;nos.nos_remaining=1;
    /* Equality, grip, and signed cancellation cannot arm. */
    sample.drivetrain.wheel[0].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in); /* mean .5 */
    sample.drivetrain.wheel[1].slip_speed=1;
    sample.drivetrain.wheel[1].gripping=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in); /* mean .5 */
    sample.drivetrain.wheel[1].gripping=0;
    sample.drivetrain.wheel[1].slip_speed=-1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    /* Missing and unready samples cannot arm. */
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    in.burnout_drive=NULL;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    in.burnout_drive=&sample;sample.ready=0;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.ready=1;sample.prepared=0;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.prepared=1;in.elapsed=5;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    /* Arm, then invalid and equal samples must not pay or disarm. */
    style_host_session(players);
    in.elapsed=1;sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    in.burnout_drive=NULL;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    in.burnout_drive=&sample;sample.ready=0;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.ready=1;sample.prepared=0;style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.prepared=1;sample.drivetrain.wheel[0].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    sample.drivetrain.wheel[0].slip_speed=0;in.elapsed=6;
    style_host_step(&players[1],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups);
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    int paid=awards;
    assert(paid>0 && paid==(int)(10*players[0].distance) && popups==1 && nos.nos_remaining>1);
    /* A completed launch cannot rearm even if the clock jumps back. */
    in.elapsed=1;sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(awards==paid && popups==1);
    style_host_session(players);awards=popups=0;nos.nos_remaining=1;
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,4,NULL,&nos,1,&in);
    assert(!awards && !popups && nos.nos_remaining==1);
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(!awards && !popups);
    style_host_session(players);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=1;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    sample.drivetrain.wheel[0].slip_speed=sample.drivetrain.wheel[1].slip_speed=0;
    style_host_step(&players[0],&config,1,NULL,&nos,1,&in);
    assert(awards==20 && popups==1 && nos.nos_remaining>1);
}
int main(void) {
    burnout_latch_test();
    burnout_recovery_test();
    burnout_test();
    shortcut_award_test();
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
