/* Offline scene cue routing through the existing positional engine voices. */
#include <SDL.h>
#include <assert.h>
#include <dirent.h>
#include <unistd.h>
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include "race_intro_audio.h"

static void write_reference(const char *path, int marker, int valid) {
    unsigned char data[2048] = {'M','Z'};
    data[60]=64;
    if (valid) memcpy(data+64,"PE\0\0",4);
    data[100]=(unsigned char)marker;
    FILE *f=fopen(path,"wb");
    assert(f && fwrite(data,1,sizeof data,f)==sizeof data);
    assert(!fclose(f));
}

static void reference_paths(void) {
    char root[]="build/scratch/audio-reference-XXXXXX", normal[128], companion[128];
    assert(mkdtemp(root));
    snprintf(normal,sizeof normal,"%s/speed2.exe",root);
    snprintf(companion,sizeof companion,"%s/speed2.nocd12.exe",root);
    size_t n=1;
    assert(!read_audio_reference(root,NULL,&n) && !n);
    write_reference(normal,1,1);
    unsigned char *data=read_audio_reference(root,"",&n);
    assert(data && n==2048 && data[100]==1); free(data);
    write_reference(companion,2,0);
    data=read_audio_reference(root,NULL,&n);
    assert(data && n==2048 && data[100]==1); free(data);
    write_reference(companion,2,1);
    data=read_audio_reference(root,NULL,&n);
    assert(data && n==2048 && data[100]==2); free(data);
    data=read_audio_reference(root,normal,&n);
    assert(data && n==2048 && data[100]==1); free(data);
    assert(!unlink(normal));
    assert(!read_audio_reference(root,normal,&n) && !n);
    data=read_audio_reference(root,NULL,&n);
    assert(data && n==2048 && data[100]==2); free(data);
    assert(!unlink(companion) && !rmdir(root));
}

/* Banks are prepared before playback; isolate target publication from loading. */
static int scene_select(SDL_AudioDeviceID dev, const char *root,
                        const char *const *names, int n) {
    (void)dev; (void)root; (void)names;
    assert(n == opp_voices);
    return n;
}
static const OpsMix *scene_mix(const char *root) {
    static const OpsMix mix = {.loaded=1,.curve={4,4,4,4},.far_m={100,100,100,100}};
    (void)root;
    return &mix;
}
#define audio_opponents_select scene_select
#define audio_opponent_mix scene_mix
#include "opponent_audio.h"
#undef audio_opponents_select
#undef audio_opponent_mix

static void write_knots(unsigned char *dst, const NisEngineKnot *knots, size_t count) {
    for (size_t i = 0; i < count; i++, dst += 4) {
        dst[0] = (unsigned char)knots[i].rpm;
        dst[1] = (unsigned char)(knots[i].rpm >> 8);
        dst[2] = knots[i].throttle_pct;
    }
}

static void extra_curves(void) {
    unsigned char image[2048] = {0};
    size_t pos8 = 128, pos9 = pos8 + sizeof nis_engine_8 / sizeof *nis_engine_8 * 4;
    size_t pos10 = pos9 + (sizeof nis_engine_9 / sizeof *nis_engine_9 * 4 + 7) / 8 * 8;
    size_t pos12 = 900, pos13 = pos12 + sizeof nis_engine_12 / sizeof *nis_engine_12 * 4;
    size_t pos14 = pos13 + sizeof nis_engine_13 / sizeof *nis_engine_13 * 4;
    size_t pos15 = pos14 + sizeof nis_engine_14 / sizeof *nis_engine_14 * 4;
    float rpm, load, generic_rpm, generic_load;

    image[0] = 'M'; image[1] = 'Z'; image[60] = 64;
    memcpy(image + 64, "PE\0\0", 4);
    write_knots(image + pos8, nis_engine_8, sizeof nis_engine_8 / sizeof *nis_engine_8);
    write_knots(image + pos10, nis_engine_10, sizeof nis_engine_10 / sizeof *nis_engine_10);
    write_knots(image + pos12, nis_engine_12, sizeof nis_engine_12 / sizeof *nis_engine_12);
    const size_t starts[] = {pos9, pos13, pos14, pos15};
    const unsigned counts[] = {57, 48, 28, 25};
    const unsigned patterns[] = {9, 13, 14, 15};
    for (unsigned j = 0; j < 4; j++) {
        for (unsigned i = 0; i < counts[j]; i++) {
            unsigned value = 2000 + j * 500 + i * 40;
            unsigned char *p = image + starts[j] + i * 4;
            p[0] = (unsigned char)value;
            p[1] = (unsigned char)(value >> 8);
            p[2] = (unsigned char)(20 + j * 10);
        }
    }
    assert(audio_nis_engine_load_image(image, sizeof image));
    for (unsigned j = 0; j < 4; j++) {
        assert(race_scene_engine_pattern(patterns[j]) == patterns[j]);
        assert(race_scene_engine_sample(patterns[j], 0, &rpm, &load));
        assert(rpm == (float)(2010 + j * 500));
        assert(fabsf(load - (0.2f + j * 0.1f)) < 1e-6f);
    }
    image[pos13 + 2] = 101;
    assert(!audio_nis_engine_load_image(image, sizeof image));
    assert(!audio_nis_engine_available(9));
    assert(race_scene_engine_pattern(9) == 5);
    assert(race_scene_engine_sample(9, 0, &rpm, &load));
    assert(audio_nis_engine_sample(5, 0, &generic_rpm, &generic_load));
    assert(rpm == generic_rpm && load == generic_load);
    assert(!audio_nis_engine_load_image(image, 64));
    assert(!audio_nis_engine_load_image(NULL, 64));
    size_t size = 0;
    assert(!read_exe_path("build/scratch/no-such-executable", &size));
}

