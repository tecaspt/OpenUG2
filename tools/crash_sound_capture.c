/* Controlled offline callback fixtures, not a game or retail execution capture.
   "before" reproduces the previous generic-car / wall-object dispatch. */
#include "../src/audio.c"
#include "../src/sfx_game.c"
#include "audio_capture_mono.h"
#include <errno.h>
#include <sys/stat.h>

static void u16(FILE *f,unsigned v) { fputc(v&255,f);fputc((v>>8)&255,f); }
static void u32(FILE *f,unsigned v) { u16(f,v);u16(f,v>>16); }
static const char *builtin_root,*material_name;
static FILE *comparison;
static double capture_db;
static int capture_event,capture_exact;
static uint32_t capture_material_hash(const char *s) {
    uint32_t hash=0xffffffffu;
    for (;s && *s;s++) hash=hash*33u+(unsigned char)*s;
    return hash;
}
static int render(const char *root,const char *dir,const char *name,int cls,int material,int mode,int after) {
    /* mode: 0 vehicle, 1 world/object, 2 landing, 3 scrape. */
    g_sfx_game=after==2?sfg_create_builtin(root,44100):sfg_create(root,44100);
    if (!g_sfx_game || !(sfg_groups(g_sfx_game)&SFG_HAS_IMPACT)) return 0;
    if (after==2 && material_name) material=sfg_material_index(g_sfx_game,capture_material_hash(material_name));
    if (!after) g_sfx_game->have_scrape=0;
    g_engine.master_volume=0;g_sfx_master=1;g_road_vol=g_skid=g_skid2=g_hit=0;
    g_sfx_gear=0;g_rng=22222;g_mix_guard=1;
    memset(&road_audio,0,sizeof road_audio);memset(&g_aux,0,sizeof g_aux);
    audio_contacts_reset(0);audio_tick_impact();
    char path[2048];
    if (snprintf(path,sizeof path,"%s/%s-%s.wav",dir,name,after==2?"builtin":after?"after":"before")>=(int)sizeof path) return 0;
    FILE *f=fopen(path,"wb");if (!f) return 0;
    const unsigned frames=240*735,bytes=frames*2;
    fwrite("RIFF",1,4,f);u32(f,bytes+36);fwrite("WAVEfmt ",1,8,f);u32(f,16);
    u16(f,1);u16(f,1);u32(f,44100);u32(f,88200);u16(f,2);u16(f,16);
    fwrite("data",1,4,f);u32(f,bytes);
    AudioContact c={.key=1,.contact_class=cls,.material=material,
        .momentum=mode==3?0:28,.tangent_mps=mode==3?12:0,.fallback_hit=.45f};
    int ok=1;double energy=0;
    for (int tick=0;tick<240;tick++) {
        if (after) audio_contacts(0,&c,tick<60?1:0,1.0f/60);
        else {
            if (mode==0 && tick<60) g_hit=.45f;
            if (mode==1 && tick==0) {
                if (sfg_routing_loaded(g_sfx_game)) ok=sfg_collision(g_sfx_game,cls==5?5:4,28);
                else g_hit=.45f;
            }
            g_scrape=mode==3 && cls>=4 && tick<60?.06f:0;
        }
        int16_t pcm[735];audio_cb(NULL,(Uint8 *)pcm,sizeof pcm);
        /* Explicit little endian makes the WAV portable across host byte order. */
        for (int i=0;i<735;i++) { u16(f,(uint16_t)pcm[i]);energy+=(double)pcm[i]*pcm[i]; }
    }
    if (ferror(f)) ok=0;
    if (fclose(f)) ok=0;
    capture_event=after?(mode==3?-2:sfg_collision_select(g_sfx_game,cls,material,28,0)):
        (mode==1 && sfg_routing_loaded(g_sfx_game)?sfg_collision_select(g_sfx_game,cls==5?5:4,0,28,0):-1);
    capture_exact=sfg_routing_loaded(g_sfx_game);
    capture_db=energy>0?10*log10(energy/frames/(32768.0*32768.0)):-INFINITY;
    fprintf(stderr,"%s rules=%s event=%d RMS=%.3f dBFS\n",path,sfg_rules_name(g_sfx_game),capture_event,capture_db);
    sfg_destroy(g_sfx_game);g_sfx_game=NULL;
    return ok;
}
static int pair(const char *root,const char *dir,const char *name,int cls,int material,int mode) {
    if (!render(root,dir,name,cls,material,mode,0) || !render(root,dir,name,cls,material,mode,1)) return 0;
    int exact=capture_exact,event=capture_event;double db=capture_db;
    if (!render(builtin_root,dir,name,cls,material,mode,2)) return 0;
    fprintf(comparison,"%s,%s,%d,%d,%s,%.3f,%.3f,%.3f\n",name,exact?"exact":"built-in",
        event,capture_event,event==capture_event?"yes":"no",db,capture_db,capture_db-db);
    return 1;
}
int main(int argc,char **argv) {
    if (argc<3 || argc>4) { fprintf(stderr,"usage: %s DATA_ROOT OUTPUT_DIRECTORY [EXACT_REFERENCE_ROOT]\n",argv[0]);return 2; }
    if (mkdir(argv[2],0777) && errno!=EEXIST) return 2;
    builtin_root=argv[1];const char *reference=argc==4?argv[3]:argv[1];
    char csv[2048];if (snprintf(csv,sizeof csv,"%s/comparison.csv",argv[2])>=(int)sizeof csv) return 2;
    comparison=fopen(csv,"w");if (!comparison) return 2;
    fputs("kind,reference_rules,reference_event,builtin_event,same_event,reference_dbfs,builtin_dbfs,delta_db\n",comparison);
    SfxGame *g=sfg_create(reference,44100);
    if (!g) {
        fprintf(stderr,"Installed sound banks are required.\n");
        sfg_destroy(g);fclose(comparison);return 3;
    }
    int end=sfg_vehicle_class(g,1,1,-1),side=sfg_vehicle_class(g,1,0,0);
    int landing=sfg_world_class(g,1,0,1),wall=sfg_world_class(g,0,1,1);
    int ok=pair(reference,argv[2],"racer-end",end,-1,0) &&
        pair(reference,argv[2],"racer-side",side,-1,0) &&
        pair(reference,argv[2],"traffic-end",end,-1,0) &&
        pair(reference,argv[2],"traffic-side",side,-1,0) &&
        pair(reference,argv[2],"landing",landing,-1,2) &&
        pair(reference,argv[2],"solid-wall",wall,-1,1) &&
        pair(reference,argv[2],"solid-wall-side",sfg_world_class(g,0,0,1),-1,1) &&
        pair(reference,argv[2],"wall-scrape",wall,-1,3) &&
        pair(reference,argv[2],"car-scrape",side,-1,3);
    /* Resolve each named scenario independently in both rule dictionaries. */
    static const char *names[]={"cone","metal-sign","bin","fence","glass"};
    static const char *materials[]={"TRAFFIC_CONE","ROAD_SIGN_METAL","TRASHCAN","METAL_FENCE","GLASS"};
    for (int m=0;m<5 && ok;m++) {
        material_name=materials[m];
        ok=pair(reference,argv[2],names[m],7,sfg_material_index(g,capture_material_hash(material_name)),1);
    }
    if (ferror(comparison)) ok=0;
    if (fclose(comparison)) ok=0;
    sfg_destroy(g);return ok?0:4;
}
