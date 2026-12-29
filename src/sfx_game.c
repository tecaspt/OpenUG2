/* sfx_game.c -- see sfx_game.h. */
#include "sfx_game.h"
#include "sfx_play.h"
#include "pe_image.h"
#include "traffic_sound.h"
#include "mix_levels.h"
#include "road_sound.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Bank choices: paths [data] (sfx_groups.h, all decode), sample meanings [inferred] from length and loop shape. */
#define SFG_BANK_IMPACT "SOUND/IG_GLOBAL/MB_Stich_Collision.abk"   /* 94 one-shots, 0.03..1.5 s */
#define SFG_BANK_SKID   "SOUND/SKIDS/SKID_PAV_MB.abk"              /* 5 loops (start rms == end rms) */
#define SFG_BANK_ROAD   "SOUND/IG_GLOBAL/ROADNOISE_00_MB.abk"      /* loops 0,1,4,5,6; one-shot bumps 7..13 */
#define SFG_BANK_SCRAPE "SOUND/IG_GLOBAL/FX_Misc_MB.abk"
#define SFG_SKID_LOOP   0      /* [inferred] plain pavement slide */
#define SFG_ROAD_LOOP   4      /* [inferred] the quietest steady loop = smooth asphalt */
#define SFG_SHIFT_UP    0      /* [inferred] */
#define SFG_SHIFT_DOWN  1      /* [inferred] */
#define SFG_LIGHT_S     0.20f  /* impact clips shorter than this are light knocks */
#define SFG_HEAVY_S     0.45f  /* longer than this are heavy crashes */
#define SFG_HIT_FULL    0.45f  /* game hit value treated as the hardest crash (audio_wall_contact caps at .45) */
#define SFG_SKID_FULL   0.35f  /* main.c caps g_skid at .35 */
#define SFG_ROAD_FULL   0.35f  /* g_road_vol = road_noise_level * .35 */
#define SFG_ROAD_TOP    78.0f  /* m/s (175 mph): the road pitch control is linear up to here (0x4735e0) */
#define SFG_PAN         0.707f /* centred voice, as for the engine */
#define SFG_IMPACT_GAP  0.08f  /* seconds between two impact one-shots */
#define SFG_MAX_IMPACTS 128

#define SFG_EVENTS 289
#define SFG_PENDING 96
#define SFG_PAIRS 128

typedef struct { float lifetime, scrape_full; } SfgRouting;
typedef struct { uint64_t key; float age; int used; } SfgPair;
typedef struct {
    uint32_t elapsed, ramp_elapsed, period, ramp;
    float from, target;
    uint8_t bag[10], remaining;
} SfgWander;

typedef struct SfgPending {
    uint32_t frames;
    float gain, pitch;
    uint8_t sample, used;
} SfgPending;

typedef struct {
    SfxClip up, down;
    int loaded;
} SfgShift;

typedef struct {
    SfxBank bank;
    SfxClip clip[4];
    float sample_gain[4];
    float gain[3], pitch_base, pitch_target, pitch_offset;
    unsigned envelope_ms, pitch_ms, delay_ms;
    int loaded;
} SfgNitrous;

/* The two graph nodes select five data-defined recordings and nine curves. */
typedef struct {
    SfxClip clip[5];
    float sample_gain[5], blend_scale;
    TrsCurve curve[9];
    int loaded;
} SfgTurbo;

enum { TC_SPOOL_RPM_GAIN, TC_PRESSURE_PITCH, TC_PRESSURE_GAIN, TC_INPUT_GAIN,
       TC_STATE_GAIN, TC_RELEASE_JITTER, TC_RELEASE_PITCH, TC_SPOOL_PITCH, TC_BLEND };

struct SfxGame {
    SfxPlayer *mix;
    struct SfxGame *present;
    uint32_t rate;
    SfxBank bimpact, bskid, broad, bscrape;
    int have_impact, have_skid, have_road, have_shift, have_scrape;
    SfxClip impact[SFG_MAX_IMPACTS]; int nimpact;
    float impact_gain[SFG_MAX_IMPACTS];
    int light[SFG_MAX_IMPACTS], nlight, medium[SFG_MAX_IMPACTS], nmedium, heavy[SFG_MAX_IMPACTS], nheavy;
    SfxClip skid, road, scrape;
    SfgShift shift[SHIFT_COUNT];
    RoadSound road_map;
    SfxClip road_clips[ROAD_SOUND_LOOPS];
    int have_road_map, vroad_side[2], road_side_index[2];
    SfgNitrous nos[2];
    SfgTurbo turbo[TURBO_COUNT];
    int turbo_voice[2], turbo_release[4], turbo_bank, turbo_on;
    float turbo_hiload, turbo_previous_pressure;
    float nos_bus;
    int nos_on, nos_bank, nos_voice[2], nos_fading, nos_dirty;
    uint64_t nos_elapsed, nos_release_elapsed;
    TrsCurve scrape_volume, scrape_pitch, scrape_wander_pitch, scrape_wander_gain;
    SfgWander wander_pitch, wander_gain;
    float scrape_static_gain;
    uint32_t scrape_seed;
    TysBank tyre_bank[TYS_BANKS]; SfxClip tyre_clip[TYS_BANKS][TYS_SAMPLES];
    TysSide tyre_side[2][2]; int vtyre[2][2][TYS_LAYERS], tyre_quiet[2][2][TYS_LAYERS], tyre_playing[2];
    int vskid[2], vroad, vscrape, last_gear, skid_quiet[2];
    uint32_t since_impact, seed;
    SfgEvent event[SFG_EVENTS];
    SfgPending pending[SFG_PENDING];
    unsigned variant[9];
    SfgRouting routing;
    int builtin, builtin_event[2][4][4];
    SfgPair pair[SFG_PAIRS];
    int have_events;
};

int sfg_replay(SfxGame *g, int mode) {
    if (!g) return 1;
    if (mode == 1 && !g->present) {
        SfxGame *save = malloc(sizeof *save);
        SfxPlayer *mix = sfx_player_create(g->rate);
        if (!save || !mix) { free(save); sfx_player_destroy(mix); return 0; }
        *save = *g; g->present = save; g->mix = mix;
    }
    if (mode && g->present) {
        sfx_stop_all(g->mix); g->vskid[0] = g->vskid[1] = g->vroad = g->vscrape = g->last_gear = 0;
        g->skid_quiet[0] = g->skid_quiet[1] = 0; g->since_impact = g->rate;
        memset(g->vtyre, 0, sizeof g->vtyre); memset(g->tyre_quiet, 0, sizeof g->tyre_quiet); memset(g->tyre_side, 0, sizeof g->tyre_side);
        g->vroad_side[0]=g->vroad_side[1]=0;
        g->road_side_index[0]=g->road_side_index[1]=-1;
        g->nos_on=g->nos_fading=g->nos_dirty=g->nos_voice[0]=g->nos_voice[1]=0;
        g->nos_elapsed=g->nos_release_elapsed=0;
        g->turbo_voice[0]=g->turbo_voice[1]=g->turbo_on=0;
        memset(g->turbo_release,0,sizeof g->turbo_release);
        g->turbo_hiload=g->turbo_previous_pressure=0;
        memset(g->pending, 0, sizeof g->pending);
        memset(g->pair, 0, sizeof g->pair);
        g->wander_pitch.elapsed=g->wander_pitch.ramp_elapsed=g->wander_pitch.remaining=0;
        g->wander_gain.elapsed=g->wander_gain.ramp_elapsed=g->wander_gain.remaining=0;
        g->scrape_seed=0x638d672fu;
    }
    if (!mode && g->present) {
        SfxGame *save = g->present;
        sfx_player_destroy(g->mix); *g = *save; free(save);
    }
    return 1;
}