static void voices(void) {
    static int16_t pcm[2] = {12000,12000};
    static const char track[] =
        "EVENT: 0 CAR_AUDIO_PATTERN 1 5 1\n"
        "EVENT: 4 CAR_AUDIO_PATTERN 2 6 1\n"
        "EVENT: 8 CAR_AUDIO_PATTERN 3 7 1\n";
    NisEventTrack events;
    NisSceneCues cues;
    assert(nis_events_parse(&events,track,sizeof track-1)==3);
    nis_scene_cues_sample(&events,18,&cues);
    memset(opp_voice,0,sizeof opp_voice);
    opp_voices=3; output_channels=2; g_audio_spatial_enabled=1;
    AiCar pose[3]={0};
    OpponentCar cars[3]={0};
    const float cam[3]={0},look[3]={1,0,0};
    for(int k=0;k<3;k++) {
        OpponentVoice *v=&opp_voice[k];
        AudioSampleBand band={.samples=pcm,.sample_count=2,.srate=44100};
        v->bands.idle_band=band;
        for(int j=0;j<3;j++)v->bands.accel_bands[j]=v->bands.decel_bands[j]=band;
        v->bands.sample_mode=1; v->rpm_min=1000; v->rpm_max=8000;
        v->detune=1; v->pitch=v->cur_pitch=1; v->cutoff=OPS_CUTOFF_OPEN;
        pose[k].pos[1]=(float)(k-1)*5;
        cars[k]=(OpponentCar){"TEST",&pose[k],1,1,0,0,NULL,OPP_BOTTLE_OFF};
        assert(race_scene_audio_target(&cues,k,18,1,0,&cars[k].revs,&cars[k].load));
        float rpm,load;
        assert(audio_nis_engine_sample((unsigned)(5+k),(unsigned)(18-8*k),&rpm,&load));
        assert(fabsf(cars[k].revs-fminf(1,fmaxf(0,(rpm-1000)/9000)))<1e-6f);
        assert(cars[k].load==load);
    }
    opponent_audio_frame(0,NULL,cars,3,cam,look,cam,1.f/60,NULL,RIVAL_ROAD,0);
    for(int k=0;k<3;k++) {
        assert(opp_voice[k].revs==cars[k].revs);
        assert(opp_voice[k].load==cars[k].load);
        assert(opp_voice[k].gain>0);
        assert(!opp_voice[k].burning);
    }
    assert(opp_voice[0].pan_right>opp_voice[0].pan_left);
    assert(opp_voice[2].pan_left>opp_voice[2].pan_right);
    /* An empty installed track must leave the pre-existing voice output exact. */
    NisEventTrack empty={0}; NisSceneCues absent;
    nis_scene_cues_sample(&empty,18,&absent);
    OpponentVoice saved[3]; memcpy(saved,opp_voice,sizeof saved);
    int fresh=opp_fresh;
    float before[128]={0},after[128]={0};
    opponents_render(before,64,1);
    memcpy(opp_voice,saved,sizeof saved); opp_fresh=fresh;
    for(int k=0;k<3;k++) {
        float revs=opp_voice[k].revs,load=opp_voice[k].load;
        assert(!race_scene_audio_target(&absent,k,18,1,0,&revs,&load));
        assert(revs==opp_voice[k].revs && load==opp_voice[k].load);
    }
    opponents_render(after,64,1);
    assert(!memcmp(before,after,sizeof before));
    memcpy(opp_voice,saved,sizeof saved); opp_fresh=fresh;
    /* Skip silences a voice even when the ordinary race update runs in the
       same frame; a car without a scene cue keeps its normal target. */
    OpponentCar skipped[3]; memcpy(skipped,cars,sizeof skipped);
    skipped[0].present=race_scene_voice_present(1,1,1);
    skipped[1].present=race_scene_voice_present(1,0,1);
    skipped[2].present=race_scene_voice_present(1,1,0);
    opponent_audio_frame(0,NULL,skipped,3,cam,look,cam,1.f/60,NULL,RIVAL_ROAD,0);
    assert(opp_voice[0].gain==0);
    assert(opp_voice[1].gain>0 && opp_voice[2].gain>0);
    memcpy(opp_voice,saved,sizeof saved); opp_fresh=fresh;
    for(int paused=0;paused<2;paused++) {
        int live[3]={0};
        memcpy(opp_voice,saved,sizeof saved); opp_fresh=fresh;
        float audible[2048]={0}; opponents_render(audible,1024,1);
        assert(audible[2000]!=0);
        for(int k=0;k<3;k++) {
            race_scene_voice_update(k,&live[k],1); assert(live[k]);
            float revs=-2,load=-3;
            assert(!race_scene_audio_target(&cues,k,18,paused,paused,&revs,&load));
            assert(revs==-2 && load==-3);
            race_scene_voice_update(k,&live[k],0); assert(!live[k]);
        }
        opponent_audio_frame(0,NULL,cars,3,cam,look,cam,0,NULL,RIVAL_ROAD,0);
        float block[2048]={0};
        for(int i=0;i<16;i++) {memset(block,0,sizeof block);opponents_render(block,1024,1);}
        for(int k=0;k<3;k++)assert(opp_voice[k].gain==0);
        for(int k=0;k<2048;k++)assert(block[k]==0);
    }
}

