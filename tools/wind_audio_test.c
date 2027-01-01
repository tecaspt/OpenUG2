#undef NDEBUG
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "wind_audio.h"

enum { CLIP_FRAMES=2048 };
static WindMix map;

static void curve(TrsCurve *c,float lo,float hi,float first,float last) {
    *c=(TrsCurve){.count=2,.lo=lo,.hi=hi,.scale=1.f/(hi-lo),.value={first,last}};
}
static void make_map(void) {
    memset(&map,0,sizeof map);
    for (int i=0;i<2;i++) {
        map.dry_distance[i]=(OpsMix){.loaded=1,.from_player=1};
        for (int q=0;q<4;q++) { map.dry_distance[i].curve[q]=0;map.dry_distance[i].near_m[q]=0;map.dry_distance[i].far_m[q]=1000; }
    }
}
static int synthetic(WindAudio *a,uint32_t rate,int dry,int wet) {
    memset(a,0,sizeof *a);for(int i=0;i<10;i++)a->clip_index[i]=-1;
    a->rate=rate;a->dry_loaded=dry;a->weather_loaded=wet;
    if (!wind_player_create(&a->player,rate)) return 0;
    for (int k=0;k<3;k++) {
        int16_t *pcm=malloc(CLIP_FRAMES*sizeof *pcm);if(!pcm)return 0;
        for(int i=0;i<CLIP_FRAMES;i++)pcm[i]=(int16_t)(5000+(i*67+k*991)%12000);
        if(!sfx_clip_from_pcm(&a->clip[k],pcm,CLIP_FRAMES,22050))return 0;
        a->sample_id[k]=k;a->clips_used++;
    }
    if(dry) {
        for(int side=0;side<2;side++)for(int j=0;j<3;j++)a->dry.band[side][j]=j;
        for(int i=0;i<3;i++) {
            a->dry.sample[i]=i;a->dry.sample_gain[i]=1;a->dry.trim[i]=1;a->dry.pitch_trim[i]=0;
            curve(&a->dry.gain[i],0,1040,28000,30000);
        }
        curve(&a->dry.pitch,0,1040,4000,5200);curve(&a->dry.wander,0,1,-20,20);
        curve(&a->dry.pan_time,0,1040,400,400);
        a->dry.ramp_ms=40;a->dry.pitch_period_ms=80;a->dry.long_period_ms=120;
        a->dry.pitch_ramp_ms=40;a->dry.pan_period_ms=400;a->dry.pitch_start=0;a->dry.pitch_step=1;
        a->dry.volume[0]=(WindRange){12000,1000};a->dry.volume[1]=(WindRange){14000,1000};
        a->dry.duration[0]=(WindRange){40,20};a->dry.duration[1]=(WindRange){40,20};
        a->dry.pan=(WindRange){-5,10};a->dry.gate=1;
        for(int i=0;i<6;i++)a->clip_index[i]=i%3;
    }
    if(wet) {
        a->wet.sample[0]=0;a->wet.sample[1]=0;a->wet.sample[2]=1;a->wet.sample[3]=1;
        for(int i=0;i<4;i++)a->wet.sample_gain[i]=1;
        curve(&a->wet.pitch,0,1,4100,4300);curve(&a->wet.wander[0],0,1,-30,30);
        curve(&a->wet.wander[1],0,1,25,-25);curve(&a->wet.primary,0,32767,18000,26000);
        curve(&a->wet.secondary,0,32767,18000,24000);
        a->wet.gate=1;a->wet.pan_base=22000;a->wet.pan_limit=60000;a->wet.pan_turn=65535;
        a->wet.sine_ms=150;a->wet.sine_width=50;a->wet.triangle_ms=180;a->wet.triangle_width=200;
        a->wet.pulse_ms[0]=80;a->wet.pulse_ms[1]=120;
        a->wet.pitch_ramp_ms[0]=40;a->wet.pitch_ramp_ms[1]=40;
        a->wet.pitch_start[0]=0;a->wet.pitch_start[1]=1;a->wet.pitch_steps[0]=2;a->wet.pitch_steps[1]=2;
        a->wet.pitch_step[0]=1;a->wet.pitch_step[1]=-1;a->wet.volume=(WindRange){12000,1000};
        a->wet.duration=(WindRange){40,20};
        for(int i=0;i<4;i++)a->clip_index[6+i]=a->wet.sample[i];
    }
    return 1;
}
static void render(WindAudio *a,float speed,float *out,int frames,int channels) {
    wind_audio_render(a,&map,speed,0,1,WIND_OPEN,out,frames,channels,.8f);
}
static void wrapper_checks(void) {
    WindAudio a;assert(synthetic(&a,44100,1,1));float sentinel[20];
    for(int i=0;i<20;i++)sentinel[i]=900.f+i;
    uint64_t phase=a.phase;int started=a.clock_started;uint32_t random=a.control.random;
    wind_audio_render(&a,NULL,20,0,0,WIND_OPEN,sentinel+4,4,2,1);
    assert(a.phase==phase && a.clock_started==started && a.control.random==random);
    wind_audio_render(&a,&map,20,0,0,WIND_OPEN,sentinel+4,4,3,1);
    for(int i=0;i<20;i++)assert(sentinel[i]==900.f+i);
    assert(a.phase==phase && a.clock_started==started);
    wind_audio_destroy(&a);
}
static void compare_partition(uint32_t rate) {
    int frames=(int)(rate/4+137);WindAudio whole,split;
    assert(synthetic(&whole,rate,1,1) && synthetic(&split,rate,1,1));
    float *a=calloc((size_t)frames*2,sizeof *a),*b=calloc((size_t)frames*2,sizeof *b);assert(a&&b);
    render(&whole,20,a,frames,2);
    static const int part[]={1,17,257,997,31,503};int offset=0,k=0;
    while(offset<frames) { int n=part[k++%6];if(n>frames-offset)n=frames-offset;render(&split,20,b+2*offset,n,2);offset+=n; }
    assert(!memcmp(a,b,(size_t)frames*2*sizeof *a));
    assert(whole.phase==split.phase && whole.phase==((uint64_t)frames*50-1)%rate+1);
    assert(whole.control.random==split.control.random);
    free(a);free(b);wind_audio_destroy(&whole);wind_audio_destroy(&split);
}
static void audio_math_checks(void) {
    WindAudio stereo,mono;int frames=9000;float *s=calloc((size_t)frames*2,sizeof *s),*m=calloc(frames,sizeof *m);
    assert(s&&m&&synthetic(&stereo,44100,1,1)&&synthetic(&mono,44100,1,1));
    render(&stereo,20,s,frames,2);render(&mono,20,m,frames,1);
    int difference=0;
    for(int i=0;i<frames;i++) { if(fabsf(s[2*i]-s[2*i+1])>.1f)difference=1;assert(fabsf(m[i]-(s[2*i]+s[2*i+1])*.5f)<.02f); }
    assert(difference);
    free(s);free(m);wind_audio_destroy(&stereo);wind_audio_destroy(&mono);
}
static void reset_replay_checks(void) {
    WindAudio a,b,clean;const int n=5000;float *first=calloc((size_t)n*2,sizeof *first),*again=calloc((size_t)n*2,sizeof *again);
    assert(first&&again&&synthetic(&a,22051,1,1)&&synthetic(&b,22051,1,1));
    render(&a,18,first,n,2);render(&b,18,again,n,2);
    assert(!memcmp(first,again,(size_t)n*2*sizeof *first));
    wind_audio_reset(&a);wind_audio_reset(&b);memset(first,0,(size_t)n*2*sizeof *first);memset(again,0,(size_t)n*2*sizeof *again);
    render(&a,18,first,n,2);render(&b,18,again,n,2);
    assert(!memcmp(first,again,(size_t)n*2*sizeof *first));
    uint64_t live_phase=a.phase;uint32_t live_random=a.control.random;
    WindAudio replay=a;assert(wind_audio_replay(&replay,22051));
    assert(synthetic(&clean,22051,1,1));float replay_out[14000]={0},clean_out[14000]={0};
    render(&replay,18,replay_out,7000,2);render(&clean,18,clean_out,7000,2);
    assert(!memcmp(replay_out,clean_out,sizeof replay_out));
    int audible=0;for(int i=0;i<14000;i++)if(replay_out[i]!=0)audible=1;assert(audible);
    wind_audio_replay_end(&replay);
    assert(a.phase==live_phase && a.control.random==live_random);
    float next_a[600]={0},next_b[600]={0};render(&a,18,next_a,300,2);render(&b,18,next_b,300,2);
    assert(!memcmp(next_a,next_b,sizeof next_a));
    wind_audio_destroy(&replay);wind_audio_destroy(&clean);wind_audio_destroy(&a);wind_audio_destroy(&b);free(first);free(again);
}
static void partial_checks(void) {
    for(int mode=0;mode<2;mode++) {
        WindAudio a;assert(synthetic(&a,44100,mode==0,mode==1));float out[8192]={0};
        render(&a,20,out,4096,2);int audible=0;for(int i=0;i<8192;i++)if(out[i]!=0)audible=1;
        assert(audible);wind_audio_destroy(&a);
    }
    WindAudio empty={0};assert(wind_player_create(&empty.player,44100));empty.rate=44100;
    for(int i=0;i<10;i++)empty.clip_index[i]=-1;
    float out[256];for(int i=0;i<256;i++)out[i]=321.f;
    wind_audio_render(&empty,&map,20,0,0,WIND_OPEN,out,128,2,1.f);
    for(int i=0;i<256;i++)assert(out[i]==321.f);
    wind_audio_destroy(&empty);
    SfxBank no_bank={0};WindAudio failed;memset(&failed,0x5a,sizeof failed);
    assert(!wind_audio_create(&failed,&no_bank,44100));assert(!failed.rate && !failed.dry_loaded && !failed.weather_loaded);
}
static void installed_checks(const char *root) {
    char path[1024];int n=snprintf(path,sizeof path,"%s/SOUND/IG_GLOBAL/WIND_00_MB.abk",root);
    assert(n>0 && (size_t)n<sizeof path);SfxBank bank={0};assert(sfx_bank_open_file(&bank,path));
    WindAudio a,b;assert(wind_audio_create(&a,&bank,44100) && wind_audio_create(&b,&bank,44100));
    assert(a.dry_loaded && a.weather_loaded && a.clips_used==4);
    for(int i=0;i<10;i++) {
        assert(a.clip_index[i]>=0);
        assert(a.clip_index[i]<a.clips_used);
        for(int j=0;j<i;j++)if(a.sample_id[a.clip_index[i]]==a.sample_id[a.clip_index[j]])assert(a.clip_index[i]==a.clip_index[j]);
    }
    sfx_bank_close(&bank);
    WindMix installed_map=map;
    n=snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",root);assert(n>0&&(size_t)n<sizeof path);
    FILE *fp=fopen(path,"rb");assert(fp&&!fseek(fp,0,SEEK_END));long len=ftell(fp);
    assert(len>0&&!fseek(fp,0,SEEK_SET));unsigned char *bytes=malloc((size_t)len);assert(bytes&&fread(bytes,1,(size_t)len,fp)==(size_t)len);fclose(fp);
    assert(wind_mix_parse(bytes,(size_t)len,&installed_map));free(bytes);
    int frames=88200;float *stereo=calloc((size_t)frames*2,sizeof *stereo),*first=calloc((size_t)frames*2,sizeof *first),*mono=calloc(frames,sizeof *mono);assert(stereo&&first&&mono);
    wind_audio_render(&a,&installed_map,40,2,1,WIND_OPEN,stereo,frames,2,.8f);
    int diff=0;for(int i=0;i<frames;i++)if(fabsf(stereo[2*i]-stereo[2*i+1])>.1f)diff=1;assert(diff);
    memcpy(first,stereo,(size_t)frames*2*sizeof *first);memset(stereo,0,(size_t)frames*2*sizeof *stereo);
    wind_audio_reset(&a);wind_audio_render(&a,&installed_map,40,2,1,WIND_OPEN,stereo,frames,2,.8f);
    assert(!memcmp(first,stereo,(size_t)frames*2*sizeof *first));
    wind_audio_render(&b,&installed_map,40,2,1,WIND_OPEN,mono,frames,1,.8f);
    for(int i=0;i<frames;i++)assert(fabsf(mono[i]-(stereo[2*i]+stereo[2*i+1])*.5f)<.02f);
    wind_audio_destroy(&a);wind_audio_destroy(&b);free(stereo);free(first);free(mono);
}
int main(void) {
    make_map();wrapper_checks();partial_checks();audio_math_checks();reset_replay_checks();
    compare_partition(11025);compare_partition(22051);compare_partition(44100);
    const char *root=getenv("OPENUG2_DATA");if(root&&*root)installed_checks(root);
    puts("wind audio tests passed");return 0;
}
