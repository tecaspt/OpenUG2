#include "hud_race.h"
#include "race.h"
#include "asset_chunks.h"
#include "ugui/ugui_codec.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <limits.h>
#include <math.h>
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

const char *hud_race_package(int kind) {
    switch(kind) {
    case N2_RACE_STREETX:return "HUD_Short_Track.fng";
    case N2_RACE_DRAG:return "HUD_Drag.fng";
    case N2_RACE_DRIFT:return "HUD_Drift.fng";
    default:return "HUD_SingleRace.fng";
    }
}

typedef struct { const char *name; HaPackage package; int found,bad; HudPackageVisitor visit; void *context; } PackageRead;
static int package_chunk(const unsigned char *data,uint32_t tag,long beg,long end,void *context) {
    PackageRead *r=context;
    if(tag!=0x30203 && tag!=0x30210)return !!(tag&0x80000000u);
    if(r->bad)return 0;
    const unsigned char *body=data+beg;size_t len=(size_t)(end-beg);
    if(tag==0x30210){if(len<4){r->bad=1;return 0;}body+=4;len-=4;}
    unsigned char *decoded=NULL;size_t decoded_len=0;
    /* HUD packages are small; reject decompression bombs before allocation. */
    if(ug_codec_detect(body,len)!=UG_CODEC_NONE && asset_chunk_u32(body+8)>4*1024*1024){r->bad=1;return 0;}
    /* HUFF also carries an independent 24-bit stream size. */
    if(ug_codec_detect(body,len)==UG_CODEC_HUFF){
        if(len<21){r->bad=1;return 0;}
        size_t at=18+((body[16]&1)?3:0);
        if(len<at+3 || ((unsigned)body[at]<<16|(unsigned)body[at+1]<<8|body[at+2])>4*1024*1024){r->bad=1;return 0;}
    }
    char error[128];int result=ug_decompress(body,len,&decoded,&decoded_len,error,sizeof error);
    if(!result){r->bad=1;return 0;}
    if(result==1){body=decoded;len=decoded_len;}
    if(len>4*1024*1024 || len<8){free(decoded);r->bad=1;return 0;}
    unsigned char *wrapped=malloc(len+8);
    if(!wrapped){free(decoded);r->bad=1;return 0;}
    uint32_t header[]={0x30203,(uint32_t)len};
    for(int j=0;j<2;j++)for(int k=0;k<4;k++)wrapped[j*4+k]=(unsigned char)(header[j]>>(8*k));
    memcpy(wrapped+8,body,len);
    HaPackage candidate={0};
    if(ha_package_select(wrapped,len+8,r->name,&candidate)) {
        if(r->found){ha_free(&candidate);r->bad=1;}
        else {
            r->package=candidate;r->found=1;
            if(r->visit)r->visit(body,len,r->context);
        }
    }
    free(wrapped);free(decoded);return 0;
}
int hud_race_package_read(const unsigned char *data,size_t len,const char *name,HaPackage *out) {
    return hud_race_package_visit(data,len,name,out,NULL,NULL);
}
int hud_race_package_visit(const unsigned char *data,size_t len,const char *name,HaPackage *out,
                           HudPackageVisitor visit,void *context) {
    if(!out){return 0;}memset(out,0,sizeof *out);
    if(!data||!name||!len||len>LONG_MAX)return 0;
    PackageRead read={.name=name,.visit=visit,.context=context};
    if(!asset_chunks_walk(data,0,(long)len,package_chunk,&read)||read.bad||!read.found){ha_free(&read.package);return 0;}
    *out=read.package;return 1;
}