static void installed(const char *root) {
    char directory[1024];
    snprintf(directory,sizeof directory,"%s/NIS",root);
    DIR *dir=opendir(directory);
    assert(dir);
    int files=0,audio=0,supported=0,inferred=0;
    struct dirent *entry;
    while((entry=readdir(dir))) {
        if((strncmp(entry->d_name,"Scene_IntroNis",14) &&
            strncmp(entry->d_name,"Scene_EndingNis",15)) ||
           !strstr(entry->d_name,"_EvtTrk.txt"))continue;
        char path[2048]; long size=0;
        snprintf(path,sizeof path,"%s/%s",directory,entry->d_name);
        unsigned char *text=n2_read_file(path,&size);
        assert(text && size>=0);
        NisEventTrack track;
        nis_events_parse(&track,(const char *)text,(size_t)size);
        free(text); files++;
        for(int i=0;i<track.n;i++) {
            const NisEvent *event=&track.ev[i];
            if(event->kind!=NIS_EV_CAR_AUDIO)continue;
            int tick=(int)(event->frame*2);
            NisSceneCues cues;
            nis_scene_cues_sample(&track,tick,&cues);
            float rpm=0,expected=0,revs=-2,load=-3;
            int known=audio_nis_engine_sample((unsigned)event->pattern,0,&rpm,&expected);
            assert(cues.car[event->car-1].pattern==(unsigned)event->pattern);
            assert(race_scene_engine_sample((unsigned)event->pattern,0,&rpm,&expected));
            assert(race_scene_audio_target(&cues,event->car-1,tick,1,0,&revs,&load));
            {
                assert(fabsf(revs-fminf(1,fmaxf(0,(rpm-1000)/9000)))<1e-6f && load==expected);
                if(known)supported++; else {
                    float fallback_rpm,fallback_load;
                    assert(audio_nis_engine_sample(5,0,&fallback_rpm,&fallback_load));
                    assert(rpm==fallback_rpm && expected==fallback_load); inferred++;
                }
            }
            assert(!race_scene_audio_target(&cues,event->car-1,tick,0,0,&revs,&load));
            assert(!race_scene_audio_target(&cues,event->car-1,tick,1,1,&revs,&load));
            audio++;
        }
    }
    closedir(dir);
    int extra=audio_nis_engine_available(9)?5:0;
    assert(files==30 && audio==143 && supported==138+extra && inferred==5-extra);
    printf("scene audio: %d tracks, %d cues (%d known, %d inferred responses)\n",files,audio,supported,inferred);
}
int main(int argc,char **argv) {
    float rpm=-1,load=-1;
    assert(!race_scene_engine_sample(99,0,&rpm,&load));
    assert(rpm==-1 && load==-1);
    reference_paths();
    extra_curves();
    voices();
    if(argc>1 && argv[1][0])installed(argv[1]);
    if (getenv("OPENUG2_NIS_EXE")) {
        const unsigned patterns[] = {9, 13, 14, 15};
        const float expected_rpm[] = {1577.5f, 6239.75f, 2026.75f, 5615.75f};
        const float expected_load[] = {0.1225f, 0.435f, 0.83f, 1.0f};
        size_t size;
        unsigned char *image = audio_read_reference_image(argc > 1 ? argv[1] : ".", &size);
        assert(audio_nis_engine_load_image(image, size));
        free(image);
        for (unsigned i = 0; i < 4; i++) {
            assert(race_scene_engine_sample(patterns[i], 0, &rpm, &load));
            assert(fabsf(rpm - expected_rpm[i]) < 0.01f);
            assert(fabsf(load - expected_load[i]) < 1e-5f);
        }
        if(argc>1 && argv[1][0])installed(argv[1]);
    }
    puts("race_scene_audio_test: PASS");
    return 0;
}
