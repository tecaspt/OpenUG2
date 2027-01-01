#include "race_ending.h"
#include "race_intro.h"
#include "race_rules.h"
#include "camera.h"
#include "nfsu2.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t u32(const uint8_t *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static const uint8_t *find_chunk(const uint8_t *d, size_t n, unsigned depth, uint32_t tag, size_t *len) {
    if (!d || depth > 32) return NULL;
    for (size_t at=0; at+8<=n;) {
        uint32_t id=u32(d+at), size=u32(d+at+4); at+=8;
        if (size>n-at) return NULL;
        if (id==tag) { *len=size; return d+at; }
        if (id&0x80000000u) {
            const uint8_t *p=find_chunk(d+at,size,depth+1,tag,len);
            if (p) return p;
        }
        at+=size;
    }
    return NULL;
}
static uint32_t scene_hash(int scene) {
    char name[32]; uint32_t h=~0u;
    snprintf(name,sizeof name,"EndingNis%02d",scene);
    for (const unsigned char *p=(const unsigned char *)name; *p; ++p) h=h*33u+*p;
    return h;
}
int race_ending_suv(const char *root, const char *car) {
    if (!root || !car) return -1;
    char path[1024];
    if (snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root)>=(int)sizeof path) return -1;
    long len=0; unsigned char *data=n2_read_file(path,&len);
    long record=data && len>0 ? n2_global_car_record(data,len,car) : -1;
    int result=record>=0 ? data[record+0x88a]!=0 : -1;
    free(data);
    return result;
}
int race_ending_marker_only(int event_id) {
    return event_id>=RR_DOWNHILL_FIRST && event_id<RR_DOWNHILL_FIRST+RR_DOWNHILL_COURSES;
}
int race_ending_stop_pose(const NisAnchor *marker, float height, float pos[3], float *heading) {
    if (!marker || !pos || !heading || !isfinite(height) || !isfinite(marker->pos[0]) ||
        !isfinite(marker->pos[1]) || !isfinite(marker->yaw)) return 0;
    /* 0x42fc60 turns the finish line's tangent into the vehicle direction. */
    pos[0]=marker->pos[0]; pos[1]=marker->pos[1]; pos[2]=height;
    *heading=fmodf(marker->yaw+1.570796327f,6.283185307f);
    return 1;
}
int race_ending_anchor(const char *root, const char *region, int event_id, int reverse,
                       int point_to_point, NisAnchor *out) {
    if (!root || !region || !out) return 0;
    const char *stem=strncmp(region,"STREAM",6) ? region : region+6;
    char path[1024];
    if (snprintf(path,sizeof path,"%s/ROUTES%s/TrackPosMarkersAll.bin",root,stem)>=(int)sizeof path) return 0;
    long n=0; unsigned char *data=n2_read_file(path,&n);
    int found=data && n>0 && race_line_marker(data,(size_t)n,0,event_id,reverse,
        point_to_point ? RACE_LINE_FINISH : RACE_LINE_START,out);
    free(data);
    return found;
}
int race_ending_candidates(RaceEnding *e, const uint8_t *data, size_t size, int event_id) {
    size_t n=0;
    const uint8_t *p=find_chunk(data,size,0,0x00037070u,&n);
    if (!e) return 0;
    e->nrow=0;
    if (!p || n<0x37c) return 0;
    uint32_t count=u32(p+4), masks=u32(p+0x14);
    if (count>RACE_ENDING_ROWS || 0x25c+(size_t)count*8>n || masks>4096 ||
        0x37c+(size_t)masks*12>n) return 0;
    int mask=-1;
    for (uint32_t i=0;i<masks;i++) {
        const uint8_t *m=p+0x37c+12*i;
        if ((m[0]|m[1]<<8)==event_id) mask=m[10]|m[11]<<8;
    }
    for (uint32_t i=0;i<count;i++) {
        const uint8_t *r=p+0x25c+8*i;
        if (mask>=0 && !((unsigned)mask & (1u<<i))) continue;
        int scene=0;
        for (int j=1;j<=RACE_ENDING_SCENES;j++) if (scene_hash(j)==u32(r)) scene=j;
        if (!scene || !(r[5]&0x40)) continue;
        RaceEndingRow *row=&e->row[e->nrow++];
        memset(row,0,sizeof *row);
        row->scene=scene; row->track=r[4]; row->flags=r[5]; row->player_local=r[6]; row->player_other=r[7];
    }
    return e->nrow;
}
int race_ending_select(const RaceEnding *e, const RaceEndingEligibility *a, unsigned random_value) {
    if (!e || !a || a->network || a->split || e->nrow<0 || e->nrow>RACE_ENDING_ROWS) return -1;
    int eligible[RACE_ENDING_ROWS], n=0;
    int local_player=a->local_player != 0;
    for (int i=0;i<e->nrow;i++) {
        const RaceEndingRow *r=&e->row[i];
        if (r->scene<1 || r->scene>RACE_ENDING_SCENES || !(r->flags&0x40)) continue;
        if (!!(r->flags&0x80)!=local_player) continue;
        if (r->scene==1 && !(a->rear_share>0.8f)) continue;
        if (a->available_bytes<1600000 && r->scene!=4) continue;
        eligible[n++]=i;
    }
    return n ? eligible[random_value%(unsigned)n] : -1;
}
void race_ending_free(RaceEnding *e) {
    if (!e) return;
    for (int i=0;i<e->nrow && i<RACE_ENDING_ROWS;i++) speech_destroy(e->row[i].speech);
    for (int i=0;i<RACE_ENDING_SCENES;i++) {
        nis_render_free(e->scene[i].render);
        nis_scene_chars_free(e->scene[i].chars);
    }
    memset(e,0,sizeof *e);
}
/* Memory estimates include decoded characters, renderer staging and mipmapped GPU textures.
 * Driver bookkeeping and allocator overhead are implementation-dependent. */
