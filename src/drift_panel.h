/* Solo Drift uses the simulation clock. The score row, milestone caption
 * and upper-left panel have independent lifetimes. */
#ifndef OPENUG2_DRIFT_PANEL_H
#define OPENUG2_DRIFT_PANEL_H
#include "race_rules.h"
#include "style_points.h"

typedef struct {
    unsigned tick, cancelled_at, comment_at, flash_at, gain_at, bank_at;
    uint32_t comment;
    float score;
    int milestone, level, flash, bright;
} DriftPanel;

/* One update per driving tick. Neither a pause nor a redraw spends game time. */
static inline void drift_panel_step(DriftPanel *p,const RrDrift *d,int car_class,
                                    const StyleConfig *config,unsigned hz) {
    if(!p || !d || !hz)return;
    ++p->tick;
    int live=d->initialized && d->state==RR_DRIFT_ACTIVE;
    int bank=d->initialized && d->state==RR_DRIFT_BANKED;
    int crash=d->initialized && d->state==RR_DRIFT_CANCELLED;
    int level=d->speed_multiplier;
    if(level<1 || level>5)level=1;
    if(level>(p->level?p->level:1))p->gain_at=p->tick;
    p->level=level;
    if(bank)p->bank_at=p->tick;
    /* 0x4c899d retains the last visible value on cancellation. */
    if(live || bank) {
        p->score=d->chain;
        p->cancelled_at=0;
    } else if(crash) {
        p->cancelled_at=p->tick;
        p->comment=0;
    } else if(!p->cancelled_at || p->tick-p->cancelled_at>hz) {
        p->score=0;
        p->cancelled_at=0;
    }
    if(p->comment && p->tick-p->comment_at>2*hz)p->comment=0;
    if(!live)p->milestone=0;
    else if(config && config->valid && p->milestone<7) {
        /* 0x56ccd0 advances at most one configured tier per step. */
        const StyleRow *row=&config->row[8+p->milestone];
        if(row->delay>0 && d->chain>row->delay) {
            ++p->milestone;
            p->comment=row->language;
            p->comment_at=p->tick;
        }
    }
    /* 0x4c87af pulses the target faster as points approach the next tier. */
    int target=rr_drift_next_target(car_class,level);
    float score=truncf(d->chain);
    p->bright=0;
    if(target>0 && score<target) {
        float interval=score>0?fminf(.5f,.05f*((float)target/score)):.5f;
        if((float)(p->tick-p->flash_at)/hz>interval) {
            p->flash=!p->flash;
            p->flash_at=p->tick;
        }
        p->bright=p->flash;
    }
}

/* A negative age means that the authored highlight has not started. */
static inline float drift_panel_age(const DriftPanel *p,unsigned at,unsigned hz) {
    return at && hz ? 1000.0f*(p->tick-at)/hz : -1;
}
#endif
