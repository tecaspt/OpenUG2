#include "data_path.h"
#include "race_rules.h"
#include "race.h"
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
int rr_drag_failure(int blown,float wall,float vehicle) {
    return rr_drag_failure_value(blown,wall,vehicle);
}
int rr_drag_grade(float rpm,float shift,float window,int from,int to) {
    return rr_drag_grade_value(rpm,shift,window,from,to);
}
float rr_drag_heat(float heat,float rpm,float redline,float dt) {
    return rr_drag_heat_value(heat,rpm,redline,dt);
}
uint32_t rr_drag_grade_label(int grade) {
    switch(grade) {
    case RR_SHIFT_EARLY:return 0x2303d76cu; /* HUD_SHIFT_SHORT */
    case RR_SHIFT_GOOD:return 0x27d2dd45u; /* HUD_SHIFT_GOOD */
    case RR_SHIFT_PERFECT:return 0x0598b065u; /* HUD_SHIFT_PERFECT */
    case RR_SHIFT_LATE:return 0x27d75cd8u; /* HUD_SHIFT_OVER ("Over Rev!") */
    default:return 0;
    }
}
int rr_points_place(const float *points,int count,int player) {
    if(!points || count<1 || count>RR_MAX_CARS || player<0 || player>=count)return 0;
    for(int k=0;k<count;k++)if(!isfinite(points[k]) || points[k]<0)return 0;
    int place=1;for(int k=0;k<count;k++)if(points[k]>points[player])place++;return place;
}
int rr_knockout_init(RrKnockout *r,int count) {
    if(!r || count<1 || count>RR_MAX_CARS)return 0;
    memset(r,0,sizeof *r);r->count=r->remaining=count;
    for(int k=0;k<count;k++)r->alive[k]=1;
    if(count==1)r->place[0]=1;
    return 1;
}
int rr_knockout_lap(RrKnockout *r,int lap,const float progress[RR_MAX_CARS]) {
    if(!r || !progress || r->count<1 || r->count>RR_MAX_CARS || r->remaining<=1 || lap<=r->last_lap)return -1;
    int last=-1;
    for(int k=0;k<r->count;k++)if(r->alive[k]) {
        if(!isfinite(progress[k]))return -1;
        if(last<0 || progress[k]<=progress[last])last=k;
    }
    if(last<0)return -1;
    r->last_lap=lap;r->alive[last]=0;r->place[last]=r->remaining--;
    if(r->remaining==1)for(int k=0;k<r->count;k++)if(r->alive[k])r->place[k]=1;
    return last;
}
void rr_url_default_points(uint16_t out[RR_MAX_CARS]) {
    /* Retail PC 1.2, place indices 1–6 at 0x7f7b88. */
    const uint16_t points[RR_MAX_CARS]={8,6,4,3,2,1};
    if(out)memcpy(out,points,sizeof points);
}
int rr_url_init(RrUrl *r,int count,const int *events,int races,const uint16_t points[RR_MAX_CARS]) {
    if(!r || !events || count<1 || count>RR_MAX_CARS || races<1 || races>RR_MAX_URL_RACES)return 0;
    for(int k=0;k<races;k++)if(events[k]<=0)return 0;
    memset(r,0,sizeof *r);r->count=count;r->races=races;memcpy(r->event_id,events,(size_t)races*sizeof *events);
    if(points)memcpy(r->per_place,points,sizeof r->per_place);else rr_url_default_points(r->per_place);
    return 1;
}
int rr_url_record(RrUrl *r,int event_id,const int places[RR_MAX_CARS]) {
    if(!r || !places || r->count<1 || r->count>RR_MAX_CARS || r->races<1 || r->races>RR_MAX_URL_RACES || r->completed<0 || r->completed>=r->races || event_id!=r->event_id[r->completed])return 0;
    unsigned used=0;
    for(int k=0;k<r->count;k++) {
        int p=places[k];if(p<0 || p>r->count || (p && (used&(1u<<p))))return 0;
        if(p)used|=1u<<p;
    }
    for(int k=0;k<r->count;k++) {
        uint16_t add=places[k]?r->per_place[places[k]-1]:0;
        r->awarded[r->completed][k]=add;r->won[r->completed][k]=places[k]==1;
        r->placed[r->completed][k]=places[k]>0;
        r->points[k]+=add;r->wins[k]+=places[k]==1;r->finishes[k]+=places[k]>0;
    }
    r->completed++;return 1;
}
int rr_url_place(const RrUrl *r,int entrant) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || entrant<0 || entrant>=r->count)return 0;
    int place=1;for(int k=0;k<r->count;k++)if(r->points[k]>r->points[entrant])place++;return place;
}
int rr_url_row(const RrUrl *r,int entrant) {
    int row=rr_url_place(r,entrant);
    if(row)for(int k=1;k<r->count;k++)if(k!=entrant && r->points[k]==r->points[entrant] && (!entrant || k<entrant))row++;
    return row;
}
int rr_url_next_event(const RrUrl *r){return r && r->completed>=0 && r->completed<r->races && r->races<=RR_MAX_URL_RACES?r->event_id[r->completed]:0;}

