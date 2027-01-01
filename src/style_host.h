/* Local simulation adapter for confirmed style inputs. */
#ifndef OPENUG2_STYLE_HOST_H
#define OPENUG2_STYLE_HOST_H
#include "style_points.h"
#include "style_shortcuts.h"
#include "hud.h"
#include "hud_host.h"
#include "drive_stage1.h"

typedef struct {
    StyleState row[STYLE_ROW_COUNT];
    double now,last_contact,last_heavy;
    int initialized,event,mode,nitrous,best_position,section,lap;
    int clean_section,clean_lap;
    int last_lap_tick,best_lap_ticks,last_traffic_tick;
    int jturn;
    StyleSpin spin;
    double distance;
    float burnout_metres;
} StyleHost;
static inline void style_host_reset(StyleHost *s) {
    *s=(StyleHost){.burnout_metres=-1,.last_contact=-1e9,.last_heavy=-1e9,.clean_section=1,.clean_lap=1};
}
/* Clock resets for menus leave scoring intact; a new session clears both players. */
static inline void style_host_session(StyleHost s[2]) {
    for(int p=0;p<2;p++)style_host_reset(&s[p]);
}
/* A recovery cancels in-flight tricks, keeping earned and race history. */
static inline void style_host_recover(StyleHost *s) {
    for(int row=0;row<STYLE_ROW_COUNT;row++)s->row[row].state=STYLE_IDLE;
    s->jturn=0;s->spin=(StyleSpin){0};
}
static inline void style_host_event(Hud *hud,Stage1Drive *drive,int nos_allowed,int row,
                                    StyleEvent event,double now_ms) {
    if(!event.phase)return;
    hud_style_row(hud,row,event.score,event.multiplier,event.phase==STYLE_EV_IMMEDIATE?HUD_STYLE_SHOW:event.phase,now_ms);
    if(event.delta) {
        if(drive && nos_allowed && drive->nos_capacity>0)
            drive->nos_remaining=hud_host_style_nos(drive->nos_remaining,drive->nos_capacity,event.delta);
        hud_style_award(hud,event.delta,now_ms);
    }
}
static inline void style_host_instant(StyleHost *s,const StyleConfig *config,unsigned mode,
        Hud *hud,Stage1Drive *drive,int nos_allowed,int row,double factor,double now_ms) {
    const StyleRow *r=style_config_row(config,row,mode);
    if(r)style_host_event(hud,drive,nos_allowed,row,style_immediate(&s->row[row],r,factor),now_ms);
}
static inline void style_host_timed(StyleHost *s,const StyleConfig *config,unsigned mode,
        Hud *hud,Stage1Drive *drive,int nos_allowed,int row,int active,double factor,int crash,
        double distance,double dt,double now_ms) {
    const StyleRow *r=style_config_row(config,row,mode);
    if(r)style_host_event(hud,drive,nos_allowed,row,
        style_timed_step(&s->row[row],r,s->now,dt,active,factor,crash,distance),now_ms);
}
static inline void style_host_finish(StyleHost *s,const StyleConfig *config,Hud *hud,
                                    Stage1Drive *drive,int nos_allowed,double now_ms) {
    if(!s || !config || !config->valid)return;
    for(int row=0;row<STYLE_ROW_COUNT;row++)
        style_host_event(hud,drive,nos_allowed,row,style_finish(&s->row[row],&config->row[row],s->now),now_ms);
}
typedef struct {
    int enabled,racing,position,entrants,burning,grounded,section,lap;
    int legacy_slide,lap_end_tick,traffic_hit_tick;
    StyleShortcuts *shortcuts;
    const float *position_xy;
    const Stage1Drive *burnout_drive;
    double elapsed,dt,now_ms;
    float speed,forward,slip,yaw_rate,heading,throttle,contact,drafting;
} StyleHostInput;
/* The racer starts at -1, waits at zero and latches the distance on
   release (0x5f770b–0x5f781f). A missing physics sample is never grip. */