void hud_race_clock_step(HudRaceClock *c,int event,int phase,double dt) {
    if(!c)return;
    if(event<0||phase<0||phase>2){memset(c,0,sizeof *c);return;}
    if(!c->active || c->event!=event || (phase==0&&c->phase!=0) || (phase==1&&c->phase==2))
        *c=(HudRaceClock){.active=1,.event=event};
    if(phase==1&&isfinite(dt)&&dt>0&&dt<=1)c->elapsed+=dt;
    c->phase=phase;
}
int hud_race_time(double seconds,char out[64]) {
    out[0]=0;if(!isfinite(seconds)||seconds<0||seconds>=360000)return 0;
    unsigned cs=(unsigned)floor(seconds*100+1e-6);
    if(cs>=360000)snprintf(out,64,"%02u:%02u:%02u.%02u",cs/360000,cs/6000%60,cs/100%60,cs%100);
    else snprintf(out,64,"%02u:%02u.%02u",cs/6000,cs/100%60,cs%100);
    return 1;
}
int hud_race_leaderboard_names(double seconds) {
    return isfinite(seconds) && seconds>=0 && fmod(seconds,12.0)>=10.0;
}
uint32_t hud_race_leaderboard_script(int player) {
    return ha_hash(player?"SetPlayerColor":"Init");
}
int hud_race_track_time(const HudTrackTime *profile,double progress,double *seconds) {
    if(!profile||!seconds||!isfinite(progress)||!isfinite(profile->lap_time)||profile->lap_time<0)return 0;
    if(progress<0)progress=0;
    double lap=floor(progress),fraction=progress-lap;
    int bin=(int)(fraction*256.0);
    if(bin<0||bin>=256||!isfinite(profile->rate[bin])||profile->rate[bin]<=0||
       !isfinite(profile->elapsed[bin]))return 0;
    double t=lap*profile->lap_time+profile->elapsed[bin]+(fraction-bin/256.0)/profile->rate[bin];
    if(!isfinite(t))return 0;
    *seconds=t;return 1;
}
int hud_race_text(const HudState *s,int field,char out[64]) {
    out[0]=0;if(!s||!s->racing)return 0;
    int position=s->position>0&&s->cars>=s->position;
    switch(field) {
    case HR_POSITION:if(position)snprintf(out,64,"%d",s->position);break;
    case HR_ORDINAL:if(position){int x=s->position%100;snprintf(out,64,"%s",x>=11&&x<=13?"th":x%10==1?"st":x%10==2?"nd":x%10==3?"rd":"th");}break;
    case HR_CARS:if(position)snprintf(out,64,"/%d",s->cars);break;
    case HR_LAP_LABEL:
        if(s->race_kind!=N2_RACE_DRAG&&(s->circuit||isfinite(s->sprint_progress)))
            snprintf(out,64,"%s",s->circuit?"Laps":"Complete");
        break;
    case HR_LAP:
        if(s->race_kind==N2_RACE_DRAG)break;
        if(s->circuit&&s->lap>0&&s->laps>0)snprintf(out,64,"%d",s->lap>s->laps?s->laps:s->lap);
        else if(!s->circuit&&isfinite(s->sprint_progress))snprintf(out,64,"%d%%",(int)(fminf(1,fmaxf(0,s->sprint_progress))*100));
        break;
    case HR_LAPS:if(s->circuit&&s->laps>0&&s->race_kind!=N2_RACE_DRAG)snprintf(out,64,"/%d",s->laps);break;
    case HR_TIME_LABEL:if(s->have_race_time&&s->race_kind!=N2_RACE_DRIFT)snprintf(out,64,"Time:");break;
    case HR_TIME:if(s->have_race_time&&s->race_kind!=N2_RACE_DRIFT)hud_race_time(s->elapsed_seconds,out);break;
    case HR_BANNER:
        /* M11: a split-screen half ends before the other, so the host may name that
           half's end-of-race text; 1P never sets it and the chain below is unchanged. */
        if(s->race_over_text && s->race_over_text[0])snprintf(out,64,"%s",s->race_over_text);
        else if(s->notice && s->notice[0])snprintf(out,64,"%s",s->notice);
        else if(s->race_phase==HUD_RACE_COUNTDOWN&&isfinite(s->countdown_seconds)&&s->countdown_seconds>0&&s->countdown_seconds<=3)
            snprintf(out,64,"%d",(int)ceil(s->countdown_seconds));
        else if(s->race_phase==HUD_RACE_RUNNING&&s->have_race_time&&s->elapsed_seconds>=0&&s->elapsed_seconds<.4)snprintf(out,64,"GO!");
        else if(s->race_phase==HUD_RACE_FINISHED) {
            if(position && s->position==1 && s->have_race_time && s->race_kind!=N2_RACE_DRIFT) {
                char time[64];
                if(hud_race_time(s->elapsed_seconds,time))
                    snprintf(out,64,"Winner!\nYour time: %.40s",time[0]=='0'?time+1:time);
                else snprintf(out,64,"Winner!");
            } else snprintf(out,64,"%s",position&&s->position==1?"WINNER":"FINISHED");
        }
        else if(s->race_phase==HUD_RACE_FAILED)snprintf(out,64,"%s",s->engine_failed?"ENGINE BLOWN":"RACE OVER");
        break;
    case HR_DRIFT_CHAIN:if(s->race_kind==N2_RACE_DRIFT&&isfinite(s->drift_chain)&&s->drift_chain>0)snprintf(out,64,"%.0f",fminf(1e9f,s->drift_chain));break;
    case HR_DRIFT_TOTAL:if(s->race_kind==N2_RACE_DRIFT&&isfinite(s->drift_score)&&s->drift_score>=0)snprintf(out,64,"%.0f",fminf(1e9f,s->drift_score));break;
    case HR_DRIFT_TOTAL_LABEL:if(s->race_kind==N2_RACE_DRIFT)snprintf(out,64,"Total:");break;
    case HR_DRIFT_ANGLE:if(s->race_kind==N2_RACE_DRIFT&&isfinite(s->drift_angle))snprintf(out,64,"%.0f",fminf(180,fabsf(s->drift_angle)));break;
    case HR_SHIFT_GRADE:
        if(s->race_kind==N2_RACE_DRAG&&isfinite(s->shift_quality_seconds)&&s->shift_quality_seconds>0&&
           s->shift_quality_key&&s->shift_quality_text&&s->shift_quality_text[0])snprintf(out,64,"%s",s->shift_quality_text);
        break;
    case HR_DRIFT_MULTIPLIER:
        if(s->race_kind==N2_RACE_DRIFT&&isfinite(s->drift_chain)&&s->drift_chain>0&&isfinite(s->drift_multiplier)){
            int m=(int)floorf(s->drift_multiplier);snprintf(out,64,"X%d",m<1?1:m>5?5:m);}
        break;
    }
    return out[0]!=0;
}
uint32_t hud_race_field_key(int kind,int field) {
    /* Opaque object-name identifiers read from the supplied HUD packages. */
    static const uint32_t keys[HR_FIELD_COUNT]={0x9c183bf8,0x44f24239,0x3bbd6268,
        0x8b7e6ea1,0x57f0e3a5,0xf2685238,0x05092833,0x30d9802e,0xa7806ddb,
        0x6a4beef0,0x39dfbebd,0x576e3eed,0xb5c6103b,
        0x66842662,0xe5d37182};
    if(field<0||field>=HR_FIELD_COUNT)return 0;
    if(kind==N2_RACE_DRAG && field==HR_TIME)return 0x657cb989;
    return keys[field];
}