int rr_knockout_winner(const RrKnockout *r) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || r->remaining!=1)return -1;
    for(int k=0;k<r->count;k++)if(r->alive[k])return k;
    return -1;
}
int rr_url_select_events(const int *ids,int count,int first,int rounds,int out[RR_MAX_URL_RACES]) {
    if(!ids || !out || count<1 || rounds<1 || rounds>RR_MAX_URL_RACES)return 0;
    int start=-1;
    for(int i=0;i<count;i++) {
        if(ids[i]<=0)return 0;
        for(int j=0;j<i;j++)if(ids[i]==ids[j])return 0;
        if(ids[i]==first)start=i;
    }
    if(start<0)return 0;
    int n=rounds<count?rounds:count;
    for(int i=0;i<n;i++)out[i]=ids[(start+i)%count];
    return n;
}
int rr_url_undo_last(RrUrl *r) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || r->completed<1 || r->completed>r->races || r->races>RR_MAX_URL_RACES)return 0;
    int round=r->completed-1;
    for(int k=0;k<r->count;k++) {
        if(r->points[k]<r->awarded[round][k] || r->wins[k]<r->won[round][k] || r->finishes[k]<r->placed[round][k])return 0;
    }
    for(int k=0;k<r->count;k++) {
        r->points[k]-=r->awarded[round][k];r->wins[k]-=r->won[round][k];
        r->finishes[k]-=r->placed[round][k];
        r->awarded[round][k]=0;r->won[round][k]=r->placed[round][k]=0;
    }
    r->completed--;return 1;
}
int rr_url_winner(const RrUrl *r) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || r->races<1 || r->completed!=r->races)return -1;
    int winner=0,tied=0;
    for(int k=1;k<r->count;k++) {
        if(r->points[k]>r->points[winner]){winner=k;tied=0;}
        else if(r->points[k]==r->points[winner])tied=1;
    }
    /* PC 1.2 winner selection at 0x528737–0x52875c favors entrant 0. */
    if(r->points[winner]==0)return -1;
    return tied && winner!=0?-1:winner;
}

int rr_url_winner_ordered(const RrUrl *r, const int *order) {
    if(!r || !order || r->count<1 || r->count>RR_MAX_CARS ||
       r->races<1 || r->completed!=r->races)return -1;
    unsigned seen=0;int winner=-1;
    for(int i=0;i<r->count;i++) {
        int entrant=order[i];
        if(entrant<0 || entrant>=r->count || (seen&(1u<<entrant)))return -1;
        seen|=1u<<entrant;
        if(winner<0 || r->points[entrant]>r->points[winner] ||
           (r->points[entrant]==r->points[winner] && entrant==0))winner=entrant;
    }
    return r->points[winner]?winner:-1;
}