static inline int style_host_burnout(StyleHost *s,const StyleHostInput *in) {
    const Stage1Drive *d=in->burnout_drive;
    if(!d || !d->ready || !d->prepared || s->burnout_metres>0 ||
       !isfinite(in->elapsed) || in->elapsed<0)return 0;
    int cls=d->drivetrain.car.drive_class;
    if(cls!=DRV_CLASS_A && cls!=DRV_CLASS_B && cls!=DRV_CLASS_C)return 0;
    int first=cls==DRV_CLASS_C?2:0, end=cls==DRV_CLASS_A?2:4;
    float sum=0;
    for(int k=first;k<end;k++) {
        const DrvWheel *w=&d->drivetrain.wheel[k];
        if(!w->gripping)sum+=w->slip_speed;
    }
    if(!isfinite(sum))return 0;
    float mean=sum/(end-first);
    if(s->burnout_metres<0) {
        if(in->elapsed<5 && mean>.5f)s->burnout_metres=0;
        return 0;
    }
    if(mean>=.5f)return 0;
    s->burnout_metres=(float)s->distance;
    return s->burnout_metres>0;
}
static inline void style_host_step(StyleHost *s,const StyleConfig *config,unsigned mode,
        Hud *hud,Stage1Drive *drive,int nos_allowed,const StyleHostInput *in) {
    if(!s || !in || !in->enabled || !config || !config->valid ||
       !isfinite(in->dt) || in->dt<=0 || !isfinite(in->speed))return;
    s->now+=in->dt;s->distance+=fmaxf(0,in->speed)*in->dt;
    if(style_host_burnout(s,in))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,26,s->burnout_metres,in->now_ms);
    if(in->contact>3)s->last_contact=s->now;
    if(in->contact>5)s->last_heavy=s->now;
    if(in->contact>10)s->clean_lap=s->clean_section=0;
    if(in->racing && in->lap_end_tick>0 && in->lap_end_tick>s->last_lap_tick) {
        int ticks=in->lap_end_tick-s->last_lap_tick;
        if(s->best_lap_ticks && ticks<s->best_lap_ticks)
            style_host_instant(s,config,mode,hud,drive,nos_allowed,23,1,in->now_ms);
        if(!s->best_lap_ticks || ticks<s->best_lap_ticks)s->best_lap_ticks=ticks;
        s->last_lap_tick=in->lap_end_tick;
    }
    if(in->racing && in->traffic_hit_tick>0 && in->traffic_hit_tick>s->last_traffic_tick) {
        if(!s->last_traffic_tick || in->traffic_hit_tick-s->last_traffic_tick>1.5*PHYS_TICKRATE)
            style_host_instant(s,config,mode,hud,drive,nos_allowed,16,1,in->now_ms);
        s->last_traffic_tick=in->traffic_hit_tick;
    }
    int activation=in->burning && !s->nitrous;s->nitrous=!!in->burning;
    if(style_spray_show(activation,in->burning,in->throttle,in->speed))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,15,1,in->now_ms);
    if(style_head_start(in->racing,in->entrants,in->elapsed,in->position,in->speed))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,24,1,in->now_ms);
    int gain=style_gain_position(in->racing,in->elapsed,in->position,&s->best_position);
    if(gain)style_host_instant(s,config,mode,hud,drive,nos_allowed,gain,1,in->now_ms);
    if(in->section) {
        if(s->clean_section)style_host_instant(s,config,mode,hud,drive,nos_allowed,18,1,in->now_ms);
        else style_chain_reset(&s->row[18]);
        s->clean_section=1;
    }
    if(in->lap) {
        if(s->clean_lap)style_host_instant(s,config,mode,hud,drive,nos_allowed,19,1,in->now_ms);
        else style_chain_reset(&s->row[19]);
        s->clean_lap=1;
        if(in->position==1)style_host_instant(s,config,mode,hud,drive,nos_allowed,17,1,in->now_ms);
        else style_chain_reset(&s->row[17]);
    }
    if(style_shortcuts_claim(in->shortcuts,in->position_xy))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,20,1,in->now_ms);
    if(style_jturn_step(&s->jturn,1,in->grounded,s->now-s->last_contact,in->forward,in->speed))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,25,1,in->now_ms);
    if(style_spin_step(&s->spin,1,in->grounded,in->yaw_rate,in->heading))
        style_host_instant(s,config,mode,hud,drive,nos_allowed,22,1,in->now_ms);
    float draft=style_drafting_factor(1,in->speed,in->drafting);
    style_host_timed(s,config,mode,hud,drive,nos_allowed,36,draft>0,draft,0,s->distance,in->dt,in->now_ms);
    int reverse=style_reverse(1,in->forward);
    style_host_timed(s,config,mode,hud,drive,nos_allowed,37,reverse,1,
                     s->now-s->last_contact<=.3,s->distance,in->dt,in->now_ms);
    if(!in->legacy_slide) {
        float factor=style_powerslide_factor(1,in->speed,in->slip,in->grounded);
        style_host_timed(s,config,mode,hud,drive,nos_allowed,34,factor>0,factor,
                         s->now-s->last_heavy<=.1,s->distance,in->dt,in->now_ms);
    }
}
#endif
