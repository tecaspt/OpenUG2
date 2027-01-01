#include "hud_race.h"
#include "race.h"
#include "asset_chunks.h"
#include "ugui/ugui_codec.h"
#include <stdlib.h>
#include <string.h>
#include "race_clock.h"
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
/* Solo Drift shows the current lap. Keep the event clock for the leaderboard. */
void hud_race_clock_lap(HudRaceClock *c,int lap) {
    if(!c||!c->active||c->phase!=1)return;
    if(lap<1)lap=1;
    if(c->lap && lap>c->lap)c->lap_start=c->elapsed;
    c->lap=lap;
}
int hud_race_count(const HudState *s,float *phase) {
    double at;int count;
    if(!s||s->intro_scene)return 0;
    if(s->race_phase==HUD_RACE_COUNTDOWN) {
        if(!isfinite(s->countdown_seconds)||s->countdown_seconds<=0)return 0;
        double left=s->countdown_seconds/HUD_COUNT_SECONDS;
        if(left>3+1e-6)return 0;
        count=(int)ceil(left-1e-6);if(count<1)count=1;
        at=count-left;
    } else if(s->race_phase==HUD_RACE_RUNNING&&s->have_race_time&&s->elapsed_seconds>=0&&s->elapsed_seconds<=HUD_COUNT_SECONDS) {
        count=4;at=s->elapsed_seconds/HUD_COUNT_SECONDS;
    } else return 0;
    if(phase)*phase=(float)fmin(1,fmax(0,at));
    return count;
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
void hud_race_gaps_step(HudRaceGaps *g,const HudState *s) {
    if(!g||!s||s->leaderboard_count<2||s->leaderboard_count>6||
       !isfinite(s->elapsed_seconds)||s->elapsed_seconds<0)return;
    for(int car=0;car<s->leaderboard_count;car++)
        if(!isfinite(s->leaderboard_progress[car]))return;
    if(!g->count||g->event!=s->leaderboard_event||g->cars!=s->leaderboard_count||
       s->elapsed_seconds<g->live.time||
       (s->race_phase==HUD_RACE_COUNTDOWN&&g->phase!=HUD_RACE_COUNTDOWN)) {
        memset(g,0,sizeof *g);
        g->event=s->leaderboard_event;g->cars=s->leaderboard_count;
        g->live.time=s->elapsed_seconds;
        memcpy(g->live.progress,s->leaderboard_progress,sizeof g->live.progress);
        g->sample[0]=g->live;g->count=1;
    }
    g->phase=s->race_phase;
    g->live.time=s->elapsed_seconds;
    for(int car=0;car<g->cars;car++)
        g->live.progress[car]=fmaxf(g->live.progress[car],s->leaderboard_progress[car]);
    int last=(g->begin+g->count-1)%HUD_GAP_SAMPLES;
    if(g->live.time-g->sample[last].time>=.1) {
        int next=(g->begin+g->count)%HUD_GAP_SAMPLES;
        g->sample[next]=g->live;
        if(g->count<HUD_GAP_SAMPLES)g->count++;
        else g->begin=(g->begin+1)%HUD_GAP_SAMPLES;
    }
}
static int gap_crossing(const HudRaceGaps *g,int car,float position,double *time) {
    const HudGapSample *a=&g->sample[g->begin];
    if(position<a->progress[car])return 0;
    for(int i=1;i<=g->count;i++) {
        const HudGapSample *b=i==g->count?&g->live:&g->sample[(g->begin+i)%HUD_GAP_SAMPLES];
        if(a->progress[car]==position){*time=a->time;return 1;}
        if(b->progress[car]>=position&&b->progress[car]>a->progress[car]) {
            double fraction=(position-a->progress[car])/(double)(b->progress[car]-a->progress[car]);
            *time=a->time+fraction*(b->time-a->time);return 1;
        }
        a=b;
    }
    return 0;
}
int hud_race_gap(const HudRaceGaps *g,int car,double *seconds) {
    if(!g||!seconds||!g->count||car<0||car>=g->cars)return 0;
    float player=g->live.progress[0],other=g->live.progress[car];
    if(player==other){*seconds=0;return 1;}
    double crossed;
    if(other>player) {
        if(!gap_crossing(g,car,player,&crossed))return 0;
        *seconds=crossed-g->live.time;
    } else {
        if(!gap_crossing(g,0,other,&crossed))return 0;
        *seconds=g->live.time-crossed;
    }
    return 1;
}
/* Puts `me` first; applying it twice gives the car back. */
static int notice_order(int car,int me) { return car==0?me:car==me?0:car; }
void hud_race_notice_gaps(HudRaceGaps gaps[RN_PLAYERS],const RnInput *in,double seconds) {
    for(int p=0;p<in->players&&p<RN_PLAYERS;p++) {
        int me=in->local[p].car;
        if(me<0||me>=in->cars||in->cars>6)continue;
        HudState s={.leaderboard_count=in->cars,.leaderboard_event=in->event,
                    .race_phase=HUD_RACE_RUNNING,.elapsed_seconds=seconds};
        for(int k=0;k<in->cars;k++)s.leaderboard_progress[k]=(float)in->progress[notice_order(k,me)];
        hud_race_gaps_step(&gaps[p],&s);
    }
}
int hud_race_notice_gap(void *gaps,int player,int me,int other,double *seconds) {
    return hud_race_gap((const HudRaceGaps *)gaps+player,notice_order(other,me),seconds);
}
int hud_race_clock_format(double seconds,char out[64]) {
    return seconds>=0 && race_clock_text(seconds,0,out);
}
int hud_race_gap_format(double seconds,char out[64]) {
    return race_clock_text(seconds,1,out);
}
/* Terminal places and disqualifications sort independently of route-gap samples. */
void hud_race_leaderboard_order(const HudState *s,int order[6]) {
    int count=s->leaderboard_count<0?0:s->leaderboard_count>6?6:s->leaderboard_count;
    for(int i=0;i<count;i++) {
        int j=i; order[i]=i;
        while(j>0) {
            int a=order[j-1],b=order[j];
            float av=s->network_outrun?s->leaderboard_progress[a]:s->leaderboard_sort_value[a];
            float bv=s->network_outrun?s->leaderboard_progress[b]:s->leaderboard_sort_value[b];
            int ap=s->network_outrun?0:s->leaderboard_place[a],bp=s->network_outrun?0:s->leaderboard_place[b];
            int aout=s->network_outrun?0:s->leaderboard_out[a],bout=s->network_outrun?0:s->leaderboard_out[b];
            int after=aout!=bout?aout>bout:
                ap && bp && ap!=bp?ap>bp:ap!=bp?bp>0:
                (isfinite(bv)?bv:-INFINITY)>(isfinite(av)?av:-INFINITY);
            if(!after && s->leaderboard_drift && !s->network_outrun &&
               aout==bout && ap==bp && av==bv &&
               s->leaderboard_slot[a] && s->leaderboard_slot[b])
                after=s->leaderboard_slot[a]>s->leaderboard_slot[b];
            if(!after)break;
            order[j-1]=b;order[j]=a;j--;
        }
    }
}
void hud_race_leaderboard_text(const HudRaceGaps *g,const HudState *s,int car,char out[64]) {
    if((s->leaderboard_downhill || (s->leaderboard_drift && s->drift_panel)) && !hud_race_leaderboard_names(s->elapsed_seconds)) {
        float score=s->leaderboard_sort_value[car];
        ha_cash(1,1,0,(int64_t)fminf(RR_SCORE_LIMIT,fmaxf(0,score)),',',out);
    } else if(!car||(!s->network_outrun&&s->leaderboard_drift)||hud_race_leaderboard_names(s->elapsed_seconds)) {
        const char *name=s->leaderboard_name[car];
        snprintf(out,64,"%s",name&&name[0]?name:"--");
    } else if(s->network_outrun) {
        snprintf(out,64,"%u %s",(unsigned)(s->outrun_gaps[car]*(s->imperial_units?3.280839895:1)),s->imperial_units?"ft":"m");
    } else if(s->leaderboard_finished[car]) {
        snprintf(out,64,"%s",s->leaderboard_finished_text?s->leaderboard_finished_text:"Finished");
    } else {
        double seconds=0;
        hud_race_gap(g,car,&seconds); /* Retail zero display until a host measurement exists. */
        hud_race_gap_format(seconds,out);
    }
}
void hud_race_drift_gap(const HudState *s,int player,char out[64]) {
    int own=(int)fminf(RR_SCORE_LIMIT,fmaxf(0,s->leaderboard_sort_value[player]));
    int other=(int)fminf(RR_SCORE_LIMIT,fmaxf(0,s->leaderboard_sort_value[1-player]));
    snprintf(out,64,"%+d",own-other);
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
static int hud_drift_score(float value,int positive,char out[64]) {
    if(!isfinite(value) || value<0 || (positive && value<=0))return 0;
    return ha_cash(1,1,0,(int64_t)fminf(value,1e9f),',',out);
}
static int hud_drift_multiplier(float value) {
    if(!isfinite(value))return 0;
    return value<1 ? 1 : value>=5 ? 5 : (int)floorf(value);
}
int hud_race_text(const HudState *s,int field,char out[64]) {
    out[0]=0;if(!s||!s->racing)return 0;
    if(s->network_outrun) {
        switch(field) {
        case HR_POSITION:case HR_ORDINAL:case HR_CARS:case HR_LAPS:return 0;
        case HR_LAP_LABEL:snprintf(out,64,"%s",s->outrun_points_label?s->outrun_points_label:"");return out[0]!=0;
        case HR_LAP:snprintf(out,64,"%u",s->outrun_points);return 1;
        case HR_TIME_LABEL:if(s->outrun_clock)snprintf(out,64,"%s",s->outrun_time_label?s->outrun_time_label:"");return out[0]!=0;
        case HR_TIME:return s->outrun_clock && hud_race_time(s->outrun_remaining_seconds,out);
        default:break;
        }
    }
    if(s->drift_panel && s->race_kind==N2_RACE_DRIFT) {
        if(field==HR_TIME_LABEL||field==HR_TIME) {
            if(!s->have_race_time)return 0;
            if(field==HR_TIME_LABEL)snprintf(out,64,"Time:");
            else if(s->race_phase==HUD_RACE_COUNTDOWN)snprintf(out,64,"--:--.--");
            else return s->lap_seconds>=0 && race_clock_text(s->lap_seconds,0,out);
            return 1;
        }
        if(!s->circuit && (field==HR_LAP_LABEL || field==HR_LAP || field==HR_LAPS)) {
            if(s->hide_laps || field==HR_LAP || !isfinite(s->sprint_progress))return 0;
            if(field==HR_LAP_LABEL)snprintf(out,64,"Completed");
            else snprintf(out,64,"%3d%%",(int)(fminf(1,fmaxf(0,s->sprint_progress))*100));
            return 1;
        }
        if(field==HR_DRIFT_CHAIN || field==HR_DRIFT_TOTAL || field==HR_DRIFT_MULTIPLIER ||
           (field>=HR_DRIFT_TITLE && field<=HR_DRIFT_COMMENT)) {
            if(s->hide_score)return 0;
            int m=hud_drift_multiplier(s->drift_multiplier);
            switch(field) {
            case HR_DRIFT_CHAIN:return hud_drift_score(s->drift_chain,1,out);
            case HR_DRIFT_TOTAL:return hud_drift_score(s->drift_score,0,out);
            case HR_DRIFT_TITLE:if(isfinite(s->drift_chain)&&s->drift_chain>0)snprintf(out,64,"DRIFT");break;
            case HR_DRIFT_BEST:return hud_drift_score(s->drift_best,0,out);
            case HR_DRIFT_BEST_LABEL:snprintf(out,64,"Best:");break;
            case HR_DRIFT_MULTIPLIER:if(m)snprintf(out,64,"X%d",m);break;
            case HR_DRIFT_NEXT:
                if(m==5)snprintf(out,64,"----");
                else if(m && s->drift_next>0)ha_cash(1,1,0,s->drift_next,',',out);
                break;
            case HR_DRIFT_GAIN:if(m==5)snprintf(out,64,"MAX");else if(m)snprintf(out,64,"Gain %dX with:",m+1);break;
            default:break;
            }
            return out[0]!=0;
        }
    }
    int position=s->position>0&&s->cars>=s->position;
    if(s->hide_position && (field==HR_POSITION || field==HR_ORDINAL || field==HR_CARS))return 0;
    if(s->hide_laps && (field==HR_LAP_LABEL || field==HR_LAP || field==HR_LAPS))return 0;
    if(s->hide_score && (field==HR_DRIFT_CHAIN || field==HR_DRIFT_TOTAL || field==HR_DRIFT_TOTAL_LABEL))return 0;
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
    case HR_TIME:
        if(s->have_race_time&&s->race_kind!=N2_RACE_DRIFT)
            hud_race_clock_format(!s->lap_clock||s->race_phase!=HUD_RACE_RUNNING?s->elapsed_seconds:
                          s->notices.hold?s->notices.lap_seconds:s->notices.clock,out);
        break;
    case HR_BANNER:
        /* M11: a split-screen half ends before the other, so the host may name that
           half's end-of-race text; 1P never sets it and the chain below is unchanged. */
        if(s->race_over_text && s->race_over_text[0])snprintf(out,64,"%s",s->race_over_text);
        else if(s->notice && s->notice[0])snprintf(out,64,"%s",s->notice);
        else if(s->race_phase==HUD_RACE_FINISHED) {
            char time[64];
            /* Every place gets its time; a car alone gets only the time (0x4c8081). */
            if(position && s->have_race_time && s->race_kind!=N2_RACE_DRIFT && hud_race_clock_format(s->elapsed_seconds,time))
                snprintf(out,64,"%sYour time: %.36s",s->cars==1?"":s->position==1?"Winner!\n":"FINISHED\n",time);
            else snprintf(out,64,"%s",position&&s->position==1?"WINNER":"FINISHED");
        }
        else if(s->race_phase==HUD_RACE_FAILED)snprintf(out,64,"%s",s->engine_failed?"ENGINE BLOWN":"RACE OVER");
        break;
    case HR_COUNT: {
        int count=hud_race_count(s,NULL);
        if(count==4)snprintf(out,64,"GO!");else if(count)snprintf(out,64,"%d",count);
        break;
    }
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
uint32_t hud_drift_field_key(int field) {
    switch(field) {
    case HR_DRIFT_CHAIN:return 0x39972fa3u;
    case HR_DRIFT_TITLE:return 0x39dc75dbu;
    case HR_DRIFT_BEST:return 0x6fd8b266u;
    case HR_DRIFT_BEST_LABEL:return 0x06e9a0feu;
    case HR_DRIFT_NEXT:return 0x6a4beef0u;
    case HR_DRIFT_GAIN:return 0x9a2d54c6u;
    case HR_DRIFT_COMMENT:return 0xd555b3abu;
    default:return 0;
    }
}
uint32_t hud_race_field_key(int kind,int field) {
    /* Opaque object-name identifiers read from the supplied HUD packages. */
    static const uint32_t keys[HR_FIELD_COUNT]={0x9c183bf8,0x44f24239,0x3bbd6268,
        0x8b7e6ea1,0x57f0e3a5,0xf2685238,0x05092833,0x30d9802e,0xa7806ddb,
        0x6a4beef0,0x39dfbebd,0x576e3eed,0xb5c6103b,
        0x66842662,0xe5d37182,0x2da220aa};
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
    return s&&s->racing&&!s->hide_laps&&s->circuit&&s->laps>0&&s->race_kind!=N2_RACE_DRAG;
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

/* Retail near miss (0x56f170). gap is the OBB gap proxy in metres. */
int hud_nearmiss_step(HudNearMiss *s,int present,float gap,float rel_speed,float player_speed,
                      double now,double last_contact,int contact) {
    if (!present || !isfinite(gap) || !isfinite(rel_speed) || !isfinite(player_speed)) {
        *s=(HudNearMiss){0}; return 0;
    }
    if (contact) { *s=(HudNearMiss){0}; return 0; }
    if (!s->active) {
        if (player_speed>13.410818f && now-last_contact>0.2 && gap<1.5f && rel_speed>35.76218f)
            s->active=1;
        return 0;
    }
    if (gap>1.875f) { *s=(HudNearMiss){0}; return 1; }
    return 0;
}
float hud_powerslide_slip(float forward, float lateral) {
    if (!isfinite(forward) || !isfinite(lateral) || forward<1.0f) return 0;
    return fabsf(atan2f(lateral, forward));
}
/* Timed update 0x56e920 with the gate of 0x56f4c0. */
int hud_powerslide_step(HudPowerSlide *s, double now, float dt, int enabled, float speed3d,
                        float slip, int wheels, float impulse) {
    if (!isfinite(dt) || dt<=0 || !isfinite(now)) return HUD_PS_EV_NONE;
    if (s->state==HUD_PS_BANK || s->state==HUD_PS_CRASH) s->state=HUD_PS_IDLE;
    if (isfinite(impulse) && impulse>5.0f) s->last_impact=now;
    if (s->last_impact>0 && now-s->last_impact<=0.1) {
        if (s->state==HUD_PS_BUILD) s->state=HUD_PS_IDLE;
        else if (s->state==HUD_PS_SHOW) { s->state=HUD_PS_CRASH; return HUD_PS_EV_CRASH; }
        return HUD_PS_EV_NONE;
    }
    if (enabled && isfinite(speed3d) && isfinite(slip) && slip>0.0872665f &&
        speed3d>17.88109f && wheels>=4) {
        float f=speed3d*slip/20.0f; s->f=f>1.0f?1.0f:f; s->last=now;
        if (s->state==HUD_PS_IDLE) { s->state=HUD_PS_BUILD; s->start=now; s->score=s->raw=0; }
    }
    if (s->state==HUD_PS_IDLE) return HUD_PS_EV_NONE;
    double since=now-s->last;
    if (since>0.3) {
        if (s->state==HUD_PS_SHOW) { s->state=HUD_PS_BANK; s->banked=(int)s->score; return HUD_PS_EV_BANK; }
        s->state=HUD_PS_IDLE; return HUD_PS_EV_NONE;
    }
    if (since<2.0*dt) { s->score+=120.0*s->f*dt; s->raw+=120.0*s->f*dt; }
    if (s->state==HUD_PS_BUILD && now-s->start>0.1 && s->raw>=50.0) {
        s->state=HUD_PS_SHOW; return HUD_PS_EV_SHOW;
    }
    return HUD_PS_EV_NONE;
}
int hud_accident_chain_award(HudAccidentChain *c) {
    int m=c->multiplier<1?1:c->multiplier;
    c->multiplier=m<5?m+1:5;
    return m;
}
void hud_accident_chain_reset(HudAccidentChain *c) { c->multiplier=1; }
int hud_popup_phase(double age,double entrance,double fade,double *script_ms) {
    if (!isfinite(age) || age<0 || entrance<=0 || fade<=0 || age>=entrance+fade) return 0;
    if (age<entrance) { *script_ms=age; return 1; }
    *script_ms=age-entrance; return 2;
}