int rr_round_init(RrRound *r,int count) {
    if(!r || count<1 || count>RR_MAX_CARS)return 0;
    memset(r,0,sizeof *r);r->count=count;return 1;
}
int rr_round_step(RrRound *r,const int *finished,const int *failed,const float *progress,double dt) {
    return rr_round_step_grace(r,finished,failed,progress,dt,RR_URL_FINISH_GRACE_SECONDS);
}
int rr_round_step_grace(RrRound *r,const int *finished,const int *failed,const float *progress,double dt,double grace) {
    if(!r || !finished || !failed || !progress || r->count<1 || r->count>RR_MAX_CARS ||
       !isfinite(dt) || dt<=0 || !isfinite(grace) || grace<0)return -1;
    if(r->ready)return 1;
    for(int k=0;k<r->count;k++)if(!isfinite(progress[k]))return -1;
    r->seconds=fmin(RR_ROUND_TIME_CAP_SECONDS,r->seconds+dt);
    for(int k=0;k<r->count;k++) {
        r->progress[k]=progress[k];
        if(!r->done[k] && (finished[k] || failed[k])) {
            r->done[k]=1;r->failed[k]=failed[k]!=0;r->finish_time[k]=r->seconds;
        }
    }
    if(r->done[0])r->after_player+=dt;
    int pending=0;
    for(int k=0;k<r->count;k++)if(!r->done[k]) {
        if(grace>0 && r->after_player>=grace){r->done[k]=r->failed[k]=1;}
        else pending=1;
    }
    r->ready=!pending;return r->ready;
}
static int rr_round_rank(const RrRound *r,int entrant,int recorded_only) {
    int rank=1;
    for(int j=0;j<r->count;j++)if(!r->failed[j] && (!recorded_only || r->done[j]) &&
       (r->finish_time[j]<r->finish_time[entrant] ||
        (r->finish_time[j]==r->finish_time[entrant] && j<entrant)))rank++;
    return rank;
}
int rr_round_finish_place(const RrRound *r,int entrant) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || entrant<0 || entrant>=r->count ||
       !r->done[entrant] || r->failed[entrant])return 0;
    return rr_round_rank(r,entrant,1);
}
int rr_round_places(const RrRound *r,int places[RR_MAX_CARS]) {
    if(!r || !places || !r->ready || r->count<1 || r->count>RR_MAX_CARS)return 0;
    for(int k=0;k<r->count;k++)
        places[k]=r->failed[k]?0:rr_round_rank(r,k,0);
    return 1;
}

int rr_round_project(RrRound *r,float length) {
    if(!r || r->count<1 || r->count>RR_MAX_CARS || !isfinite(length) || length<=0 ||
       !isfinite(r->seconds) || r->seconds<=0)return 0;
    for(int k=0;k<r->count;k++)if(!r->done[k] && !isfinite(r->progress[k]))return 0;
    for(int k=0;k<r->count;k++)if(!r->done[k]) {
        double fraction=fmax(.01,fmin(1.0,(double)r->progress[k]/length));
        r->finish_time[k]=fmin(RR_ROUND_TIME_CAP_SECONDS,r->seconds/fraction);
        r->done[k]=1;
    }
    r->ready=1;return 1;
}

int rr_racer_names_load(const char *root,char names[RR_RACER_NAME_COUNT][32]) {
    if(!root || !names)return 0;
    char path[1024];
    if(snprintf(path,sizeof path,"%s/speed2.exe",root)>=(int)sizeof path)return 0;
    FILE *f=n2_data_fopen(path, "rb");
    if(!f)return 0;
    if(fseek(f,0,SEEK_END)){fclose(f);return 0;}
    long size=ftell(f);if(size<1024 || size>64*1024*1024 || fseek(f,0,SEEK_SET)){fclose(f);return 0;}
    unsigned char *data=malloc((size_t)size);if(!data){fclose(f);return 0;}
    size_t got=fread(data,1,(size_t)size,f);fclose(f);
    static const unsigned char marker[]="Scott\0\0\0Phil\0";
    size_t at=0;int found=0;
    if(got==(size_t)size)for(size_t i=256;i+sizeof marker-1<=got;i++)
        if(!memcmp(data+i,marker,sizeof marker-1)){if(found){found=0;break;}at=i+8;found=1;}
    char temp[RR_RACER_NAME_COUNT][32]={{0}};
    if(found)for(int n=0;n<RR_RACER_NAME_COUNT;n++) {
        size_t end=at;while(end<got && data[end])end++;
        size_t len=end-at;if(!len || len>=32){found=0;break;}
        for(size_t j=at;j<end;j++)if(!((data[j]>='A' && data[j]<='Z') || (data[j]>='a' && data[j]<='z'))){found=0;break;}
        if(!found)break;
        memcpy(temp[n],data+at,len);
        if(n+1<RR_RACER_NAME_COUNT) {
            if(!at){found=0;break;}
            size_t j=at;while(j && data[j-1]==0)j--;
            while(j && data[j-1]!=0)j--;
            at=j;
        }
    }
    if(found && strcmp(temp[2],"Kristian"))found=0;
    if(found)memcpy(names,temp,sizeof temp);
    free(data);return found;
}
void rr_racer_names_select(const char names[RR_RACER_NAME_COUNT][32],uint32_t seed,int count,char out[RR_MAX_CARS][32]) {
    if(!names || !out)return;
    if(count<0)count=0;
    if(count>RR_MAX_CARS)count=RR_MAX_CARS;
    unsigned pool[RR_RACER_NAME_COUNT];for(unsigned i=0;i<RR_RACER_NAME_COUNT;i++)pool[i]=i;
    for(int i=0;i<count;i++) {
        seed=seed*1664525u+1013904223u;
        unsigned slot=(unsigned)i+seed%(RR_RACER_NAME_COUNT-(unsigned)i),t=pool[i];pool[i]=pool[slot];pool[slot]=t;
        snprintf(out[i],32,"%.31s",names[pool[i]]);
    }
}

