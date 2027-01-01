#include "race_ending.h"
#include "race_rules.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
/* Renderer stub allows the data loader to be exercised without creating a graphics context. */
static int render_live;
NisRender *nis_render_create(const NisSceneChars *s) { if (!s) return NULL; render_live++; return (NisRender *)s; }
void nis_render_free(NisRender *r) { if (r) render_live--; }
static int failures;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n",__LINE__,#x); failures++; } } while (0)
static void put32(unsigned char *p, uint32_t v) { for (int i=0;i<4;i++) p[i]=(unsigned char)(v>>(i*8)); }
static void putbe(unsigned char *p, uint32_t v) { for (int i=0;i<4;i++) p[i]=(unsigned char)(v>>(24-i*8)); }
static uint32_t hash(const char *s) { uint32_t h=~0u; while (*s) h=h*33u+(unsigned char)*s++; return h; }
static int link_asset(const char *root, const char *fixture, const char *name) {
    char source[4096], target[4096];
    if (snprintf(source,sizeof source,"%s/%s",root,name)>=(int)sizeof source ||
        snprintf(target,sizeof target,"%s/%s",fixture,name)>=(int)sizeof target) return 0;
    return symlink(source,target)==0;
}
/* A structurally valid index with one mapped entry whose stream is corrupt. */
static int fake_archive(const char *path, long *index_offset) {
    static const char index_name[]="speech/nisaudio.idx", bank_name[]="speech/nisaudio.big";
    unsigned char data[512]={0};
    size_t dir_size=16+8+sizeof index_name+8+sizeof bank_name;
    size_t index_size=0x81, bank_off=dir_size+index_size, at=16;
    memcpy(data,"BIG4",4); putbe(data+4,(uint32_t)(bank_off+12)); putbe(data+8,2); putbe(data+12,(uint32_t)dir_size);
    putbe(data+at,(uint32_t)dir_size); putbe(data+at+4,(uint32_t)index_size);
    memcpy(data+at+8,index_name,sizeof index_name); at+=8+sizeof index_name;
    putbe(data+at,(uint32_t)bank_off); putbe(data+at+4,12);
    memcpy(data+at+8,bank_name,sizeof bank_name);
    unsigned char *idx=data+dir_size;
    put32(idx,1); put32(idx+4,2); put32(idx+0x5c,17); put32(idx+0x60,0x70);
    idx[0x70]=0x24; idx[0x71]=0x40; idx[0x72]=idx[0x73]=0xff; idx[0x74]=3; idx[0x75]=1;
    FILE *f=fopen(path,"wb");
    if (!f) return 0;
    int ok=fwrite(data,1,bank_off+12,f)==bank_off+12;
    if (fclose(f)!=0) ok=0;
    *index_offset=(long)dir_size;
    return ok;
}
static void missing_assets(const char *root, RaceEndingEligibility *a) {
    char resolved[4096], fixture[]="build/scratch/race-ending-XXXXXX", path[4096];
    if (!realpath(root,resolved) || !mkdtemp(fixture)) { CHECK(0); return; }
    CHECK(link_asset(resolved,fixture,"GLOBAL"));
    snprintf(path,sizeof path,"%s/NIS",fixture); CHECK(mkdir(path,0700)==0);
    static RaceEnding e;
    /* A valid candidate and camera with no scene bundle must return immediately. */
    CHECK(!race_ending_load(&e,fixture,4011,a,0));
    CHECK(!e.active && !e.nrow && render_live==0);
    CHECK(link_asset(resolved,fixture,"NIS/Scene_EndingNis01_BundleB.bun"));
    CHECK(link_asset(resolved,fixture,"NIS/Scene_EndingNis01_EvtTrk.txt"));
    /* A real scene with no sound archive releases its characters and renderer. */
    CHECK(!race_ending_load(&e,fixture,4011,a,0));
    CHECK(!e.active && !e.nrow && render_live==0);
    CHECK(link_asset(resolved,fixture,"NIS/Scene_EndingNis04_BundleB.bun"));
    CHECK(!race_ending_load(&e,fixture,4011,a,3));
    CHECK(!e.active && !e.nrow && render_live==0);
    a->suv=1;
    CHECK(!race_ending_load(&e,fixture,4011,a,0));
    CHECK(!e.active && !e.nrow && render_live==0);
    a->suv=0;
    snprintf(path,sizeof path,"%s/SDATA",fixture); CHECK(mkdir(path,0700)==0);
    snprintf(path,sizeof path,"%s/SDATA/sdat.viv",fixture);
    long index_offset=0; CHECK(fake_archive(path,&index_offset));
    int status=99; const unsigned char present[3]={0,0,0}, absent[3]={0,1,0};
    Speech *clip=speech_load_nis_checked(fixture,0x4024,absent,512,&status);
    CHECK(!clip && status==SPEECH_NIS_UNMAPPED);
    clip=speech_load_nis_checked(fixture,0x4024,present,512,&status);
    CHECK(!clip && status==SPEECH_NIS_ERROR);
    FILE *f=fopen(path,"r+b");
    if (f) { CHECK(fseek(f,index_offset,SEEK_SET)==0); CHECK(fputc(0,f)!=EOF); CHECK(fclose(f)==0); }
    else CHECK(0);
    clip=speech_load_nis_checked(fixture,0x4024,absent,512,&status);
    CHECK(!clip && status==SPEECH_NIS_ERROR);
    CHECK(unlink(path)==0);
    snprintf(path,sizeof path,"%s/SDATA",fixture); CHECK(rmdir(path)==0);
    snprintf(path,sizeof path,"%s/NIS/Scene_EndingNis01_BundleB.bun",fixture); CHECK(unlink(path)==0);
    snprintf(path,sizeof path,"%s/NIS/Scene_EndingNis01_EvtTrk.txt",fixture); CHECK(unlink(path)==0);
    snprintf(path,sizeof path,"%s/NIS/Scene_EndingNis04_BundleB.bun",fixture); CHECK(unlink(path)==0);
    snprintf(path,sizeof path,"%s/NIS",fixture); CHECK(rmdir(path)==0);
    snprintf(path,sizeof path,"%s/GLOBAL",fixture); CHECK(unlink(path)==0);
    CHECK(rmdir(fixture)==0);
}
int main(int argc, char **argv) {
    CHECK(!race_ending_marker_only(RR_DOWNHILL_FIRST-1));
    for(int id=RR_DOWNHILL_FIRST;id<RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES;id++)
        CHECK(race_ending_marker_only(id));
    CHECK(!race_ending_marker_only(RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES));
    CHECK(!race_ending_marker_only(4011)); /* circuit */
    CHECK(!race_ending_marker_only(4312)); /* circuit Drift */
    NisAnchor line={{7,-4,88},4.71238898f};
    float pos[3]={0},direction=1;
    CHECK(race_ending_stop_pose(&line,2,pos,&direction));
    CHECK(pos[0]==7 && pos[1]==-4 && pos[2]==2 && fabsf(direction)<1e-5f);
    line.yaw=0;
    CHECK(race_ending_stop_pose(&line,2,pos,&direction));
    CHECK(fabsf(direction-1.570796327f)<1e-5f);
    CHECK(!race_ending_stop_pose(NULL,2,pos,&direction));
    CHECK(!race_ending_stop_pose(&line,NAN,pos,&direction));
    line.yaw=NAN;
    CHECK(!race_ending_stop_pose(&line,2,pos,&direction));
    CHECK(race_ending_fov_bau(1.570796327f,640,480)==16384);
    CHECK(race_ending_fov_bau(1.570796327f,1280,720)==16384);
    CHECK(!race_ending_fov_bau(1e-6f,640,480));
    CHECK(!race_ending_fov_bau(0.001f,4000,1));
    CHECK(!race_ending_fov_bau(NAN,640,480));
    CHECK(!race_ending_fov_bau(INFINITY,640,480));
    static RaceEnding e;
    unsigned char data[8+0x388]={0}; unsigned char *p=data+8;
    put32(data,0x37070); put32(data+4,sizeof data-8); put32(p+4,4); put32(p+0x14,1);
    for (int i=0;i<4;i++) { char name[32]; snprintf(name,sizeof name,"EndingNis%02d",i+1); put32(p+0x25c+i*8,hash(name)); p[0x25c+i*8+4]=(unsigned char)i; p[0x25c+i*8+5]=(unsigned char)(i&1?0x40:0xc0); p[0x25c+i*8+6]=1; p[0x25c+i*8+7]=2; }
    p[0x37c]=42; p[0x37c+10]=0x0f;
    CHECK(race_ending_candidates(&e,data,sizeof data,RR_DOWNHILL_FIRST)==4); /* raw lookup remains available */
    CHECK(race_ending_candidates(&e,data,sizeof data,42)==4);
    RaceEndingEligibility a={.local_player=1,.rear_share=0.8f,.available_bytes=1600000};
    CHECK(race_ending_select(&e,&a,0)==2);
    a.rear_share=0.8001f; CHECK(race_ending_select(&e,&a,0)==0); CHECK(race_ending_select(&e,&a,1)==2);
    CHECK(race_ending_select(&e,&a,1)==2);
    /* Duplicate candidates remain distinct rows and are bounded by the table count. */
    e.row[2]=e.row[0]; CHECK(race_ending_select(&e,&a,1)==2);
    CHECK(race_ending_candidates(&e,data,sizeof data,42)==4);
    a.local_player=0; CHECK(race_ending_select(&e,&a,0)==1); CHECK(race_ending_select(&e,&a,1)==3);
    a.available_bytes=1599999; CHECK(race_ending_select(&e,&a,0)==3);
    a.local_player=1; CHECK(race_ending_select(&e,&a,0)==-1);
    a.network=1; CHECK(race_ending_select(&e,&a,0)==-1); a.network=0; a.split=1; CHECK(race_ending_select(&e,&a,0)==-1);
    a.split=0; a.local_player=0; a.available_bytes=1600000; e.row[1].camera_ready=1; e.scene[1].loaded=1; e.scene[1].frames=3;
    NisAnchor anchor={{1,2,3},0};
    CHECK(race_ending_start(&e,&a,0,&anchor));
    const char *cue_text="EVENT: 1 CAR_AUDIO_PATTERN 2 5 1\nEVENT: 2 CAR_HYDRAULIC_EXTEND 1 CAR_WHEEL_RL 1\n";
    NisSceneCues cues;
    nis_events_parse(&e.scene[1].events,cue_text,strlen(cue_text));
    nis_scene_cues_sample(&race_ending_scene(&e)->events,e.tick,&cues); CHECK(cues.car[1].pattern==0);
    CHECK(race_ending_step(&e)); nis_scene_cues_sample(&race_ending_scene(&e)->events,e.tick,&cues); CHECK(cues.car[1].pattern==0);
    CHECK(race_ending_step(&e)); nis_scene_cues_sample(&race_ending_scene(&e)->events,e.tick,&cues); CHECK(cues.car[1].pattern==5);
    race_ending_skip(&e); CHECK(!e.playing);
    nis_scene_cues_sample(e.playing?&race_ending_scene(&e)->events:NULL,e.playing?e.tick:-1,&cues);
    CHECK(cues.car[1].pattern==0 && cues.car[0].extend[2]==0);
    CHECK(race_ending_start(&e,&a,0,&anchor));
    for (int i=0;i<5;i++) CHECK(race_ending_step(&e));
    CHECK(!race_ending_step(&e)); CHECK(e.active && !e.playing && e.tick==6);
    CHECK(!race_ending_step(&e) && e.tick==6 && race_ending_scene(&e));
    CHECK(race_ending_start(&e,&a,0,&anchor)); race_ending_skip(&e);
    CHECK(e.active && !e.playing && e.tick==6 && !race_ending_step(&e) && race_ending_scene(&e));
    CHECK(!race_ending_start(&e,&a,1,&anchor));
    p[0x37c+10]=2; CHECK(race_ending_candidates(&e,data,sizeof data,42)==1); CHECK(e.row[0].scene==2);
    CHECK(!race_ending_candidates(&e,data,20,42));
    put32(p+4,RACE_ENDING_ROWS+1); CHECK(!race_ending_candidates(&e,data,sizeof data,42));
    put32(p+4,4); put32(p+0x14,4097); CHECK(!race_ending_candidates(&e,data,sizeof data,42));
    memset(&e,0,sizeof e);
    e.active=1;e.playing=1;e.nrow=1;
    CHECK(!race_ending_load(&e,"/nonexistent",RR_DOWNHILL_FIRST,&a,0));
    CHECK(!e.active && !e.playing && !e.nrow);
    CHECK(!race_ending_load(&e,"/nonexistent",42,&a,0));
    CHECK(!race_ending_start(&e,&a,0,&anchor));
    race_ending_free(&e); CHECK(render_live==0);
    if (argc>1 && argv[1][0]) {
        char tracks[1024];
        snprintf(tracks,sizeof tracks,"%s/TRACKS",argv[1]);
        CHECK(race_ending_suv(argv[1],"HUMMER") == 1);
        CHECK(race_ending_suv(argv[1],"350Z") == 0);
        CHECK(race_ending_suv(argv[1],"no-such-car") == -1);
        NisAnchor marker;
        CHECK(race_ending_anchor(tracks,"STREAML4RA",4011,0,0,&marker));
        CHECK(marker.pos[0]<-892.2f && marker.pos[0]>-892.5f);
        for(int id=RR_DOWNHILL_FIRST;id<RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES;id++) {
            NisAnchor hill={0};
            CHECK(race_ending_anchor(tracks,"STREAML4RA",id,0,1,&hill));
            CHECK(race_ending_stop_pose(&hill,-1,pos,&direction));
            CHECK(pos[0]==hill.pos[0] && pos[1]==hill.pos[1] && pos[2]==-1);
            CHECK(fabsf(sinf(direction)-cosf(hill.yaw))<1e-5f);
            CHECK(fabsf(cosf(direction)+sinf(hill.yaw))<1e-5f);
        }
        NisAnchor forward={0},backward={0};
        CHECK(race_ending_anchor(tracks,"STREAML4RA",4101,0,1,&forward));
        CHECK(race_ending_anchor(tracks,"STREAML4RA",4101,1,1,&backward));
        CHECK(forward.yaw!=backward.yaw);
        CHECK(!race_ending_anchor(tracks,"STREAML4RA",1,0,0,&marker));
        a.local_player=1; a.rear_share=1; a.available_bytes=1600000;
        missing_assets(argv[1],&a);
        /* A loaded ordinary ending is released before a downhill is rejected. */
        CHECK(race_ending_load(&e,argv[1],4011,&a,0));
        CHECK(render_live==1);
        for(int id=RR_DOWNHILL_FIRST;id<RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES;id++) {
            CHECK(!race_ending_load(&e,argv[1],id,&a,0));
            CHECK(!e.nrow && !e.active && render_live==0);
        }
        uint32_t ending03_samples=0;
        for (unsigned seed=0;seed<4;seed++) {
            int loaded=race_ending_load(&e,argv[1],4011,&a,seed);
            CHECK(loaded);
            if (!loaded) continue;
            CHECK(e.nrow==8);
            int selected=race_ending_select(&e,&a,seed);
            CHECK(selected>=0 && e.row[selected].camera_ready);
            int scene=e.row[selected].scene-1;
            CHECK(scene==(int)seed && e.scene[scene].loaded && e.scene[scene].frames==550 && e.scene[scene].npath==2);
            CHECK(e.scene[scene].chars && e.scene[scene].chars->nactors>0);
            CHECK(e.cpu_bytes && e.gpu_bytes && e.peak_estimate_bytes>e.cpu_bytes+e.gpu_bytes);
            printf("scene %d memory estimate CPU %.2f MiB GPU %.2f MiB peak %.2f MiB\n",scene+1,
                e.cpu_bytes/1048576.0,e.gpu_bytes/1048576.0,e.peak_estimate_bytes/1048576.0);
            CHECK(render_live==1);
            CHECK(race_ending_start(&e,&a,seed,&anchor));
            CHECK(race_ending_player_path(&e,&a)==0);
            const NisFlyoverTrack *track=race_ending_camera(&e);
            CHECK(track && track->count>0);
            if (track) for (int tick=0;tick<=track->ticks;tick++) {
                NisFlyoverPose pose;
                nis_scene_camera_sample(track,tick,&anchor,&pose);
                CHECK(race_ending_fov_bau(pose.fov,640,480)>0);
                CHECK(race_ending_fov_bau(pose.fov,640,360)>0);
                float near_plane=nis_flyover_sample_near(track,tick);
                CHECK(near_plane>0 && near_plane<500 && near_plane!=0.1f);
            }
            Speech *clip=race_ending_take_speech(&e);
            CHECK(clip && speech_bytes(clip)>0);
            if (scene==2) ending03_samples=speech_samples(clip);
            if (scene==3) CHECK(ending03_samples>0 && speech_samples(clip)==ending03_samples);
            CHECK(!race_ending_take_speech(&e));
            if (clip) printf("scene %d audio %.2f seconds\n",scene+1,(double)speech_samples(clip)/speech_rate(clip));
            speech_destroy(clip);
            float pos[3],heading; CHECK(race_ending_car_pose(&e,0,pos,&heading));
            if (seed==0) {
                for (int tick=0;tick<1099;tick++) CHECK(race_ending_step(&e));
                CHECK(!race_ending_step(&e) && e.active && !e.playing && e.tick==1100);
            } else { race_ending_skip(&e); CHECK(e.active && !e.playing && e.tick==1100 && !race_ending_step(&e)); }
            CHECK(race_ending_car_pose(&e,0,pos,&heading));
            CHECK(!race_ending_step(&e) && e.tick==1100);
            race_ending_free(&e); CHECK(render_live==0);
        }
        a.suv=1;
        for (unsigned seed=0;seed<4;seed++) {
            int loaded=race_ending_load(&e,argv[1],4011,&a,seed);
            CHECK(loaded);
            if (loaded) {
                printf("SUV scene %u peak estimate %.2f MiB\n",seed+1,e.peak_estimate_bytes/1048576.0);
                CHECK(race_ending_start(&e,&a,seed,&anchor));
                CHECK(e.row[e.selected_row].camera_ready);
                CHECK(!race_ending_take_speech(&e));
            }
            race_ending_free(&e); CHECK(render_live==0);
        }
        a.suv=0; a.available_bytes=1599999;
        CHECK(race_ending_load(&e,argv[1],4011,&a,0));
        CHECK(race_ending_start(&e,&a,0,&anchor));
        CHECK(e.row[e.selected_row].scene==4);
        race_ending_free(&e); CHECK(render_live==0);
    } else puts("race_ending_test: installed data checks skipped");
    printf("race_ending_test: %s\n",failures?"FAIL":"PASS"); return failures!=0;
}
