/* Offline production callback comparisons. No device or game is started. */
#ifndef DRIVING_AUDIO_SOURCE
#define DRIVING_AUDIO_SOURCE "../src/audio.c"
#endif
#ifndef DRIVING_GAME_SOURCE
#define DRIVING_GAME_SOURCE "../src/sfx_game.c"
#endif
#include DRIVING_AUDIO_SOURCE
#include DRIVING_GAME_SOURCE
#include "audio_capture_mono.h"

enum { CAP_NOS, CAP_ROAD, CAP_TURBO, CAP_RELEASE };
typedef struct { const char *name; int kind, value, variant, phase; } Capture;
static const Capture cases[] = {
    {"nitrous-low-start",CAP_NOS,0,0,0}, {"nitrous-low-held",CAP_NOS,0,0,1},
    {"nitrous-low-end",CAP_NOS,0,0,2}, {"nitrous-high-start",CAP_NOS,0,1,0},
    {"nitrous-high-held",CAP_NOS,0,1,1}, {"nitrous-high-end",CAP_NOS,0,1,2},
    {"road-asphalt",CAP_ROAD,1,0,0}, {"road-wet",CAP_ROAD,2,0,0},
    {"road-dirt",CAP_ROAD,8,0,0}, {"road-gravel",CAP_ROAD,9,0,0},
    {"road-rough",CAP_ROAD,10,0,0}, {"road-cobble",CAP_ROAD,11,0,0},
    {"road-stairs",CAP_ROAD,12,0,0}, {"road-puddle",CAP_ROAD,13,0,0},
    {"road-deepwater",CAP_ROAD,14,0,0}, {"road-grass",CAP_ROAD,15,0,0},
    {"road-sidewalk",CAP_ROAD,16,0,0}, {"road-wood",CAP_ROAD,17,0,0},
    {"road-metal-grate",CAP_ROAD,25,0,0}, {"road-metal",CAP_ROAD,26,0,0},
    {"turbo-unfitted-spool",CAP_TURBO,0,0,0}, {"turbo-fitted-spool",CAP_TURBO,1,0,0},
    {"turbo-unfitted-release",CAP_RELEASE,0,0,0}, {"turbo-fitted-release",CAP_RELEASE,1,0,0}
};
static void cap_u16(FILE *f,unsigned x) {
    unsigned char b[2]={(unsigned char)x,(unsigned char)(x>>8)};fwrite(b,1,2,f);
}
static void cap_u32(FILE *f,unsigned x) { cap_u16(f,x);cap_u16(f,x>>16); }
static void cap_header(FILE *f,unsigned frames) {
    fwrite("RIFF",1,4,f);cap_u32(f,36+frames*2);fwrite("WAVEfmt ",1,8,f);
    cap_u32(f,16);cap_u16(f,1);cap_u16(f,1);cap_u32(f,44100);cap_u32(f,88200);
    cap_u16(f,2);cap_u16(f,16);fwrite("data",1,4,f);cap_u32(f,frames*2);
}
static void cap_reset(const char *root,const Capture *c) {
    static int16_t zero;
    sfg_destroy(g_sfx_game);g_sfx_game=NULL;
    memset(&g_engine,0,sizeof g_engine);memset(&g_aux,0,sizeof g_aux);
    memset(&road_audio,0,sizeof road_audio);g_rng=22222;
    g_hit=g_skid=g_skid2=g_scrape=g_road_vol=g_road_mps=0;
    g_sfx_gear=0;g_sfx_master=g_tire_gain=1;
    g_engine.current_rpm=g_engine.target_rpm=6000;g_engine.current_load=g_engine.load=1;
    g_engine.sample_mode=1;g_engine.master_volume=c->kind>=CAP_TURBO?1:0;
    AudioSampleBand empty={.samples=&zero,.sample_count=1,.srate=44100};
    g_engine.idle_band=empty;
    for(int k=0;k<3;k++)g_engine.accel_bands[k]=g_engine.decel_bands[k]=empty;
    if(c->kind<CAP_TURBO)g_sfx_game=sfg_create_builtin(root,44100);
#ifndef DRIVING_BEFORE
    g_road_surface_valid=c->kind==CAP_ROAD;g_road_surface[0]=g_road_surface[1]=c->value;
    g_turbo_present=c->value;g_nitrous_active=0;g_nitrous_variant=c->variant;
#endif
    if(c->kind==CAP_ROAD) { g_road_mps=30;g_road_vol=.35f*road_noise_level(g_road_mps); }
}
int main(int argc,char **argv) {
    if(argc!=4)return 2; /* root, existing output directory, before|now */
    audio_mix_levels_load(argv[1]);
    char path[1024];
    if(snprintf(path,sizeof path,"%s/%s-levels.csv",argv[2],argv[3])>=(int)sizeof path)return 2;
    FILE *csv=fopen(path,"w");if(!csv)return 3;
    fprintf(csv,"sound,version,frames,rms_s16,peak_s16,rms_dbfs,clipped\n");
    for(unsigned k=0;k<sizeof cases/sizeof cases[0];k++) {
        const Capture *c=&cases[k];cap_reset(argv[1],c);
        if(c->kind<CAP_TURBO && !g_sfx_game)return 4;
        int16_t block[1024];unsigned warm=c->kind==CAP_NOS && c->phase?3*44100:44100;
#ifndef DRIVING_BEFORE
        if(c->kind==CAP_NOS && c->phase)g_nitrous_active=1;
#endif
        for(unsigned pos=0;pos<warm;) {
            unsigned n=warm-pos<1024?warm-pos:1024;
            audio_cb(NULL,(Uint8 *)block,(int)n*2);pos+=n;
        }
#ifndef DRIVING_BEFORE
        if(c->kind==CAP_NOS)g_nitrous_active=c->phase!=2;
#endif
        if(c->kind==CAP_RELEASE)g_engine.load=.1f;
        if(snprintf(path,sizeof path,"%s/%s-%s.wav",argv[2],argv[3],c->name)>=(int)sizeof path)return 2;
        FILE *f=fopen(path,"wb");if(!f)return 3;
        unsigned frames=2*44100,peak=0,clipped=0;double energy=0;cap_header(f,frames);
        for(unsigned pos=0;pos<frames;) {
            unsigned n=frames-pos<1024?frames-pos:1024;audio_cb(NULL,(Uint8 *)block,(int)n*2);
            for(unsigned i=0;i<n;i++) {
                int x=block[i];unsigned a=(unsigned)(x<0?-x:x);if(a>peak)peak=a;
                clipped+=x==32767 || x==-32768;energy+=(double)x*x;cap_u16(f,(uint16_t)x);
            }
            pos+=n;
        }
        int bad=ferror(f);if(fclose(f)||bad)return 3;
        double rms=sqrt(energy/frames);
        fprintf(csv,"%s,%s,%u,%.6f,%u,%.6f,%u\n",c->name,argv[3],frames,rms,peak,
                rms>0?20*log10(rms/32768.0):-INFINITY,clipped);
    }
    sfg_destroy(g_sfx_game);g_sfx_game=NULL;return fclose(csv)?3:0;
}