static uint32_t downhill_word(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}

int rr_downhill_parse(const unsigned char *data,size_t size,RrDownhillData *out) {
    enum { ROW_BYTES = 4 + 4*3*4, TABLE_BYTES = RR_DOWNHILL_COURSES*ROW_BYTES };
    if(!out)return 0;
    *out=(RrDownhillData){0};
    if(!data || size<TABLE_BYTES)return 0;
    RrDownhillData table={0};
    /* Identify the complete table by its course keys and score layout. */
    for(size_t at=0;at<=size-TABLE_BYTES;at+=4) {
        int valid=1;
        for(int course=0;course<RR_DOWNHILL_COURSES;course++) {
            const unsigned char *row=data+at+course*ROW_BYTES;
            if(downhill_word(row)!=(uint32_t)(RR_DOWNHILL_FIRST+course)){valid=0;break;}
            for(int car=0;car<4;car++)for(int difficulty=0;difficulty<3;difficulty++) {
                uint32_t bits=downhill_word(row+4+4*(3*car+difficulty));
                float points;
                memcpy(&points,&bits,sizeof points);
                if(!isfinite(points) || points<=0 || points>RR_SCORE_LIMIT)valid=0;
                table.score[course][car][difficulty]=points;
            }
            if(!valid)break;
        }
        if(!valid)continue;
        if(out->loaded){*out=(RrDownhillData){0};return 0;}
        *out=table;
        out->loaded=1;
    }
    return out->loaded;
}

/* Without a readable table: the project's own round estimate, not the original's numbers. One figure a course for
 * the lowest performance class on Medium; Easy and Hard two fifths below and above, each class 15 % lower. */
void rr_downhill_builtin(RrDownhillData *out) {
    static const float course_points[RR_DOWNHILL_COURSES]={60e3f,140e3f,110e3f,150e3f,240e3f,190e3f};
    for(int course=0;course<RR_DOWNHILL_COURSES;course++)for(int car=0;car<4;car++)for(int difficulty=0;difficulty<3;difficulty++)
        out->score[course][car][difficulty]=1000*roundf(course_points[course]/1000*(1-.15f*(float)car)*(.6f+.4f*(float)difficulty));
    out->loaded=1;
}

/* 1 with the player's own table, 0 with the built-in estimate. */
int rr_downhill_load(const char *root,RrDownhillData *out) {
    if(!out)return 0;
    rr_downhill_builtin(out);
    if(!root)return 0;
    char path[1024];
    const char *source=getenv("OPENUG2_DRIFT_EXE");
    int length=source && *source?snprintf(path,sizeof path,"%s",source):
        snprintf(path,sizeof path,"%s/speed2.exe",root);
    if(length<0 || length>=(int)sizeof path)return 0;
    FILE *f=n2_data_fopen(path,"rb");
    if(!f)return 0;
    int ok=0;
    RrDownhillData own;
    if(!fseek(f,0,SEEK_END)) {
        long size=ftell(f);
        if(size>0 && size<=64*1024*1024 && !fseek(f,0,SEEK_SET)) {
            unsigned char *data=malloc((size_t)size);
            if(data && fread(data,1,(size_t)size,f)==(size_t)size)
                ok=rr_downhill_parse(data,(size_t)size,&own);
            free(data);
        }
    }
    fclose(f);
    if(ok)*out=own;
    return ok;
}