int hud_race_map_point(const HaMapFrame*f,double x,double y,double out[2]) {
    if(!f||!f->enabled||!isfinite(x)||!isfinite(y)||!isfinite(f->heading)||
       !isfinite(f->window)||f->window<=0||f->size[0]<=0||f->size[1]<=0)return 0;
    double c=cos(f->heading),s=sin(f->heading),dx=x-f->world[0],dy=-(y-f->world[1]);
    double lx=(c*dx+s*dy)/f->window*f->size[0],ly=(-s*dx+c*dy)/f->window*f->size[1];
    out[0]=f->center[0]+f->basis[0]*lx+f->basis[2]*ly;
    out[1]=f->center[1]+f->basis[1]*lx+f->basis[3]*ly;
    return isfinite(out[0])&&isfinite(out[1]);
}

int hud_race_shift_visible(const HudState *s) {
    if (!s->have_rpm || !s->have_shift_rpm) return 0;
    float rpm=hud_race_tach_rpm(s);
    if (!s->have_shift_window) return ha_retail_shift_visible(rpm,s->shift_rpm);
    return isfinite(rpm) && s->shift_rpm>0.0f &&
           rpm > s->shift_rpm - 0.95f * (double)s->shift_window;
}

/* 0x594f20, with the quantization flag clear at 0x4c77bc. The
 * negative result also survives quantization when a shift is attempted. */
float hud_race_drag_quality(float rpm,float optimal,float window) {
    if (!isfinite(window) || window<=0.0f || !isfinite(rpm) || !isfinite(optimal)) return 0.0f;
    double delta = (float)(optimal - rpm);
    double early = 0.95f * (double)window;
    if (delta>=0.0) return (float)fmax(0.0,1.0-delta/early);
    return -delta<window-early ? 1.0f : -1.0f;
}

