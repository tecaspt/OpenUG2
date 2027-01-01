/* Thunder and the crash camera share one output and one speech gate. */
#ifndef OPENUG2_SCENE_EFFECT_MIX_H
#define OPENUG2_SCENE_EFFECT_MIX_H
#include "city_ambience_control.h"
#include "traffic_mix.h"

typedef struct SceneEffectMix {
    int output,thunder_trim,crash_trim,has_crash,master;
    float engine_gain;
    WindZone speech;
} SceneEffectMix;
static inline int scene_effect_mix_parse(const unsigned char *d,size_t n,SceneEffectMix *out) {
    if (!d || !out || n<0x34) return 0;
    SceneEffectMix v={0};
    float engine,level;
    if (!mix_output_db(d,n,1,0,&engine) || !mix_output_db(d,n,0,8,&level)) return 0;
    v.output=(int)lroundf(level*100.f);
    v.engine_gain=powf(10.f,engine/20.f);
    if (!isfinite(v.engine_gain) || v.engine_gain<=0) return 0;
    unsigned count,seen=0;
    const unsigned char *voice=mix_voice_list(d,n,0,8,&count);
    if (!voice || count!=3) return 0;
    for (unsigned i=0;i<count;i++) {
        uint32_t word=ops_u32(voice+4*i),tag=word>>16;
        unsigned dest=tag&15;
        int trim=(int16_t)(word&65535);
        if (tag!=(0xe000u|dest*0x101u) || (seen&(1u<<dest)) || trim< -10000 || trim>0) return 0;
        seen|=1u<<dest;
        if (dest==4) v.thunder_trim=trim;
        if (dest==3) { v.crash_trim=trim; v.has_crash=1; }
    }
    if (!(seen&(1u<<4))) return 0;
    uint32_t rows;
    size_t left;
    const unsigned char *p=ops_section(d,n,0,4,&rows,&left);
    unsigned found=0;
    for (uint32_t i=0;p && i<rows;i++) {
        if (left<3) return 0;
        uint32_t id=ops_u32(p),refs=(id>>16)&255;
        size_t words=3+refs;
        if (id>>28!=12 || ((id>>8)&255)!=0 || words>left) return 0;
        if ((id&255)==8) {
            if (++found!=1 || refs!=3) return 0;
            unsigned mask=0;
            for (unsigned j=0;j<refs;j++) {
                uint32_t ref=ops_u32(p+12+4*j);
                unsigned bit;
                if (ref==0x30000000) bit=1;
                else if ((ref&0xffffff00u)==0x08006000) {
                    bit=2;
                    if (!wind_mix_modifier(d,n,ref,0x68000003,0,&v.master) || v.master>0) return 0;
                } else if ((ref&0xffffff00u)==0xb2003000) {
                    bit=4;
                    const unsigned char *q=scene_mix_record(d,n,ref);
                    if (!q || ops_u32(q+12)!=0x40000011 ||
                        !scene_mix_envelope(q,ref,0x6000000a,&v.speech)) return 0;
                } else return 0;
                if (mask&bit) return 0;
                mask|=bit;
            }
            if (mask!=7) return 0;
        }
        p+=4*words;
        left-=words;
    }
    if (found!=1) return 0;
    *out=v;
    return 1;
}

typedef struct {
    int slot, volume;
    float gain;
} SceneVoiceLevel;

typedef struct {
    SceneVoiceLevel thunder, crash;
} SceneEffectLevels;

static inline SceneVoiceLevel scene_voice_level(int db, float reference)
{
    SceneVoiceLevel v;
    v.slot=mix_q15(db);
    v.volume=v.slot*100/32768;
    v.gain=v.volume/(127.f*reference);
    return v;
}

/* Speech uses a separate player. Its gate attenuates the scene bus.
 * Each stream receives an integer percentage on a 127-step control. */
static inline SceneEffectLevels scene_effect_mix_tick(const SceneEffectMix *m, CityEnvelope *speech,
                                                      float dt, float master, float effects,
                                                      float speech_volume, int speaking)
{
    SceneEffectLevels v={0};
    if (!m || !speech || !(m->engine_gain>0) || !isfinite(m->engine_gain)) return v;
    float ticks=dt>0 && isfinite(dt) ? fminf(4096,dt*60.f) : 0;
    int scale=(int)(32767.*mix_unit(master)*mix_unit(speech_volume));
    int duck=city_envelope(speech,&m->speech,speaking,ticks,scale);
    int input=traffic_volume_db(m->master,master,effects);
    if (input<=-10000) return v;
    int bus=m->output+input+duck;
    v.thunder=scene_voice_level(bus+m->thunder_trim,m->engine_gain);
    if (m->has_crash) v.crash=scene_voice_level(bus+m->crash_trim,m->engine_gain);
    return v;
}
#endif