void rr_downhill_init(RrDownhillRivals *out,const RrDownhillData *data,int course,
                      int local_players,int network,int car_class,int difficulty,
                      const char names[RR_RACER_NAME_COUNT][32],uint32_t seed) {
    *out=(RrDownhillRivals){0};
    if(!data || !data->loaded || !names || local_players!=1 || network ||
       course<RR_DOWNHILL_FIRST || course>=RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES ||
       car_class<0 || car_class>=4 || difficulty<0 || difficulty>=3)return;
    float base=data->score[course-RR_DOWNHILL_FIRST][car_class][difficulty];
    if(!isfinite(base) || base<=0 || base>RR_SCORE_LIMIT)return;
    rr_racer_names_select(names,seed,RR_DOWNHILL_RIVALS+1,out->name);
    out->count=RR_DOWNHILL_RIVALS;
    out->score[0]=base;
    out->score[1]=base*.95f;
    out->score[2]=base*.90f;
}

int rr_downhill_place(const RrDownhillRivals *rivals,float banked) {
    int place=1;
    for(int k=0;k<rivals->count;k++)if(rivals->score[k]>banked)place++;
    return place;
}

RrOptions rr_options_default(void){RrOptions r={-1,-1,-1,0,0};return r;}
int rr_options_valid(const RrOptions *r){return rr_options_valid_value(r);}
int rr_opponent_count(const RrOptions *r,int a,int g){return rr_opponent_count_value(r,a,g);}

int rr_grid_order(int kind){
    return kind==N2_RACE_CIRCUIT || kind==N2_RACE_SPRINT || kind==N2_RACE_DRAG ? RR_GRID_RANDOM : RR_GRID_LAST;
}

int rr_grid_order_career(int type){
    return type==0 || type==1 || type==4 ? RR_GRID_RANDOM : type==3 ? RR_GRID_FIRST : RR_GRID_LAST;
}

/* Humans first then a swap with a random driver (order 3, 0x4fede0), or humans last (order 2). */
void rr_grid(int order,int total,uint32_t draw,int prev_place,int slot[]){
    for(int k=0;k<total;k++)slot[k]=order==RR_GRID_LAST?(k?k:total):k+1;
    if(order==RR_GRID_RANDOM && total>0){
        int j=(int)(draw%(uint32_t)total),held=slot[0];slot[0]=slot[j];slot[j]=held;
    }
    if(prev_place>=1 && prev_place<=total)
        for(int k=1;k<total;k++)if(slot[k]==prev_place){slot[k]=slot[0];slot[0]=prev_place;break;}
}
int rr_traffic_target(const RrOptions *r,int host){
    const int targets[4]={RR_TRAFFIC_OFF,RR_TRAFFIC_LOW,RR_TRAFFIC_MEDIUM,RR_TRAFFIC_HIGH};
    if(!rr_options_valid_value(r)||host<0)return -1;
    return r->traffic<0?host:targets[r->traffic];
}
int rr_roam_traffic_target(int host,int career_free_roam,int explicit_target,int multiplayer){
    /* Career starts on track 4000 at density 3 (16 cars). */
    return career_free_roam && !explicit_target && !multiplayer ? 16 : host;
}
float rr_catchup_fallback(float gap){return rr_catchup_fallback_value(gap);}

RrRewardTable rr_reward_inferred_default(void) {
    RrRewardTable r={{RR_REWARD_FIRST_CASH,RR_REWARD_SECOND_CASH,RR_REWARD_THIRD_CASH,0,0,0},
        {RR_REWARD_FIRST_REPUTATION,RR_REWARD_SECOND_REPUTATION,RR_REWARD_THIRD_REPUTATION,0,0,0},RR_REWARD_INFERRED};
    return r;
}
RrReward rr_reward(const RrRewardTable *r,int place,int failed) {
    RrReward result={0};
    if(!r || (r->provenance!=RR_REWARD_DATA && r->provenance!=RR_REWARD_INFERRED) || failed<0 ||
       (!failed && (place<1 || place>RR_MAX_CARS)))return result;
    result.available=1;result.inferred=r->provenance==RR_REWARD_INFERRED;
    if(!failed){result.cash=r->cash[place-1];result.reputation=r->reputation[place-1];}
    return result;
}