int hud_race_drag_pulse(const HudState *s, const unsigned char authored[4],
                        unsigned char tint[4]) {
    float rpm=hud_race_tach_rpm(s);
    if (tint) memcpy(tint, authored, 4);
    if (!s->have_rpm || !isfinite(rpm) || s->gear_change_in_progress ||
        s->engine_failed) return HUD_DRAG_PULSE_OFF;
    if (!s->have_shift_window)
        return s->shift_ready ? HUD_DRAG_PULSE_BLUE : HUD_DRAG_PULSE_OFF;
    if (!s->have_shift_rpm || !isfinite(s->shift_rpm) || s->shift_rpm<=0.0f)
        return HUD_DRAG_PULSE_OFF;
    float window = s->shift_window;
    float quality = hud_race_drag_quality(rpm,s->shift_rpm,window);
    if (quality == -1.0f) {
        if (tint) memcpy(tint, (const unsigned char[]){128,0,0,255}, 4);
        return HUD_DRAG_PULSE_RED;
    }
    if (quality > 0.5f) {
        if (tint) memcpy(tint, (const unsigned char[]){0,255,0,255}, 4);
        return HUD_DRAG_PULSE_GREEN;
    }

    /* 0x4c7804 and 0x4c7a13: inclusive cutoff, then the blue tint ramp. */
    float cutoff = s->shift_rpm - fmaxf(window, 500.0f);
    if (quality == 0.0f && rpm < cutoff) return HUD_DRAG_PULSE_OFF;
    static const unsigned char blue[4] = {0,128,192,255};
    if (tint && cutoff > 0.0f) {
        float mix = (rpm - cutoff) / (0.5f * cutoff);
        for (int i=0; i<4; ++i)
            tint[i] = (unsigned char)fminf(255.0f, fmaxf(0.0f, authored[i] + mix * (blue[i] - authored[i])));
    }
    return HUD_DRAG_PULSE_BLUE;
}

/* Replay wins over the debug setting in both retail tach paths. */
float hud_race_tach_rpm(const HudState *s) {
    if (s->have_replay_rpm && isfinite(s->replay_rpm)) return s->replay_rpm;
    if (isfinite(s->tach_debug_rpm) && s->tach_debug_rpm > 100.0f) return s->tach_debug_rpm;
    return s->rpm;
}

uint32_t hud_race_drag_grade_key(float quality) {
    if (!isfinite(quality)) return 0;
    if (quality < 0.0f) return 0x27d75cd8u; /* Over Rev */
    if (quality == 0.0f) return 0x2303d76cu; /* Short Shift */
    if (quality > 0.5f) return 0x0598b065u; /* Perfect Shift */
    return 0x27d2dd45u;                     /* Good Shift */
}

int hud_race_drag_blink(const HudState *s, int caption_latched) {
    float rpm=hud_race_tach_rpm(s);
    return !caption_latched && s->have_rpm && isfinite(rpm) && s->have_redline_rpm && s->rpm_redline > 0.0f &&
           rpm > s->rpm_redline && s->drag_late_shift && !s->engine_failed;
}

float hud_race_drag_angle(double rpm,double maximum) {
    /* CarInfo +0x7fc/+0x800 are -43 and +43 on every installed PC row. */
    double limit=isfinite(maximum)&&maximum>0?maximum:10000;
    double fraction=isfinite(rpm)?fmin(1,fmax(0,rpm/limit)):0;
    return (float)((-43+86*fraction)*M_PI/180);
}

int hud_race_box_laps(const HudState *s) {
    return s&&s->racing&&s->circuit&&s->laps>0&&s->race_kind!=N2_RACE_DRAG;
}
int hud_race_outrun(const HudState *s,double *fraction,char text[64]) {
    if(text)text[0]=0;
    if(fraction)*fraction=0;
    if(!s||!s->have_outrun)return 0;
    if(!isfinite(s->outrun_lead_m)||!isfinite(s->outrun_goal_m)||!(s->outrun_goal_m>0))return -1;
    double gap=fabs((double)s->outrun_lead_m);
    if(fraction)*fraction=fmin(1.0,gap/s->outrun_goal_m);
    if(text){
        double display_gap=gap*(s->imperial_units?3.28f:1.0f);
        snprintf(text,64,"%d",(int)fmin(INT_MAX,display_gap));
    }
    return 1;
}
double hud_race_outrun_bar(double gap_fraction,int texture_width) {
    if(texture_width<=100)return gap_fraction;
    double fill=(gap_fraction*texture_width-1)/(texture_width-100);
    return fmin(1.0,fmax(0.0,fill));
}
double hud_race_icon_angle(double map_heading,double world_heading) {
    if(!isfinite(map_heading)||!isfinite(world_heading))return 0;
    double a=fmod(M_PI*.5-world_heading-map_heading,2*M_PI);
    if(a<=-M_PI)a+=2*M_PI;
    if(a>M_PI)a-=2*M_PI;
    return a;
}

void hud_race_style_enqueue(HudStyleQueue *queue,int points,double now_ms) {
    if (!points || !isfinite(now_ms) || queue->count>=sizeof queue->pending/sizeof queue->pending[0])
        return;
    queue->pending[queue->count].posted_ms=now_ms;
    queue->pending[queue->count++].crash=points<0;
}

