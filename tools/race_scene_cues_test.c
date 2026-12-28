#include "nis_anim.h"
#include "race_intro_hydraulics.h"
#include <math.h>
#include <stdio.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

static int failures, rows, audio_rows, files, sequences, effects;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); failures++; } } while (0)
typedef struct { float frame, value; int kind, car, wheel, pattern; } Row;
static void track(const char *path) {
    FILE *f = fopen(path, "rb"); if (!f) return;
    char text[65536], line[512]; size_t n = fread(text, 1, sizeof text, f); fclose(f);
    CHECK(n < sizeof text); if (n >= sizeof text) return;
    NisEventTrack events; nis_events_parse(&events, text, n); files++;
    for(int i=0;i<events.n;i++) {
        const NisEvent *e=&events.ev[i];
        if(e->kind!=NIS_EV_NITRO && e->kind!=NIS_EV_EFFECT)continue;
        CHECK(e->car>=1 && e->car<=NIS_SCENE_CARS);
        if(e->car<1 || e->car>NIS_SCENE_CARS)continue;
        NisSceneCues at; nis_scene_cues_sample(&events,(int)(e->frame*2),&at);
        if(e->kind==NIS_EV_NITRO) {
            sequences++;
            NisEventTrack isolated={0}; isolated.ev[0]=*e; isolated.n=1;
            int onset=(int)ceilf((e->frame+2)*2), clear=(int)ceilf((e->frame+5)*2);
            nis_scene_cues_sample(&isolated,onset-1,&at); CHECK(at.car[e->car-1].nitro==0);
            nis_scene_cues_sample(&isolated,onset,&at); CHECK(at.car[e->car-1].nitro==2*e->value);
            nis_scene_cues_sample(&isolated,clear,&at); CHECK(at.car[e->car-1].nitro==0);
        } else {
            effects++;
            const NisEvent *latest=e;
            for(int j=i+1;j<events.n;j++) {
                const NisEvent *other=&events.ev[j];
                if(other->kind==NIS_EV_EFFECT && other->car==e->car && other->effect==e->effect &&
                   other->frame==e->frame)latest=other;
            }
            float value=e->effect==NIS_FX_NITRO?at.car[e->car-1].nitro:at.car[e->car-1].blowoff;
            if(e->effect==NIS_FX_NOS_BLOWOFF)CHECK(value==latest->value);
            else {
                NisEventTrack isolated={0}; isolated.ev[0]=*e; isolated.n=1;
                int onset=(int)ceilf(e->frame*2);
                nis_scene_cues_sample(&isolated,onset,&at); CHECK(at.car[e->car-1].nitro==e->value);
            }
        }
    }
    Row row[128]; int nr = 0;
    const char *p = text, *end = text + n;
    while (p < end) {
        const char *q = memchr(p, '\n', (size_t)(end-p)); if (!q) q = end;
        size_t len = (size_t)(q-p); if (len >= sizeof line) len = sizeof line-1;
        memcpy(line, p, len); line[len]=0;
        for (size_t z=1; z<len; z++) if (line[z]=='f' && line[z-1]>='0' && line[z-1]<='9' && (line[z+1]==' ' || line[z+1]=='\t' || line[z+1]=='\r' || line[z+1]==0)) line[z]=' ';
        float frame, value; int car, pattern; char kind[80], wheel[80];
        if (sscanf(line," EVENT: %f %79s %d %79s %f",&frame,kind,&car,wheel,&value)==5 &&
            (!strcmp(kind,"CAR_HYDRAULIC_BOUNCE") || !strcmp(kind,"CAR_HYDRAULIC_EXTEND"))) {
            static const char *names[]={"CAR_WHEEL_FL","CAR_WHEEL_FR","CAR_WHEEL_RL","CAR_WHEEL_RR"};
            int w=0; while (w<4 && strcmp(wheel,names[w])) w++;
            CHECK(w<4 && car>=1 && car<=NIS_SCENE_CARS && nr<128);
            if(w<4 && car>=1 && car<=NIS_SCENE_CARS && nr<128) {
                row[nr++]=(Row){frame,value,!strcmp(kind,"CAR_HYDRAULIC_EXTEND"),car-1,w,0}; rows++;
            }
        } else if (sscanf(line," EVENT: %f %79s %d %d %f",&frame,kind,&car,&pattern,&value)==5 &&
                   !strcmp(kind,"CAR_AUDIO_PATTERN") && car>=1 && car<=NIS_SCENE_CARS && nr<128) {
            row[nr++]=(Row){frame,value,2,car-1,0,pattern}; audio_rows++;
        }
        p=q<end?q+1:end;
    }
    for (int i=0;i<nr;i++) for (int before=0;before<=1;before++) {
        int tick=(int)(row[i].frame*2)-before; if (tick<0) continue; NisSceneCues cues;
        nis_scene_cues_sample(&events,tick,&cues);
        int last=-1;
        for (int j=0;j<nr;j++) if (row[j].kind==row[i].kind && row[j].car==row[i].car &&
            (row[i].kind==2 || row[j].wheel==row[i].wheel) && row[j].frame<=tick*.5f &&
            (last<0 || row[j].frame>row[last].frame || (row[j].frame==row[last].frame && j>last))) last=j;
        const NisSceneCarCues *c=&cues.car[row[i].car];
        if (row[i].kind==2) { CHECK(c->pattern==(last<0?0u:(unsigned)row[last].pattern)); if(last>=0) CHECK(c->pattern_tick==(int)(2*row[last].frame)); }
        else CHECK(fabsf((row[i].kind ? c->extend[row[i].wheel] : c->bounce[row[i].wheel])-(last<0?0:row[last].value))<1e-6f);
        if (!before && row[i].kind<2 && last>=0) {
            /* Drive the actual adapter with the authored car/corner value.
             * Isolate this channel so simultaneous rows cannot mask routing. */
            FeShowroomHydraulics state[NIS_SCENE_CARS]={{0}};
            NisSceneCarCues input[NIS_SCENE_CARS]={{0}};
            float value=row[i].kind?c->extend[row[i].wheel]:c->bounce[row[i].wheel];
            if(row[i].kind) input[row[i].car].extend[row[i].wheel]=value;
            else input[row[i].car].bounce[row[i].wheel]=value;
            state[row[i].car].phase=1.5707963267948966;
            if(value==0)state[row[i].car].corner[row[i].wheel]=.05f;
            for(int car=0;car<NIS_SCENE_CARS;car++) {
                float lift[4]; nis_hydraulics_step(&state[car],&input[car],1.f/60,lift);
                for(int w=0;w<4;w++) {
                    float actual=state[car].corner[w];
                    if(car==row[i].car && w==row[i].wheel) {
                        if(value>0)CHECK(actual>0); else CHECK(actual<.05f);
                    } else CHECK(actual==0);
                }
            }
        }
        for (int car=0;car<NIS_SCENE_CARS;car++) for (int w=0;w<4;w++) for (int k=0;k<2;k++) {
            int chosen=-1; for(int j=0;j<nr;j++) if(row[j].kind==k && row[j].car==car && row[j].wheel==w && row[j].frame<=tick*.5f &&
                (chosen<0 || row[j].frame>=row[chosen].frame)) chosen=j;
            float expected=chosen<0?0:row[chosen].value;
            CHECK(fabsf((k?cues.car[car].extend[w]:cues.car[car].bounce[w])-expected)<1e-6f);
        }
    }
}
int main(int argc,char **argv) {
    NisEventTrack empty={0}; NisSceneCues a,b; memset(&a,0,sizeof a); a.flash_tick=-1;
    nis_scene_cues_sample(&empty,0,&b); CHECK(!memcmp(&a,&b,sizeof a));
    const char *damaged="EVENT: nan CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_FL 1\n"
        "EVENT: 0 CAR_HYDRAULIC_BOUNCE 1junk CAR_WHEEL_FL 1\n"
        "EVENT: 0 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_BAD 1\n"
        "EVENT: 0 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_FR junk\n"
        "EVENT: 0 CAR_BURNOUT_ADDITIVE 99999999999999999999 1\n"
        "EVENT: 0 SCREEN_FLASH junk 1\n"
        "EVENT: nan SEQ_CAR_NITRO 1 1\n"
        "EVENT: 0 SEQ_CAR_NITRO 9 1\n"
        "EVENT: 0 SEQ_CAR_NITRO 1 nan\n"
        "EVENT: 0 CAR_TRIGGER_EFFECT 1 CARFX_NITRO inf 3\n"
        "EVENT: 0 CAR_TRIGGER_EFFECT 1 CARFX_NITRO 1 99999999999999999999\n";
    NisEventTrack invalid; CHECK(nis_events_parse(&invalid,damaged,strlen(damaged))==0);
    nis_scene_cues_sample(&invalid,20,&b); CHECK(!memcmp(&a,&b,sizeof a));
    const char *bad_audio="EVENT: nan CAR_AUDIO_PATTERN 1 1 1\n"
        "EVENT: 1 CAR_AUDIO_PATTERN -2147483648 1 1\n"
        "EVENT: 1 CAR_AUDIO_PATTERN 1 999999999999999999999 1\n"
        "EVENT: 1 CAR_AUDIO_PATTERN 1 1 2147483648\n"
        "EVENT: 1 CAR_AUDIO_PATTERN 1 1 nan\n"
        "EVENT: 1 CAR_AUDIO_PATTERN 1 1 -inf\n"
        "EVENT: 1073741824 CAR_AUDIO_PATTERN 1 1 1\n"
        "EVENT: 1 CAR_AUDIO_PATTERN 1 1 1.00000000000000000000000000000000000000000000000000junk\n"
        "EVENT: 1 WORLD_MESSAGE DOOR_POSITION nan 3\n"
        "EVENT: -1 WORLD_MESSAGE DOOR_POSITION 1 3\n";
    CHECK(nis_events_parse(&invalid,bad_audio,strlen(bad_audio))==0);
    const char *fraction="EVENT: 1.5 CAR_AUDIO_PATTERN 1 2 -1.75f\n";
    CHECK(nis_events_parse(&invalid,fraction,strlen(fraction))==1);
    CHECK(invalid.ev[0].param==-1 && invalid.ev[0].frame==1.5f);
    static const char terminated[]="EVENT: 2 CAR_AUDIO_PATTERN 1 4 1.0f";
    CHECK(nis_events_parse(&invalid,terminated,sizeof terminated)==1);
    CHECK(invalid.ev[0].pattern==4 && invalid.ev[0].param==1);
    static const char embedded[]="EVENT: 2 CAR_AUDIO_PATTERN 1 4 1\0bad";
    CHECK(nis_events_parse(&invalid,embedded,sizeof embedded)==0);
    NisEventTrack extreme={0}; extreme.n=2; extreme.ev[0].kind=NIS_EV_CAR_AUDIO;
    extreme.ev[0].car=INT_MIN; extreme.ev[0].frame=0; extreme.ev[0].pattern=1;
    extreme.ev[1].kind=NIS_EV_FLASH; extreme.ev[1].frame=1073741824.0f; extreme.ev[1].value=1;
    nis_scene_cues_sample(&extreme,INT_MAX,&b); CHECK(!memcmp(&a,&b,sizeof a));
    const char *sample="EVENT: 5 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_RL .4\nEVENT: 9 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_RL 1\nEVENT: 7 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_RL 0\nEVENT: 5 SCREEN_FLASH 1 1\n";
    NisEventTrack t; nis_events_parse(&t,sample,strlen(sample));
    nis_scene_cues_sample(&t,14,&b); CHECK(b.car[0].extend[2]==0 && b.flash_tick==10);
    CHECK(nis_flash_gain(-1)==0 && nis_flash_gain(0)>.99f && nis_flash_gain(0)<1 && nis_flash_gain(2)==nis_flash_gain(0) && nis_flash_gain(3)<nis_flash_gain(2) && nis_flash_gain(5)>0 && nis_flash_gain(6)==0);
    nis_scene_cues_sample(&t,10,&b); CHECK(b.car[0].extend[2]==.4f);
    const char *fx="EVENT: 2 CAR_TRIGGER_EFFECT 2 CARFX_NOS_BLOWOFF 1 3\n"
        "EVENT: 3 SEQ_CAR_NITRO 2 1\n"
        "EVENT: 4 CAR_TRIGGER_EFFECT 2 CARFX_NOS_BLOWOFF 0 3\n";
    nis_events_parse(&t,fx,strlen(fx));
    nis_scene_cues_sample(&t,3,&b); CHECK(b.car[1].blowoff==0 && b.car[1].nitro==0);
    nis_scene_cues_sample(&t,6,&b); CHECK(b.car[1].blowoff==1 && b.car[1].nitro==0 && b.car[0].nitro==0);
    nis_scene_cues_sample(&t,7,&b); CHECK(b.car[1].blowoff==1 && b.car[1].nitro==0);
    nis_scene_cues_sample(&t,8,&b); CHECK(b.car[1].blowoff==0);
    nis_scene_cues_sample(&t,9,&b); CHECK(b.car[1].nitro==0);
    nis_scene_cues_sample(&t,10,&b); CHECK(b.car[1].nitro==2);
    nis_scene_cues_sample(&t,15,&b); CHECK(b.car[1].nitro==2);
    nis_scene_cues_sample(&t,16,&b); CHECK(b.car[1].nitro==0);
    const char *overlap="EVENT: 3 SEQ_CAR_NITRO 1 1\n"
        "EVENT: 5 CAR_TRIGGER_EFFECT 1 CARFX_NITRO .5 3\n"
        "EVENT: 20 SEQ_CAR_BURNOUT 2 10\n";
    nis_events_parse(&t,overlap,strlen(overlap));
    nis_scene_cues_sample(&t,10,&b); CHECK(b.car[0].nitro==.5f);
    nis_scene_cues_sample(&t,16,&b); CHECK(b.car[0].nitro==0);
    const char *reverse_tie="EVENT: 5 CAR_TRIGGER_EFFECT 1 CARFX_NITRO .5 3\n"
        "EVENT: 3 SEQ_CAR_NITRO 1 1\n";
    NisEventTrack tie; nis_events_parse(&tie,reverse_tie,strlen(reverse_tie));
    nis_scene_cues_sample(&tie,10,&b); CHECK(b.car[0].nitro==2);
    nis_scene_cues_sample(&t,20,&b); CHECK(b.car[1].burnout_additive==10);
    nis_scene_cues_sample(&t,40,&b); CHECK(b.car[1].burnout_additive==6);
    nis_scene_cues_sample(&t,60,&b); CHECK(b.car[1].burnout_additive==0);
    nis_events_parse(&t,sample,strlen(sample)); nis_scene_cues_sample(&t,10,&b);
    FeShowroomHydraulics hyd={0}; float wheels[4];
    float old=nis_hydraulics_step(&hyd,&b.car[0],0,wheels); CHECK(old==0);
    CHECK(nis_hydraulics_step(&hyd,&b.car[0],1.0f/60,wheels)>0);
    FeShowroomHydraulics paused=hyd;
    nis_hydraulics_step(&hyd,&b.car[0],0,wheels); CHECK(!memcmp(&hyd,&paused,sizeof hyd));
    NisSceneCarCues extension={0};
    extension.extend[0]=1;
    memset(&hyd,0,sizeof hyd);
    for(int tick=0;tick<60;tick++)nis_hydraulics_step(&hyd,&extension,1.f/60,wheels);
    CHECK(fabsf(hyd.corner[0]-.5f)<1e-6f && fabsf(wheels[0]-.35f)<1e-6f);
    for(int w=1;w<4;w++)CHECK(hyd.corner[w]==0 && wheels[w]==0);
    float hubs[4][16]={{0}},up[3]={0,0,1};
    for(int w=0;w<4;w++){hubs[w][12]=w<2?1:-1;hubs[w][13]=w%2?-1:1;}
    showroom_hydraulic_up(&hyd,(const float (*)[16])hubs,0,up);
    CHECK(up[0]<0 && up[1]<0 && up[2]>0);
    memset(&extension,0,sizeof extension);
    for(int tick=0;tick<120;tick++)nis_hydraulics_step(&hyd,&extension,1.f/60,wheels);
    CHECK(hyd.corner[0]==0 && wheels[0]==0);
    nis_scene_cues_sample(NULL,-1,&b); CHECK(!memcmp(&a,&b,sizeof a));
    if(argc>1 && argv[1][0]) {
        char path[4096]; for(int type=0;type<2;type++) for(int i=1;i<=28;i++) {
            snprintf(path,sizeof path,"%s/NIS/Scene_%sNis%02d_EvtTrk.txt",argv[1],type?"Ending":"Intro",i); track(path);
        }
        CHECK(files==30 && rows==46 && audio_rows==143 && sequences==125 && effects==75);
    }
    printf("race scene cues: %d files, %d hydraulic rows, %d engine rows, %d failures\n",files,rows,audio_rows,failures);
    return failures?1:0;
}