static int open_bank(SfxBank *b, const char *root, const char *rel)
{
    char path[1024];
    if (snprintf(path, sizeof path, "%s/%s", root, rel) >= (int)sizeof path) return 0;
    if (!sfx_bank_open_file(b, path)) { fprintf(stderr, "sfx: %s unavailable\n", rel); return 0; }
    return 1;
}

/* The module lists its four player nodes and each node points at an authored
 * selector list. No code embedded in the bank is executed. */
static int nitrous_parse(SfgNitrous *v)
{
    const unsigned char *d=v->bank.file; size_t n=v->bank.file_len;
    if (!d || n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t module=pe_u32(d+0x1c);
    if (module>n || n-module<0x4c || d[module+0x24]!=4) return 0;
    size_t t=pe_u32(d+module+0x2c);
    if (t>n || n-t<0x2d8+0x1c) return 0;
    int ids[4];
    for (int i=0;i<4;i++) {
        uint32_t off=pe_u32(d+module+0x3c+i*4);
        if (off>n-t || n-t-off<0x1c) return 0;
        size_t node=t+off, list=pe_u32(d+node+4);
        unsigned selector=pe_u32(d+node+0x14);
        if (list>n || n-list<4) return 0;
        unsigned count=pe_u32(d+list);
        if (!count || count>128 || selector>=count || count>(n-list-4)/12) return 0;
        const unsigned char *entry=d+list+4+selector*12;
        uint32_t id=pe_u32(entry+4);
        if (pe_u32(entry)!=0xff00 || pe_u32(entry+8) || !id || id>(unsigned)v->bank.count) return 0;
        ids[i]=(int)id-1;
    }
    const unsigned goff[3]={0x54,0x60,0x1b8};
    for (int i=0;i<3;i++) {
        uint32_t bits=pe_u32(d+t+goff[i]);float f;memcpy(&f,&bits,4);
        v->gain[i]=f*(float)pe_u32(d+t+goff[i]+4);
        if (!isfinite(v->gain[i]) || v->gain[i]<0 || v->gain[i]>1) return 0;
    }
    v->envelope_ms=pe_u32(d+t+0x1a0);v->pitch_ms=pe_u32(d+t+0xfc);
    v->pitch_target=(float)pe_u32(d+t+0x104)/4096.0f;
    v->pitch_base=(float)pe_u32(d+t+0x108)/4096.0f;
    v->pitch_offset=(float)(int32_t)pe_u32(d+t+0x2d4)/4096.0f;
    size_t delay=t+0x254; unsigned rel=d[delay]|(unsigned)d[delay+1]<<8;
    if (rel>n-delay || n-delay-rel<8) return 0;
    v->delay_ms=pe_u32(d+delay+rel+4);
    if (!v->envelope_ms || v->envelope_ms>10000 || !v->pitch_ms || v->pitch_ms>60000 || v->delay_ms>10000 ||
        v->pitch_base<=0 || v->pitch_base>4 || v->pitch_target>4 || v->pitch_offset < -4 || v->pitch_offset>4) return 0;
    for (int i=0;i<4;i++) {
        v->sample_gain[i]=fminf(1.0f,(float)v->bank.samples[ids[i]].sample_volume/127.0f);
        if (!sfx_clip_from_bank(&v->clip[i],&v->bank,ids[i])) return 0;
    }
    v->loaded=1;return 1;
}

/* No executable data is consulted: graph pointers, selectors, curves and sample
 * metadata come from the installed bank. The first SML1 bank has a reordered
 * callback/template; its node layout distinguishes the two observed schemas. */
static int turbo_parse(SfgTurbo *v, const SfxBank *bank)
{
    const unsigned char *d=bank->file; size_t n=bank->file_len;
    if (!d || n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t module=pe_u32(d+0x1c), refs=pe_u32(d+0x34);
    if (module>n || n-module<0x44 || d[module+0x24]!=2 ||
        refs>n || n-refs<48 || pe_u32(d+refs)!=11) return 0;
    size_t t=pe_u32(d+module+0x2c), node[2], dest[11];
    if (t>n) return 0;
    for (int i=0;i<2;i++) {
        size_t off=pe_u32(d+module+0x3c+4*i);
        if (off>n-t || n-t-off<0x1c) return 0;
        node[i]=t+off;
    }
    for (int i=0;i<11;i++) {
        size_t slot=pe_u32(d+refs+4+4*i);
        if (slot>n || n-slot<4) return 0;
        dest[i]=pe_u32(d+slot);
    }
    int reordered=pe_u32(d+module+0x3c)==0x280;
    if ((!reordered && pe_u32(d+module+0x3c)!=0x274) || pe_u32(d+module+0x40)!=0x300) return 0;
    for (int role=0;role<9;role++) {
        int ref=role;
        if (reordered) {
            switch (role) {
            case TC_SPOOL_RPM_GAIN: ref=8; break;
            case TC_PRESSURE_PITCH: ref=6; break;
            case TC_PRESSURE_GAIN: ref=7; break;
            case TC_INPUT_GAIN: ref=5; break;
            case TC_STATE_GAIN: ref=0; break;
            case TC_RELEASE_JITTER: ref=1; break;
            case TC_RELEASE_PITCH: ref=2; break;
            case TC_SPOOL_PITCH: ref=3; break;
            case TC_BLEND: ref=4; break;
            }
        }
        if (!trs_curve_parse(d,n,dest[ref],&v->curve[role])) return 0;
    }
    size_t off=reordered?0x148:0x23c;
    if (off>n-t || n-t-off<12) return 0;
    uint32_t bits=pe_u32(d+t+off); float scale; memcpy(&scale,&bits,4);
    v->blend_scale=scale*(float)pe_u32(d+t+off+8);
    if (!isfinite(v->blend_scale) || v->blend_scale<=0 || v->blend_scale>10) return 0;
    if (pe_u32(d+node[0]+4)!=dest[9] || pe_u32(d+node[1]+4)!=dest[10] ||
        pe_u32(d+node[1]+0x14)!=4) return 0;
    size_t list=dest[9];
    if (list>n || n-list<4+5*12 || pe_u32(d+list)!=5 || dest[10]!=list) return 0;
    for (int i=0;i<5;i++) {
        const unsigned char *entry=d+list+4+12*i;
        unsigned id=pe_u32(entry+4);
        if (pe_u32(entry)!=0xff00 || pe_u32(entry+8) || !id || id>(unsigned)bank->count) return 0;
        v->sample_gain[i]=fminf(1,bank->samples[id-1].sample_volume/127.0f);
        if (!sfx_clip_from_bank(&v->clip[i],bank,(int)id-1)) return 0;
    }
    v->loaded=1;
    return 1;
}

static int nitrous_mix_parse(const unsigned char *d,size_t n,float *gain)
{
    float engine,output;
    if (!d || n<0x18 || !mix_output_db(d,n,1,0,&engine) || !mix_output_db(d,n,1,4,&output)) return 0;
    size_t base=pe_u32(d+0x14);
    if (base>n || n-base<24) return 0;
    size_t at=pe_u32(d+base+20);
    if (at>n-base) return 0;
    size_t pos=base+at;
    while (pos<=n && n-pos>=4) {
        uint32_t rec=pe_u32(d+pos),count=rec&15u;
        if (rec>>28!=0xe || (rec>>16&255)!=1 || count>(n-pos-4)/4) return 0;
        if ((rec>>8&15)==4) {
            for (unsigned i=0;i<count;i++) {
                uint32_t slot=pe_u32(d+pos+4+i*4);
                if (slot>>28!=0xe) return 0;
                if ((slot>>16&255)==0) {
                    *gain=powf(10.0f,(output-engine+(float)(int16_t)slot/100.0f)/20.0f);
                    return isfinite(*gain) && *gain>=0 && *gain<=2;
                }
            }
            return 0;
        }
        pos+=4*(count+1);
    }
    return 0;
}
static int load_nitrous_mix(SfxGame *g,const char *root)
{
    char path[1024];
    if (snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",root)>=(int)sizeof path) return 0;
    FILE *f=fopen(path,"rb");if (!f) return 0;
    if (fseek(f,0,SEEK_END)) { fclose(f);return 0; }
    long len=ftell(f);
    if (len<64 || len>1024*1024 || fseek(f,0,SEEK_SET)) { fclose(f);return 0; }
    unsigned char *data=malloc((size_t)len);if (!data) { fclose(f);return 0; }
    int ok=fread(data,1,(size_t)len,f)==(size_t)len && nitrous_mix_parse(data,(size_t)len,&g->nos_bus);
    free(data);fclose(f);return ok;
}

/* Seven graph references identify the scrape volume, pitch and player.
 * The player sample id includes BNKl's null entry, unlike SfxBank indices. */
static int scrape_graph(SfxGame *g)
{
    const unsigned char *d=g->bscrape.file;size_t n=g->bscrape.file_len;
    if (!d || n<0x40 || memcmp(d,"ABKC",4)) return 0;
    size_t list=pe_u32(d+0x34);
    if (list>n || n-list<32 || pe_u32(d+list)!=7) return 0;
    size_t target[7], slots[7];
    for (int i=0;i<7;i++) {
        size_t slot=pe_u32(d+list+4+4*i);
        if (slot>n || n-slot<4) return 0;
        slots[i]=slot;target[i]=pe_u32(d+slot);
    }
    TrsCurve volume,pitch,wp,wg;
    if (!trs_curve_parse(d,n,target[2],&volume) || !trs_curve_parse(d,n,target[3],&pitch) ||
        !trs_curve_parse(d,n,target[4],&wp) || !trs_curve_parse(d,n,target[5],&wg) ||
        wp.count!=10 || wg.count!=10 || slots[4]<0x40 || slots[5]<0x40 ||
        slots[4]>n-0x24 || slots[5]>n-0x24 ||
        target[6]>n || n-target[6]<12 || pe_u32(d+target[6])!=1) return 0;
    uint32_t pp=pe_u32(d+slots[4]-0x40), pr=pe_u32(d+slots[4]+0x20);
    uint32_t gp=pe_u32(d+slots[5]-0x40), gr=pe_u32(d+slots[5]+0x20);
    if (!pp || !pr || !gp || !gr || pp>10000 || pr>10000 || gp>10000 || gr>10000 ||
        g->rate>384000) return 0;
    unsigned id=pe_u32(d+target[6]+8);
    if (!id || id>(unsigned)g->bscrape.count ||
        !sfx_clip_from_bank(&g->scrape,&g->bscrape,(int)id-1)) return 0;
    g->scrape_volume=volume;g->scrape_pitch=pitch;
    g->scrape_wander_pitch=wp;g->scrape_wander_gain=wg;
    g->wander_pitch.period=(uint32_t)((uint64_t)g->rate*pp/1000);
    g->wander_pitch.ramp=(uint32_t)((uint64_t)g->rate*pr/1000);
    g->wander_gain.period=(uint32_t)((uint64_t)g->rate*gp/1000);
    g->wander_gain.ramp=(uint32_t)((uint64_t)g->rate*gr/1000);
    return g->wander_pitch.period && g->wander_pitch.ramp && g->wander_gain.period && g->wander_gain.ramp;
}

/* Map 5, output 1 binds controller port 9 to a voice-slot attenuation.
 * Invalid/missing maps leave the synthetic fallback available. */
static int scrape_mix_parse(const unsigned char *d, size_t n, float *gain)
{
    float db;
    if (!d || n<0x28 || !mix_output_db(d,n,5,1,&db)) return 0;
    size_t base=pe_u32(d+0x24);
    if (base>n || n-base<24) return 0;
    size_t at=pe_u32(d+base+20);
    if (at>n-base) return 0;
    size_t pos=base+at;
    while (pos<=n && n-pos>=4) {
        uint32_t record=pe_u32(d+pos), count=record&15u;
        if (record>>28!=0xe || (record>>16&255)!=5 || (size_t)count>(n-pos-4)/4) return 0;
        if ((record>>8&15)==1) {
            for (unsigned i=0;i<count;i++) {
                uint32_t slot=pe_u32(d+pos+4+i*4);
                if (slot>>28!=0xe) return 0;
                if ((slot>>16&255)==9) {
                    float value=powf(10.0f,db/20.0f+(float)(int16_t)slot/2000.0f);
                    if (!isfinite(value) || value<0 || value>1) return 0;
                    *gain=value;return 1;
                }
            }
            return 0;
        }
        pos+=4*(count+1);
    }
    return 0;
}
static int load_scrape_mix(SfxGame *g, const char *root)
{
    char path[1024];
    if (snprintf(path,sizeof path,"%s/SOUND/MIXMAPS/MAPOUTPUT.mxb",root)>=(int)sizeof path) return 0;
    FILE *f=fopen(path,"rb");if (!f) return 0;
    if (fseek(f,0,SEEK_END)) { fclose(f);return 0; }
    long len=ftell(f);
    if (len<64 || len>1024*1024 || fseek(f,0,SEEK_SET)) { fclose(f);return 0; }
    unsigned char *data=malloc((size_t)len);
    if (!data) { fclose(f);return 0; }
    int ok=fread(data,1,(size_t)len,f)==(size_t)len && scrape_mix_parse(data,(size_t)len,&g->scrape_static_gain);
    free(data);fclose(f);return ok;
}

static uint32_t rnd(SfxGame *g) { g->seed = g->seed * 1664525u + 1013904223u; return g->seed >> 8; }

static unsigned le16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static uint32_t le32(const unsigned char *p) { return le16(p) | (uint32_t)le16(p + 2) << 16; }

/* The two top-level 0x8003b500 containers hold collision and whoosh events.
 * Validate the complete chunk before publishing any collision definitions. */
static int load_events(SfxGame *g, const char *root)
{
    char path[1024]; unsigned char header[8], event[20], layer[16];
    if (snprintf(path, sizeof path, "%s/GLOBAL/InGameCommon.bun", root) >= (int)sizeof path) return 0;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    int count = 0, ok = 1;
    while (fread(header, 1, 8, f) == 8) {
        uint32_t type = le32(header), size = le32(header + 4);
        if (size > 64u * 1024u * 1024u) { ok = 0; break; }
        if (type != 0x8003b500u) {
            if (fseek(f, (long)size, SEEK_CUR)) { ok = 0; break; }
            continue;
        }
        uint32_t remain = size;
        while (remain) {
            if (remain < 36 || fread(header, 1, 8, f) != 8 || le32(header) != 0x3b502u || le32(header + 4) != 20 ||
                fread(event, 1, 20, f) != 20 || fread(header, 1, 8, f) != 8) { ok = 0; break; }
            remain -= 36;
            unsigned id = le16(event + 6), kind = event[8], n = event[9];
            uint32_t bytes = le32(header + 4);
            if (le32(header) != 0x3b503u || n > SFG_EVENT_LAYERS || bytes != n * 16u || bytes > remain ||
                (kind == 0 && (id >= SFG_EVENTS || g->event[id].valid))) { ok = 0; break; }
            SfgEvent parsed = {0}; parsed.name_hash=le32(event); parsed.volume = le16(event + 4); parsed.count = (uint8_t)n; parsed.valid = 1;
            for (unsigned i = 0; i < n; i++) {
                if (fread(layer, 1, 16, f) != 16) { ok = 0; break; }
                SfgLayer *l = &parsed.layer[i];
                l->sample = layer[0]; l->bank = layer[1]; l->gain = (uint16_t)le16(layer + 2);
                l->pitch = (uint16_t)le16(layer + 4); l->delay = (uint16_t)le16(layer + 6);
                l->angle = (uint16_t)le16(layer + 8); l->gain_variance = (uint16_t)le16(layer + 10);
                l->pitch_variance = (int16_t)le16(layer + 12); l->flags[0] = layer[14]; l->flags[1] = layer[15];
            }
            if (!ok) break;
            remain -= bytes;
            if (kind == 0) { g->event[id] = parsed; count++; }
        }
        if (!ok) break;
    }
    if (ferror(f)) ok = 0;
    fclose(f);
    if (!ok || count != SFG_EVENTS) { memset(g->event, 0, sizeof g->event); return 0; }
    return 1;
}

int sfg_wall_class(float forward_normal_dot)
{
    return fabsf(forward_normal_dot) > .707f ? 4 : 5;
}

/* Material identities are hashes of names in the track's physical records.
 * These names select our general-purpose rules; the bundle does not identify
 * the corresponding anonymous specialised events. */
static const char *const builtin_materials[]={"NONE", "TRAFFIC_CONE", "ROAD_SIGN_METAL",
    "TRASHCAN", "METAL_FENCE", "GLASS"};
enum { BUILTIN_MATERIALS=sizeof builtin_materials/sizeof builtin_materials[0] };

static uint32_t material_hash(const char *s)
{
    uint32_t h=0xffffffffu;
    while (*s) h=h*33u+(unsigned char)*s++;
    return h;
}

/* Find two groups of four four-variant runs. Their increasing layer counts
 * suggest progressively richer general impacts, but do not identify their
 * subjects. Assigning the groups to side/end is our own approximation. */
static void builtin_rules(SfxGame *g)
{
    g->builtin=1;
    g->routing.lifetime=.25f;
    g->routing.scrape_full=30;
    for (int f=0;f<2;f++) for (int t=0;t<4;t++) for (int v=0;v<4;v++)
        g->builtin_event[f][t][v]=-1;
    for (int first=0;first+32<=SFG_EVENTS;first++) {
        int good=1;
        for (int f=0;f<2 && good;f++) {
            int previous=0;
            for (int t=0;t<4 && good;t++) {
                int start=first+f*16+t*4, layers=0;
                for (int v=0;v<4;v++) {
                    const SfgEvent *e=&g->event[start+v];
                    if (!e->valid || !e->count || (v && e->name_hash!=g->event[start].name_hash+(unsigned)v)) {
                        good=0;break;
                    }
                    layers+=e->count;
                }
                if (!good || (t && layers<previous)) { good=0;break; }
                previous=layers;
                if (start>0 && g->event[start-1].valid &&
                    g->event[start-1].name_hash+1u==g->event[start].name_hash) good=0;
                if (start+4<SFG_EVENTS && g->event[start+4].valid &&
                    g->event[start+3].name_hash+1u==g->event[start+4].name_hash) good=0;
            }
        }
        if (good) {
            for (int f=0;f<2;f++) for (int t=0;t<4;t++) for (int v=0;v<4;v++)
                g->builtin_event[f][t][v]=first+f*16+t*4+v;
            return;
        }
    }
    /* A differently authored or incomplete bundle still gets a bounded
     * general impact, rather than inventing a specialised object mapping. */
    for (int i=0;i<SFG_EVENTS;i++) if (g->event[i].valid && g->event[i].count) {
        for (int f=0;f<2;f++) for (int t=0;t<4;t++) for (int v=0;v<4;v++)
            g->builtin_event[f][t][v]=i;
        break;
    }
}

static int rules_available(const SfxGame *g) { return g && g->builtin; }
int sfg_routing_loaded(const SfxGame *g) { (void)g; return 0; }
const char *sfg_rules_name(const SfxGame *g)
{
    return g && g->builtin?"built-in":"unavailable";
}
int sfg_material_count(const SfxGame *g)
{
    return g && g->builtin?BUILTIN_MATERIALS:0;
}
int sfg_vehicle_class(const SfxGame *g, float heading_dot, float radial_a, float radial_b)
{
    if (!rules_available(g) || !isfinite(heading_dot) || !isfinite(radial_a) || !isfinite(radial_b)) return -1;
    return fabsf(radial_a)>.6f || fabsf(radial_b)>.6f ? 1 : 0;
}
int sfg_world_class(const SfxGame *g, float up, float forward, float car_up_z)
{
    if (!rules_available(g) || !isfinite(up) || !isfinite(forward) || !isfinite(car_up_z)) return -1;
    return fabsf(up)>.6f ? 3 : sfg_wall_class(forward);
}
int sfg_material_index(const SfxGame *g, uint32_t hash)
{
    if (!rules_available(g)) return -1;
    for (int i=0;i<BUILTIN_MATERIALS;i++) if (material_hash(builtin_materials[i])==hash) return i;
    return 0;
}
const char *sfg_material_name(const SfxGame *g, int index)
{
    if (index<0 || index>=sfg_material_count(g)) return NULL;
    return builtin_materials[index];
}
float sfg_contact_lifetime(const SfxGame *g)
{
    return rules_available(g) ? g->routing.lifetime : 0;
}
float sfg_scrape_level(const SfxGame *g, float tangent_mps)
{
    if (!rules_available(g) || !isfinite(tangent_mps) || !(tangent_mps>0)) return 0;
    return (int)(127.0f*fminf(1,tangent_mps/g->routing.scrape_full))/127.0f;
}

/* Established four-tier car and wall impact selector. */
static int builtin_existing_collision(int cls, float momentum, unsigned variant)
{
    int base; float full;
    switch (cls) {
    case 0: base = 6; full = 54; break;
    case 1: base = 22; full = 7.5f; break;
    case 4: base = 38; full = 60; break;
    case 5: base = 54; full = 24; break;
    default: return -1;
    }
    float norm = momentum / full;
    if (norm > 1) norm = 1;
    int strength = (int)(127 * norm);
    int tier = (strength >= 13) + (strength >= 32) + (strength >= 71);
    return base + (int)(variant % 4) + 4 * tier;
}

/* These are project-owned loudness choices for the general object/landing
 * approximations. They do not change authored event data or the older car and
 * wall paths. */
static float builtin_impact_gain(int cls, int material)
{
    if (cls == 3) return 1.0f;
    if (cls < 7) return 1.0f;
    switch (material) {
    case 1: return .3f; /* cone */
    case 2: return 1.0f; /* metal sign */
    case 3: return 1.0f; /* bin */
    case 4: return .5f; /* fence */
    case 5: return .5f; /* glass */
    default: return 1.0f;
    }
}

int sfg_collision_select(const SfxGame *g, int cls, int material, float momentum, unsigned variant)
{
    if (!rules_available(g) || cls<0 || cls>8 || !isfinite(momentum) || !(momentum>0)) return -1;
    if (cls==0 || cls==1 || cls==4 || cls==5)
        return builtin_existing_collision(cls,momentum,variant);
    /* Our soft/rigid material policy uses only names carried by track
     * records; unidentified specialised event semantics stay general. */
    int family=0;
    if (cls>=7) {
        family=material==2 || material==3 || material==4;
        if (material==1) momentum*=.5f;
    } else if (cls==3) { family=0;momentum*=.5f; }
    int tier=momentum<2?0:momentum<8?1:momentum<16?2:3;
    return g->builtin_event[family][tier][variant%4];
}

void sfg_contacts_begin(SfxGame *g, float dt)
{
    if (!g || !isfinite(dt) || dt<0) return;
    for (int i=0;i<SFG_PAIRS;i++) if (g->pair[i].used) {
        g->pair[i].age+=dt;
        if (g->pair[i].age>g->routing.lifetime) g->pair[i].used=0;
    }
}

int sfg_collision_event(const SfxGame *g, int id, SfgEvent *out)
{
    if (!g || !out || id < 0 || id >= SFG_EVENTS || !g->event[id].valid) return 0;
    *out = g->event[id]; return 1;
}

/* The original random primitive divides its current state before advancing it. */
static unsigned collision_random(SfxGame *g, unsigned limit)
{
    if (!limit) return 0;
    unsigned r = g->seed % limit, x = g->seed ^ 0x1d872b41u, y = (x >> 5) ^ x;
    g->seed = (y << 27) ^ y ^ x;
    return r;
}

static int collision_play(SfxGame *g, int cls, int material, float momentum)
{
    if (!g || !g->have_impact || !g->have_events || cls < 0 || cls >= 9) return 0;
    int id = sfg_collision_select(g, cls, material, momentum, g->variant[cls]);
    if (id < 0 || id >= SFG_EVENTS || !g->event[id].valid) return 0;
    const SfgEvent *ev = &g->event[id];
    unsigned free_count = 0;
    for (int i = 0; i < SFG_PENDING; i++) free_count += !g->pending[i].used;
    if (free_count < ev->count) return 0; /* keep an event's layers together */
    g->variant[cls]++;
    int parent_gain = (17000 * (int)ev->volume) >> 15;
    for (unsigned i = 0; i < ev->count; i++) {
        const SfgLayer *l = &ev->layer[i];
        if (l->bank != 0 || l->sample >= g->nimpact || !g->impact[l->sample].pcm) continue;
        int gain = (int)l->gain - (int)collision_random(g, l->gain_variance);
        int pv = l->pitch_variance; if (pv < 0) pv = -pv;
        int pitch = (int)l->pitch - (int)collision_random(g, (unsigned)pv);
        gain = gain > 0 ? (int)(((int64_t)parent_gain * gain) >> 15) : 0;
        if (gain > 32767) gain = 32767;
        if (pitch < 0) pitch = 0;
        if (pitch > 8192) pitch = 8192;
        unsigned delay = l->delay > 4000 ? 4000 : l->delay;
        for (int j = 0; j < SFG_PENDING; j++) if (!g->pending[j].used) {
            SfgPending *p = &g->pending[j];
            p->frames = (uint32_t)(((uint64_t)(delay + 30u) * g->rate) / 1000u);
            p->sample = l->sample; p->gain = fmaxf(0, gain / 32767.0f) * g->impact_gain[l->sample] *
                builtin_impact_gain(cls,material);
            p->pitch = fmaxf(0, pitch / 4096.0f); p->used = 1; break;
        }
    }
    return 1;
}

int sfg_collision(SfxGame *g, int cls, float momentum)
{
    return collision_play(g,cls,0,momentum);
}
int sfg_contact(SfxGame *g, uint64_t key, int cls, int material, float momentum)
{
    if (!rules_available(g) || !g->have_events || !g->have_impact || cls<0 || cls>8)
        return isfinite(momentum) && momentum>0 ? -1 : 0;
    int free_slot=-1;
    for (int i=0;i<SFG_PAIRS;i++) {
        if (g->pair[i].used && g->pair[i].key==key) { g->pair[i].age=0; return 0; }
        if (!g->pair[i].used && free_slot<0) free_slot=i;
    }
    if (!(momentum>0) || !isfinite(momentum)) return 0;
    if (free_slot<0 || !collision_play(g,cls,material,momentum)) return -1;
    g->pair[free_slot]=(SfgPair){key,0,1};return 1;
}

SfxGame *sfg_create(const char *dataroot, uint32_t out_rate)
{
    if (!dataroot || !out_rate) return NULL;
    SfxGame *g = (SfxGame *)calloc(1, sizeof *g);
    if (!g) return NULL;
    g->rate = out_rate; g->seed = 0x5f3759dfu; g->scrape_seed=0x638d672fu; g->since_impact = out_rate;
    g->road_side_index[0]=g->road_side_index[1]=-1;
    g->mix = sfx_player_create(out_rate);
    if (!g->mix) { free(g); return NULL; }
    if (open_bank(&g->bimpact, dataroot, SFG_BANK_IMPACT)) {
        g->have_impact = 1;
        for (int i = 0; i < g->bimpact.count && g->nimpact < SFG_MAX_IMPACTS; i++) {
            SfxClip *c = &g->impact[i];
            g->nimpact = i + 1;
            if (!sfx_clip_from_bank(c, &g->bimpact, i)) continue;
            float s = c->rate ? (float)c->frames / (float)c->rate : 0.0f;
            int k = i;
            /* Priority (PT 0x06) controls allocation; PT 0x0e controls volume. */
            g->impact_gain[k] = fminf(1.0f, g->bimpact.samples[i].sample_volume / 127.0f);
            if (s < SFG_LIGHT_S) g->light[g->nlight++] = k;
            else if (s > SFG_HEAVY_S) g->heavy[g->nheavy++] = k;
            else g->medium[g->nmedium++] = k;
        }
        if (!g->nlight || !g->nmedium || !g->nheavy) g->have_impact = 0;
    }
    if (open_bank(&g->bscrape, dataroot, SFG_BANK_SCRAPE))
        g->have_scrape=scrape_graph(g) && load_scrape_mix(g,dataroot);
    g->have_events = load_events(g, dataroot);
    builtin_rules(g);
    if (open_bank(&g->bskid, dataroot, SFG_BANK_SKID))
        g->have_skid = sfx_clip_from_bank(&g->skid, &g->bskid, SFG_SKID_LOOP);
    for (int i = 0; i < TYS_BANKS; i++) {
        SfxBank bank = {0};
        if (!open_bank(&bank, dataroot, tys_file[i])) continue;
        if (bank.count == TYS_SAMPLES && tys_parse(bank.file, bank.file_len, i, &g->tyre_bank[i]))
            for (int k = 0; k < TYS_SAMPLES; k++)
                if (!sfx_clip_from_bank(&g->tyre_clip[i][k], &bank, k)) g->tyre_bank[i].loaded = 0;
        sfx_bank_close(&bank);
    }
    if (open_bank(&g->broad, dataroot, SFG_BANK_ROAD)) {
        g->have_road = sfx_clip_from_bank(&g->road, &g->broad, SFG_ROAD_LOOP);
        if (road_sound_parse(g->broad.file,g->broad.file_len,g->broad.count,&g->road_map)) {
            g->have_road_map=1;
            for (int i=0;i<ROAD_SOUND_LOOPS;i++)
                if (!sfx_clip_from_bank(&g->road_clips[i],&g->broad,g->road_map.sample[i])) g->have_road_map=0;
        }
    }
    if (load_nitrous_mix(g,dataroot)) {
        const char *path[2]={"SOUND/NOS/Nitrous_00_MB.abk","SOUND/NOS/Nitrous_01_MB.abk"};
        for (int i=0;i<2;i++) if (open_bank(&g->nos[i].bank,dataroot,path[i])) nitrous_parse(&g->nos[i]);
    }
    {
        const char *family[TURBO_FAMILIES] = {"SML1", "SML2", "MED", "TRUCK"};
        for (int f=0;f<TURBO_FAMILIES;f++) for (int l=0;l<TURBO_STAGES;l++) {
            char path[80]; SfxBank bank={0};
            snprintf(path,sizeof path,"SOUND/TURBO/TURBO_%s_%d_MB.abk",family[f],l);
            if (open_bank(&bank,dataroot,path)) {
                turbo_parse(&g->turbo[f*TURBO_STAGES+l],&bank);
                sfx_bank_close(&bank);
            }
        }
    }
    {
        const char *family[SHIFT_FAMILIES] = {"MED", "SML", "LRG", "TK"};
        const char *stage[SHIFT_STAGES] = {"Base", "Lev1", "Lev2", "Lev3"};
        for (int f = 0; f < SHIFT_FAMILIES; f++) for (int l = 0; l < SHIFT_STAGES; l++) {
            char path[80]; SfxBank bank = {0}; SfgShift *v = &g->shift[f * SHIFT_STAGES + l];
            snprintf(path, sizeof path, "SOUND/SHIFTING/GEAR_%s_%s.abk", family[f], stage[l]);
            if (open_bank(&bank, dataroot, path)) {
                v->loaded = sfx_clip_from_bank(&v->up, &bank, SFG_SHIFT_UP) &&
                            sfx_clip_from_bank(&v->down, &bank, SFG_SHIFT_DOWN);
                g->have_shift |= v->loaded;
                sfx_bank_close(&bank);
            }
        }
    }
    if (!sfg_groups(g)) { sfg_destroy(g); return NULL; }
    return g;
}

SfxGame *sfg_create_builtin(const char *dataroot, uint32_t out_rate)
{
    return sfg_create(dataroot,out_rate);
}

void sfg_destroy(SfxGame *g)
{
    if (!g) return;
    sfg_replay(g, 0);
    sfx_player_destroy(g->mix);   /* voices first: they borrow the clips */
    for (int i = 0; i < g->nimpact; i++) sfx_clip_free(&g->impact[i]);
    sfx_clip_free(&g->skid); sfx_clip_free(&g->road);
    for (int i = 0; i < TYS_BANKS; i++) for (int k = 0; k < TYS_SAMPLES; k++) sfx_clip_free(&g->tyre_clip[i][k]);
    for (int i=0;i<SHIFT_COUNT;i++) { sfx_clip_free(&g->shift[i].up); sfx_clip_free(&g->shift[i].down); }
    for (int i=0;i<TURBO_COUNT;i++) for (int k=0;k<5;k++) sfx_clip_free(&g->turbo[i].clip[k]);
    sfx_clip_free(&g->scrape);
    for (int i=0;i<ROAD_SOUND_LOOPS;i++) sfx_clip_free(&g->road_clips[i]);
    for (int i=0;i<2;i++) {
        for (int k=0;k<4;k++) sfx_clip_free(&g->nos[i].clip[k]);
        sfx_bank_close(&g->nos[i].bank);
    }
    sfx_bank_close(&g->bimpact); sfx_bank_close(&g->bskid); sfx_bank_close(&g->broad);
    sfx_bank_close(&g->bscrape);
    free(g);
}

unsigned sfg_groups(const SfxGame *g)
{
    if (!g) return 0;
    return (g->have_impact ? SFG_HAS_IMPACT : 0u) | (g->have_skid ? SFG_HAS_SKID : 0u) |
           (g->have_road ? SFG_HAS_ROAD : 0u) | (g->have_shift ? SFG_HAS_SHIFT : 0u) |
           (g->have_scrape && rules_available(g) ? SFG_HAS_SCRAPE : 0u);
}

int sfg_turbo_available(const SfxGame *g, int bank)
{
    return g && bank>=0 && bank<TURBO_COUNT && g->turbo[bank].loaded;
}

static float clamp01(float v) { return v != v ? 0.0f : v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v; }

static float nitrous_gain(float setting,float authored,float envelope,float sample)
{
    unsigned q=(unsigned)(clamp01(setting)*32767.0f+.5f);
    unsigned value=(unsigned)(authored*(float)q*clamp01(envelope)+.5f);
    return (float)(value>>8)/127.0f*sample;
}
void sfg_nitrous_reset(SfxGame *g)
{
    if (!g || !g->nos_dirty) return;
    for (int bank=0;bank<2;bank++)
        for (int clip=0;clip<4;clip++) sfx_stop_clip(g->mix,&g->nos[bank].clip[clip]);
    g->nos_on=g->nos_fading=g->nos_dirty=g->nos_voice[0]=g->nos_voice[1]=0;
    g->nos_elapsed=g->nos_release_elapsed=0;
}
static void nitrous_update(SfxGame *g,const SfgInput *in,int frames,float master)
{
    int requested=in->nitrous_variant!=0;
    int on=in->nitrous_active && g->nos[requested].loaded;
    if (on && (!g->nos_on || requested!=g->nos_bank)) {
        g->nos_dirty=1;
        for (int i=0;i<2;i++) { sfx_stop(g->mix,g->nos_voice[i]);g->nos_voice[i]=0; }
        g->nos_bank=requested;g->nos_elapsed=g->nos_release_elapsed=0;g->nos_fading=0;
        SfgNitrous *v=&g->nos[requested];
        float setting=clamp01(master*g->nos_bus);
        sfx_play(g->mix,&v->clip[0],nitrous_gain(setting,v->gain[0],1,v->sample_gain[0]),1,0);
    } else if (!on && g->nos_on) {
        SfgNitrous *v=&g->nos[g->nos_bank];
        float setting=clamp01(master*g->nos_bus);
        sfx_play(g->mix,&v->clip[1],nitrous_gain(setting,v->gain[1],1,v->sample_gain[1]),1,0);
        g->nos_fading=1;g->nos_release_elapsed=0;
    }
    g->nos_on=on;
    if (!on && !g->nos_fading) return;
    SfgNitrous *v=&g->nos[g->nos_bank];
    uint64_t delay=(uint64_t)v->delay_ms*g->rate/1000;
    uint64_t env=(uint64_t)v->envelope_ms*g->rate/1000;
    uint64_t pitchspan=(uint64_t)v->pitch_ms*g->rate/1000;
    float setting=clamp01(master*g->nos_bus);
    for (int i=0;i<2;i++) {
        uint64_t lag=i?delay:0;
        if (g->nos_elapsed<lag) continue;
        uint64_t age=g->nos_elapsed-lag;
        float a=clamp01((float)age/(float)env);
        if (!on && g->nos_release_elapsed>lag) {
            uint64_t held=g->nos_elapsed-g->nos_release_elapsed;
            a=clamp01((float)held/(float)env) *
              (1.0f-clamp01((float)(g->nos_release_elapsed-lag)/(float)env));
        }
        float pitch=v->pitch_base+v->pitch_target*clamp01((float)age/(float)pitchspan)+(i?v->pitch_offset:0);
        if (!sfx_active(g->mix,g->nos_voice[i]) && (on || a>0))
            g->nos_voice[i]=sfx_play(g->mix,&v->clip[i+2],0,pitch,1);
        sfx_set(g->mix,g->nos_voice[i],nitrous_gain(setting,v->gain[2],a,v->sample_gain[i+2]),pitch);
    }
    g->nos_elapsed+=(unsigned)frames;
    if (!on) {
        g->nos_release_elapsed+=(unsigned)frames;
        if (g->nos_release_elapsed>=env+delay) {
            for (int i=0;i<2;i++) { sfx_stop(g->mix,g->nos_voice[i]);g->nos_voice[i]=0; }
            g->nos_fading=0;
        }
    }
}

/* The graph inputs are evaluated once per audio block. Outer pressure and
 * gain still use the host's existing approximation; curves and samples are
 * from the selected bank. A release uses the pressure just before lift-off. */
static void turbo_update(SfxGame *g, const SfgInput *in, int frames)
{
    int on=in->turbo_present && sfg_turbo_available(g,in->turbo_bank);
    float load=clamp01(in->turbo_load), pressure=clamp01(in->turbo_pressure);
    if (!on || (g->turbo_on && in->turbo_bank!=g->turbo_bank)) {
        for (int i=0;i<2;i++) { sfx_stop(g->mix,g->turbo_voice[i]); g->turbo_voice[i]=0; }
        for (int i=0;i<4;i++) { sfx_stop(g->mix,g->turbo_release[i]); g->turbo_release[i]=0; }
        g->turbo_on=0;g->turbo_hiload=0;g->turbo_previous_pressure=0;
    }
    if (!on) return;
    g->turbo_bank=in->turbo_bank;g->turbo_on=1;
    SfgTurbo *v=&g->turbo[g->turbo_bank];
    float rpm=fminf(10000,fmaxf(0,in->turbo_rpm));
    float setting=clamp01(in->turbo_gain)*32767.0f;
    float p=pressure*1024.0f;
    float base=trs_curve(&v->curve[TC_STATE_GAIN],0)*trs_curve(&v->curve[TC_INPUT_GAIN],setting)/32767.0f;
    base*=trs_curve(&v->curve[TC_PRESSURE_GAIN],p)/32767.0f;
    float gain=base*trs_curve(&v->curve[TC_SPOOL_RPM_GAIN],rpm)/(32767.0f*32767.0f);
    float pitch=(4096.0f+trs_curve(&v->curve[TC_SPOOL_PITCH],rpm)+trs_curve(&v->curve[TC_PRESSURE_PITCH],p))/4096.0f;
    float blend=clamp01(trs_curve(&v->curve[TC_BLEND],rpm*v->blend_scale)/32767.0f);
    for (int i=0;i<2;i++) {
        int k=i?4:0;
        float level=gain*(i?1-blend:blend)*v->sample_gain[k];
        if (!sfx_active(g->mix,g->turbo_voice[i])) g->turbo_voice[i]=sfx_play(g->mix,&v->clip[k],0,pitch,1);
        sfx_set(g->mix,g->turbo_voice[i],level,pitch);
    }
    g->turbo_hiload=fmaxf(load,g->turbo_hiload-4.5f*(float)frames/g->rate);
    if (g->turbo_hiload>.7f && load<.15f && rpm>2400) {
        float held=g->turbo_previous_pressure;
        unsigned random=rnd(g)%31u;
        int index=held>.75f ? 2+(int)(rnd(g)%2u) : 1;
        float release=trs_curve(&v->curve[TC_STATE_GAIN],index==1?1:2)*
            trs_curve(&v->curve[TC_INPUT_GAIN],setting)/32767.0f;
        release*=trs_curve(&v->curve[TC_PRESSURE_GAIN],held*1024.0f)/(32767.0f*32767.0f);
        release*=((float)(100u-random)/100.0f)*v->sample_gain[index];
        float release_pitch=(trs_curve(&v->curve[TC_RELEASE_PITCH],rpm)+
                             trs_curve(&v->curve[TC_RELEASE_JITTER],(float)random))/4096.0f;
        int slot=0;
        while (slot<4 && sfx_active(g->mix,g->turbo_release[slot])) slot++;
        if (slot==4) { slot=0; sfx_stop(g->mix,g->turbo_release[slot]); }
        g->turbo_release[slot]=sfx_play(g->mix,&v->clip[index],release,release_pitch,0);
        g->turbo_hiload=0;
    }
    if (load>.7f || pressure>g->turbo_previous_pressure) g->turbo_previous_pressure=pressure;
}

/* The graph shuffles ten authored targets. The host uses a deterministic
 * per-voice PRNG; the original shuffle order/state is not yet established. */
static unsigned scrape_rand(SfxGame *g)
{
    uint32_t x=g->scrape_seed;x^=x<<13;x^=x>>17;x^=x<<5;g->scrape_seed=x;return x;
}
static float wander_pick(SfxGame *g, SfgWander *w, const TrsCurve *curve)
{
    if (!w->remaining) {
        for (int i=0;i<10;i++) w->bag[i]=(uint8_t)i;
        for (int i=9;i>0;i--) {
            unsigned j=scrape_rand(g)%(unsigned)(i+1);
            uint8_t t=w->bag[i];w->bag[i]=w->bag[j];w->bag[j]=t;
        }
        w->remaining=10;
    }
    return trs_curve(curve,(float)w->bag[--w->remaining]);
}
static float wander_value(const SfgWander *w)
{
    float t=fminf(1.0f,(float)w->ramp_elapsed/(float)w->ramp);
    return w->from+(w->target-w->from)*t;
}
static void wander_start(SfxGame *g, SfgWander *w, const TrsCurve *curve)
{
    w->elapsed=w->ramp_elapsed=w->remaining=0;
    w->from=wander_pick(g,w,curve);w->target=wander_pick(g,w,curve);
}
static void wander_advance(SfxGame *g, SfgWander *w, const TrsCurve *curve, unsigned frames)
{
    w->elapsed+=frames;
    if (w->ramp_elapsed<w->ramp) {
        uint32_t left=w->ramp-w->ramp_elapsed;
        w->ramp_elapsed+=frames<left?frames:left;
    }
    if (w->elapsed>=w->period) {
        w->elapsed-=w->period;w->from=wander_value(w);
        w->target=wander_pick(g,w,curve);w->ramp_elapsed=0;
    }
}

/* The layers of every side of both local cars. A layer that ends is silenced first and stopped a callback later. */
static void tyres_update(SfxGame *g, const SfgInput *in, float master, int n)
{
    for (int c = 0; c < 2; c++) {
        if (g->tyre_playing[c] == in->tyre_bank[c]) continue;
        for (int s = 0; s < 2; s++) for (int k = 0; k < TYS_LAYERS; k++) { sfx_stop(g->mix, g->vtyre[c][s][k]); g->vtyre[c][s][k] = 0; }
        memset(g->tyre_side[c], 0, sizeof g->tyre_side[c]);
        g->tyre_playing[c] = in->tyre_bank[c];
    }
    for (int c = 0; c < 2; c++) for (int s = 0; s < 2; s++) {
        const TysBank *bank = &g->tyre_bank[in->tyre_bank[c]];
        TyreControls t = in->tyre[c][s]; TysOut layer[TYS_LAYERS];
        if (in->tyre_sides < 2) {       /* one sound for the car: the mean of its sides (0x460bbe) */
            const TyreControls *o = &in->tyre[c][1];
            if (s) t = (TyreControls){0};
            else t = (TyreControls){(t.spin + o->spin) / 2, (t.limit + o->limit) / 2, (t.side + o->side) / 2};
        }
        int ground = in->tyre_ground[c][s], loose = ground == 8 || ground == 9;   /* 0x460d6b */
        int soft = ground == 14 || ground == 15 || ground == 22;                  /* 0x460ae4 */
        tys_step(bank, &g->tyre_side[c][s], &t, in->tyre_mps[c], loose, s, (float)n / (float)g->rate, layer);
        for (int k = 0; k < TYS_LAYERS; k++) {
            int *v = &g->vtyre[c][s][k];
            if (layer[k].on) {
                const TysLayer *l = &bank->r->layer[k];
                if (!sfx_active(g->mix, *v)) *v = sfx_play(g->mix, &g->tyre_clip[in->tyre_bank[c]][l->sample], 0, layer[k].pitch, 1);
                sfx_set(g->mix, *v, master * in->skid_gain * SFG_PAN * in->tyre_level[l->input] * (soft ? .35f : 1) * layer[k].gain, layer[k].pitch);
                g->tyre_quiet[c][s][k] = 0;
            } else if (sfx_active(g->mix, *v)) {
                if (g->tyre_quiet[c][s][k]++ == 0) sfx_set(g->mix, *v, 0, 1);
                else { sfx_stop(g->mix, *v); *v = 0; }
            }
        }
    }
}

void sfg_render(SfxGame *g, const SfgInput *in, int16_t *out, int n)
{
    if (!g || !in || !out || n <= 0) return;
    float master = clamp01(in->master);
    if (!master) sfg_nitrous_reset(g);
    turbo_update(g,in,n);
    /* impacts: one-shot picked by strength from the light / medium / heavy sets */
    if (g->have_impact && in->hit > 0.0f && g->since_impact >= (uint32_t)(SFG_IMPACT_GAP * (float)g->rate)) {
        float s = clamp01(in->hit / SFG_HIT_FULL);
        const int *set = s < 0.35f ? g->light : s < 0.7f ? g->medium : g->heavy;
        int nset = s < 0.35f ? g->nlight : s < 0.7f ? g->nmedium : g->nheavy;
        int k = set[rnd(g) % (uint32_t)nset];
        const SfxClip *c = &g->impact[k];
        /* Preserve the recording's duration and timbre. No data establishes
         * the old random +/-8% pitch modulation. */
        sfx_play(g->mix, c, master * g->impact_gain[k] * (0.25f + 0.55f * s), 1.0f, 0);
        g->since_impact = 0;
    }
    /* Tyres: the bank's own layers; one plain loop when a bank cannot be read. */
    int tyres = in->tyre_sides > 0;
    for (int c = 0; c < 2; c++) tyres &= in->tyre_bank[c] >= 0 && in->tyre_bank[c] < TYS_BANKS && g->tyre_bank[in->tyre_bank[c]].loaded;
    if (tyres) tyres_update(g, in, master, n);
    else if (g->have_skid) for (int i = 0; i < 2; i++) {
        float s = clamp01((i ? in->skid2 : in->skid) / SFG_SKID_FULL);
        if (s > 0.02f) {
            if (!sfx_active(g->mix, g->vskid[i])) g->vskid[i] = sfx_play(g->mix, &g->skid, 0.0f, 1.0f, 1);
            sfx_set(g->mix, g->vskid[i], master * in->skid_gain * SFG_PAN * s, 0.9f + 0.2f * s);
            g->skid_quiet[i] = 0;
        } else if (sfx_active(g->mix, g->vskid[i])) {
            if (g->skid_quiet[i]++ == 0) sfx_set(g->mix, g->vskid[i], 0.0f, 1.0f);
            else { sfx_stop(g->mix, g->vskid[i]); g->vskid[i] = 0; g->skid_quiet[i] = 0; }
        }
    }
    float scrape_level=clamp01(in->scrape), scrape_gain=isfinite(in->scrape)?clamp01(in->scrape_gain):0;
    if (g->have_scrape && rules_available(g)) {
        if (scrape_gain>0 && (scrape_level>0 || sfx_active(g->mix,g->vscrape))) {
            if (!sfx_active(g->mix,g->vscrape)) {
                g->vscrape=sfx_play(g->mix,&g->scrape,0,1,1);
                if (g->vscrape) {
                    wander_start(g,&g->wander_pitch,&g->scrape_wander_pitch);
                    wander_start(g,&g->wander_gain,&g->scrape_wander_gain);
                }
            }
        } else if (sfx_active(g->mix,g->vscrape)) {
            sfx_stop(g->mix,g->vscrape);g->vscrape=0;
        }
    }
    /* road noise: always-on loop, level and pitch follow speed */
    if (g->have_road) {
        float r = clamp01(in->road / SFG_ROAD_FULL);
        float volume=master * in->road_gain * SFG_PAN * r;
        float pitch=0.75f + 0.5f * clamp01(in->speed / SFG_ROAD_TOP);
        if (g->have_road_map && in->road_surface_valid) {
            if (sfx_active(g->mix,g->vroad)) sfx_stop(g->mix,g->vroad);
            g->vroad=0;
            for (int side=0;side<2;side++) {
                int type=road_sound_type(in->road_surface[side]);
                if (type>=ROAD_SOUND_LOOPS) type=ROAD_SOUND_LOOPS-1;
                if (type!=g->road_side_index[side] || !sfx_active(g->mix,g->vroad_side[side])) {
                    sfx_stop(g->mix,g->vroad_side[side]);
                    const SfxClip *clip=type<0?&g->road:&g->road_clips[type];
                    g->vroad_side[side]=sfx_play(g->mix,clip,0,1,1);
                    g->road_side_index[side]=type;
                }
                sfx_set(g->mix,g->vroad_side[side],volume*.5f,pitch);
            }
        } else {
            for (int side=0;side<2;side++) { sfx_stop(g->mix,g->vroad_side[side]); g->vroad_side[side]=0; g->road_side_index[side]=-1; }
            if (!sfx_active(g->mix, g->vroad)) g->vroad = sfx_play(g->mix, &g->road, 0.0f, 1.0f, 1);
            sfx_set(g->mix, g->vroad, volume, pitch);
        }
    }
    /* gear shift between two forward gears */
    if (g->have_shift && in->gear > 0 && g->last_gear > 0 && in->gear != g->last_gear) {
        int bank = in->shift_bank;
        if (bank < 0 || bank >= SHIFT_COUNT || !g->shift[bank].loaded) bank = 0;
        const SfxClip *c = in->gear > g->last_gear ? &g->shift[bank].up : &g->shift[bank].down;
        /* [inferred] Match the engine mixer's 11000/32768 output scale;
         * the effects player adds full-scale PCM after the engine mix. */
        sfx_play(g->mix, c, master * (0.45f * 11000.0f / 32768.0f), 1.0f, 0);
    }
    g->last_gear = in->gear;
    if (g->since_impact < 0x7fffffffu - (uint32_t)n) g->since_impact += (uint32_t)n;
    /* Split at each layer start, including starts in the middle of a callback. */
    int offset = 0;
    while (offset < n) {
        unsigned span = (unsigned)(n - offset);
        if (master>0 && (in->nitrous_active || g->nos_on || g->nos_fading)) {
            unsigned step=64u-(unsigned)(g->nos_elapsed%64u);
            if (span>step) span=step;
            if (g->nos_on || g->nos_fading) {
                const SfgNitrous *v=&g->nos[g->nos_bank];
                uint64_t delay=(uint64_t)v->delay_ms*g->rate/1000;
                if (g->nos_elapsed<delay && span>delay-g->nos_elapsed) span=(unsigned)(delay-g->nos_elapsed);
                if (!in->nitrous_active && g->nos_fading && g->nos_release_elapsed<delay && span>delay-g->nos_release_elapsed)
                    span=(unsigned)(delay-g->nos_release_elapsed);
            }
        }
        for (int i = 0; i < SFG_PENDING; i++) if (g->pending[i].used) {
            SfgPending *p = &g->pending[i];
            if (!p->frames) {
                sfx_play(g->mix, &g->impact[p->sample], master * p->gain, p->pitch, 0);
                p->used = 0;
            } else if (p->frames < span) span = p->frames;
        }
        if (sfx_active(g->mix,g->vscrape)) {
            SfgWander *wp=&g->wander_pitch,*wg=&g->wander_gain;
            if (span>64) span=64;
            if (span>wp->period-wp->elapsed) span=wp->period-wp->elapsed;
            if (span>wg->period-wg->elapsed) span=wg->period-wg->elapsed;
            float graph=scrape_level*127.0f;
            float volume=clamp01(trs_curve(&g->scrape_volume,graph)/32767.0f);
            float wander_gain=clamp01(wander_value(wg)/32767.0f);
            float pitch=(trs_curve(&g->scrape_pitch,graph)+wander_value(wp))/4096.0f;
            sfx_set(g->mix,g->vscrape,master*scrape_gain*g->scrape_static_gain*volume*wander_gain,pitch);
        }
        if (master>0) nitrous_update(g,in,(int)span,master);
        sfx_mix_s16(g->mix, out + offset, (int)span);
        if (sfx_active(g->mix,g->vscrape)) {
            wander_advance(g,&g->wander_pitch,&g->scrape_wander_pitch,span);
            wander_advance(g,&g->wander_gain,&g->scrape_wander_gain,span);
        }
        for (int i = 0; i < SFG_PENDING; i++) if (g->pending[i].used) g->pending[i].frames -= span;
        offset += (int)span;
    }
}

int sfg_tyre_voices(const SfxGame *g)
{
    int on = 0;
    for (int i = 0; g && i < 4 * TYS_LAYERS; i++) on += sfx_active(g->mix, g->vtyre[i / (2 * TYS_LAYERS)][i / TYS_LAYERS % 2][i % TYS_LAYERS]);
    return on;
}
int sfg_voices(const SfxGame *g)
{
    return g ? (sfg_tyre_voices(g) + sfx_active(g->mix, g->vskid[0]) + sfx_active(g->mix, g->vskid[1]) + sfx_active(g->mix, g->vroad) + sfx_active(g->mix,g->vroad_side[0]) + sfx_active(g->mix,g->vroad_side[1]) + sfx_active(g->mix,g->nos_voice[0]) + sfx_active(g->mix,g->nos_voice[1]) + sfx_active(g->mix, g->vscrape)) : 0;
}