HudStyleScript hud_race_style_next(HudStyleQueue *queue,const HudStyleScript scripts[2],
                                  int split,double now_ms,double *elapsed) {
    if (!isfinite(now_ms)) return (HudStyleScript){0};
    if (queue->active<0) {
        /* 0x4ab969–0x4ab98c: fadeout starts on the pass after admission. */
        queue->active=-queue->active;
        queue->started_ms=now_ms;
    }
    if (queue->active) {
        HudStyleScript style=scripts[queue->active-1];
        *elapsed=now_ms-queue->started_ms;
        if (style.script && *elapsed>=0 && *elapsed<style.delay_ms+style.script->length)
            return style;
        queue->active=0;
    }
    while (queue->count) {
        int crash=queue->pending[0].crash;
        double age=now_ms-queue->pending[0].posted_ms;
        --queue->count;
        memmove(queue->pending,queue->pending+1,queue->count*sizeof queue->pending[0]);
        /* 0x4da7af–0x4da804: age limit depends on local player count. */
        if (age<0 || age>(split ? 500.0 : 1000.0) || !scripts[crash].script) continue;
        queue->active=-(crash+1);
        break;
    }
    return (HudStyleScript){0};
}

/* Distances are centre-to-centre in metres. Require approach and departure,
   and suppress an entire encounter after any player vehicle contact. */
int hud_nearmiss_step(HudNearMiss *s,int present,unsigned generation,float distance,
                      float vertical,float speed,int contact) {
    if (!present || !isfinite(distance) || !isfinite(vertical) || !isfinite(speed)) {
        *s=(HudNearMiss){0}; return 0;
    }
    if (s->seen && s->generation!=generation) *s=(HudNearMiss){0};
    if (!s->active) {
        int approaching=s->seen && distance<s->previous;
        s->seen=1; s->generation=generation; s->previous=distance;
        if (approaching && distance<8.0f && fabsf(vertical)<3.0f && speed>=15.0f) {
            s->closest=distance; s->active=1; s->invalid=contact!=0;
        }
        return 0;
    }
    if (contact || speed<15.0f || fabsf(vertical)>=3.0f) s->invalid=1;
    if (distance<s->closest) s->closest=distance;
    if (distance>=8.0f) {
        int award=!s->invalid && s->closest<6.0f;
        *s=(HudNearMiss){0};
        return award;
    }
    return 0;
}
/* Provisional free-roam thresholds: speed in m/s, slip in radians, time in seconds. */
int hud_powerslide_step(HudPowerSlide *s, int enabled, float forward, float lateral, float dt) {
    if (!enabled || !isfinite(forward) || !isfinite(lateral) || !isfinite(dt) || dt<=0 ||
        forward<10.0f || fabsf(atan2f(lateral, forward))<0.20f) {
        *s=(HudPowerSlide){0}; return 0;
    }
    s->seconds+=dt;
    if (s->awarded) return 0;
    if (s->seconds>=0.5f) { s->awarded=1; return 1; }
    return 0;
}
/* UNVERIFIED extrapolation from capture frames 3126-3140 at 25.3 fps.
   After the observed increments, continue at the last observed rate. */
int hud_powerslide_score(float seconds) {
    static const int scores[]={55,61,67,73,79,84,90,95,100,104,108,111,113,115,116};
    if (!isfinite(seconds) || seconds<0.5f) return 0;
    double frame=((double)seconds-0.5)*25.3;
    if (frame>=14.0) {
        double score=116.0+frame-14.0;
        return score>=INT_MAX ? INT_MAX : (int)score;
    }
    int i=(int)frame;
    return (int)(scores[i]+(scores[i+1]-scores[i])*(frame-i)+0.0001);
}
/* UNVERIFIED reset window: frames 2082 and 2986 are 904/25.3 seconds apart. */
int hud_accident_chain_event(HudAccidentChain *s, double now_ms) {
    if (!isfinite(now_ms)) return 0;
    double gap=now_ms-s->last_ms;
    if (s->multiplier && gap>=0 && gap<=904000.0/25.3+0.001) {
        if (s->multiplier<5) ++s->multiplier;
    } else s->multiplier=1;
    s->last_ms=now_ms;
    return s->multiplier;
}
int hud_popup_phase(double age,double entrance,double fade,double *script_ms) {
    if (!isfinite(age) || age<0 || entrance<=0 || fade<=0 || age>=entrance+fade) return 0;
    if (age<entrance) { *script_ms=age; return 1; }
    *script_ms=age-entrance; return 2;
}