static void scene_bytes(const NisSceneChars *s, size_t *cpu, size_t *gpu, size_t *largest_texture) {
    size_t c=sizeof *s, g=0, most=0, largest=0;
    for (int i=0;i<s->nclips;i++) c+=(size_t)s->clip[i].nkeys*s->clip[i].nbones*12*sizeof(float);
    for (int i=0;i<s->nmeshes;i++) {
        const NisChar *m=&s->mesh[i];
        c+=(size_t)m->nv*(11*sizeof(float)+3)+(size_t)m->ni*sizeof(uint16_t);
        g+=(size_t)m->ni*sizeof(uint16_t);
        if ((size_t)m->nv>most) most=(size_t)m->nv;
    }
    c+=most*6*sizeof(float);
    for (int i=0;i<s->nactors;i++) {
        size_t bytes=(size_t)s->mesh[s->actor[i].mesh].nv*8*sizeof(float);
        c+=bytes; g+=bytes;
    }
    for (int i=0;i<s->ntex;i++) {
        size_t pixels=(size_t)s->tex[i].w*(size_t)s->tex[i].h;
        c+=pixels*(3+(s->tex[i].alpha!=NULL));
        g+=pixels*4*2; /* RGBA and all mip levels, rounded up conservatively. */
        if (pixels*4>largest) largest=pixels*4;
    }
    *cpu=c; *gpu=g; *largest_texture=largest;
}
int race_ending_load(RaceEnding *e, const char *root, int event_id,
                     const RaceEndingEligibility *eligibility, unsigned random_value) {
    char path[1024], name[24]; long n=0, camera_len=0;
    if (!e) return 0;
    race_ending_free(e);
    if (!root || !eligibility || (eligibility->suv!=0 && eligibility->suv!=1)) return 0;
    if (!eligibility->network && !eligibility->split && race_ending_marker_only(event_id)) return 0;
    snprintf(path,sizeof path,"%s/GLOBAL/InGameCommon.bun",root);
    unsigned char *common=n2_read_file(path,&n);
    size_t common_size=n>0?(size_t)n:0, largest_bundle=0, largest_texture=0;
    int count=common && n>0 ? race_ending_candidates(e,common,(size_t)n,event_id) : 0;
    free(common);
    if (!count) goto fail;
    int selected=race_ending_select(e,eligibility,random_value);
    if (selected<0) goto fail;
    snprintf(path,sizeof path,"%s/GLOBAL/InGameRace.bun",root);
    unsigned char *camera=n2_read_file(path,&camera_len);
    if (!camera || camera_len<=0) { free(camera); goto fail; }
    for (int scene=1;scene<=RACE_ENDING_SCENES;scene++) {
        if (e->row[selected].scene!=scene) continue;
        RaceEndingScene *s=&e->scene[scene-1];
        snprintf(name,sizeof name,"EndingNis%02d",scene);
        snprintf(path,sizeof path,"%s/NIS/Scene_%s_BundleB.bun",root,name);
        long len=0; unsigned char *bundle=n2_read_file(path,&len);
        if (!bundle || len<=0) { free(bundle); continue; }
        if ((size_t)len>largest_bundle) largest_bundle=(size_t)len;
        for (int j=0;j<e->nrow;j++) if (j==selected) {
            RaceEndingRow *r=&e->row[j];
            r->camera_ready=nis_scene_camera_load_track(&r->camera,name,camera,(size_t)camera_len,bundle,(size_t)len,r->track);
            if (r->camera_ready) s->frames=r->camera.ticks/2;
        }
        while (s->npath<RACE_ENDING_PATHS && nis_car_path_load(&s->path[s->npath],bundle,(size_t)len,s->npath+1)) s->npath++;
        s->chars=nis_scene_chars_load(bundle,(size_t)len);
        if (s->chars) s->render=nis_render_create(s->chars);
        free(bundle);
        snprintf(path,sizeof path,"%s/NIS/Scene_%s_EvtTrk.txt",root,name);
        len=0; unsigned char *events=n2_read_file(path,&len);
        if (events && len>0) nis_events_parse(&s->events,(const char *)events,(size_t)len);
        free(events);
        s->loaded=s->frames>0 && s->npath==RACE_ENDING_PATHS && s->chars && s->render && (scene==4 || len>0);
        if (s->loaded) {
            size_t cpu,gpu,texture;
            scene_bytes(s->chars,&cpu,&gpu,&texture);
            e->cpu_bytes+=cpu; e->gpu_bytes+=gpu;
            if (texture>largest_texture) largest_texture=texture;
        }
        if (!s->loaded) {
            nis_render_free(s->render); s->render=NULL;
            nis_scene_chars_free(s->chars); s->chars=NULL;
        }
    }
    free(camera);
    int audio_status=SPEECH_NIS_ERROR;
    for (int i=0;i<e->nrow;i++) {
        RaceEndingRow *r=&e->row[i];
        if (i!=selected || !r->camera_ready || !e->scene[r->scene-1].loaded) continue;
        int audio_track=r->track+(eligibility->suv ? 4 : 0);
        /* The ending selector maps the fourth scene to the third sound group. */
        unsigned char bits[3]={(unsigned char)(r->scene>3 ? 2 : r->scene-1),
                               (unsigned char)(audio_track ? audio_track-1 : 13),0};
        r->speech=speech_load_nis_checked(root,0x4024,bits,512,&audio_status);
        e->cpu_bytes+=speech_bytes(r->speech);
    }
    e->cpu_bytes+=sizeof *e;
    /* Allowance for bundle/decoder copies and upload staging alongside decoded scenes. */
    e->peak_estimate_bytes=e->cpu_bytes+e->gpu_bytes+common_size+(size_t)camera_len+
                           largest_bundle*4+largest_texture*2+(size_t)(8<<20);
    if (e->row[selected].camera_ready && e->scene[e->row[selected].scene-1].loaded &&
        audio_status!=SPEECH_NIS_ERROR) return 1;
fail:
    race_ending_free(e);
    return 0;
}
int race_ending_start(RaceEnding *e, const RaceEndingEligibility *a, unsigned random_value, const NisAnchor *anchor) {
    if (!e) return 0;
    e->active=0; e->playing=0; e->tick=0;
    if (!anchor || !isfinite(anchor->yaw) || !isfinite(anchor->pos[0]) ||
        !isfinite(anchor->pos[1]) || !isfinite(anchor->pos[2])) return 0;
    int row=race_ending_select(e,a,random_value);
    if (row<0 || !e->row[row].camera_ready || !e->scene[e->row[row].scene-1].loaded) return 0;
    int slot=a->local_player ? e->row[row].player_local : e->row[row].player_other;
    if (slot<1 || slot>RACE_ENDING_PATHS) return 0;
    e->selected_row=row; e->anchor=*anchor; e->active=1; e->playing=1;
    return 1;
}
static int active_row(const RaceEnding *e) {
    if (!e || !e->active || e->nrow<0 || e->nrow>RACE_ENDING_ROWS ||
        e->selected_row<0 || e->selected_row>=e->nrow) return -1;
    int scene=e->row[e->selected_row].scene;
    return scene>=1 && scene<=RACE_ENDING_SCENES ? e->selected_row : -1;
}
void race_ending_skip(RaceEnding *e) {
    if (active_row(e)<0) return;
    e->tick=e->scene[e->row[e->selected_row].scene-1].frames*2;
    e->playing=0;
}
int race_ending_step(RaceEnding *e) {
    if (active_row(e)<0 || !e->playing) return 0;
    if (++e->tick>=e->scene[e->row[e->selected_row].scene-1].frames*2) {
        e->tick=e->scene[e->row[e->selected_row].scene-1].frames*2;
        e->playing=0;
    }
    return e->playing;
}
int race_ending_player_path(const RaceEnding *e, const RaceEndingEligibility *a) {
    if (active_row(e)<0 || !a) return -1;
    const RaceEndingRow *r=&e->row[e->selected_row];
    int slot=a->local_player ? r->player_local : r->player_other;
    return slot>=1 && slot<=RACE_ENDING_PATHS ? slot-1 : -1;
}
const RaceEndingScene *race_ending_scene(const RaceEnding *e) {
    return active_row(e)>=0 ? &e->scene[e->row[e->selected_row].scene-1] : NULL;
}
int race_ending_fov_bau(float angle, int w, int h) {
    if (!(angle>0 && angle<=CAM_BAU_TO_RAD(32768)) || w<=0 || h<=0) return 0;
    int bau=(int)(angle / CAM_BAU_TO_RAD(1));
    /* Each half-angle must survive truncation, including the 4:3 reference
     * used for wide displays. Keep the floating-point path for tiny angles. */
    return bau>=3 && (int64_t)bau*h>=2LL*w ? bau : 0;
}
const NisFlyoverTrack *race_ending_camera(const RaceEnding *e) {
    return active_row(e)>=0 ? &e->row[e->selected_row].camera : NULL;
}
Speech *race_ending_take_speech(RaceEnding *e) {
    if (active_row(e)<0) return NULL;
    RaceEndingRow *r=&e->row[e->selected_row];
    Speech *s=r->speech;
    r->speech=NULL;
    return s;
}
int race_ending_car_pose(const RaceEnding *e, int car, float pos[3], float *heading) {
    const RaceEndingScene *s=race_ending_scene(e);
    if (!s || car<0 || car>=s->npath || !pos || !heading) return 0;
    float p[3], yaw, c=cosf(e->anchor.yaw), sn=sinf(e->anchor.yaw);
    nis_car_path_sample(&s->path[car],e->tick,p,&yaw);
    pos[0]=e->anchor.pos[0]+c*p[0]-sn*p[1];
    pos[1]=e->anchor.pos[1]+sn*p[0]+c*p[1];
    pos[2]=e->anchor.pos[2]+p[2];
    *heading=e->anchor.yaw+yaw;
    return 1;
}
