/* What the main-menu showroom displays, and how that car stands on the platform.
 * GL-free by design: the display choice is data-driven and unit-testable, and the
 * stance rule mirrors the world car pass without needing a renderer. */
#ifndef OPENUG2_FE_SHOWROOM_CAR_H
#define OPENUG2_FE_SHOWROOM_CAR_H
#include "retail_sin16.h"
#include "nfsu2.h"
#include "career.h"
#include "nis_anim.h"
#include "fe_showroom_stance.h"
#include <math.h>
#include <string.h>

/* A selected career car uses its saved appearance in Quick Race as well. */
static int fe_showroom_career_look(int car_select,int career_setup,int matched) {
    return !car_select || (career_setup && matched);
}

/* Geometry fallback only. Body origin above the tyre contact plane with no suspension drop, as the world car
 * pass computes it for a parked car (src/main.c body_ride_height with drop 0): the
 * hub height the tyre radius sets, plus how far the body shell reaches below the
 * origin, clamped so the shell stays `clearance` above the contact plane. `body_bottom`
 * is the body's lowest point in body space, which is negative for a shell that hangs
 * under its origin - exactly what the scene bounds carry. A run's per-car drop is
 * deliberately not applied here: it is a live tune, not a property of the displayed car. */
static float fe_showroom_body_ride(float wheel_ride, float body_bottom, float clearance) {
    float base = wheel_ride > 0.05f ? wheel_ride : 0.05f;
    float lowest = base + body_bottom - clearance;
    return lowest < 0.05f ? 0.05f : lowest;
}

/* Lowest point of the drawn wheel meshes relative to the shared car basis, or 1e30f
 * when the scene carries no usable tyre geometry. `tier` is the representative mesh of
 * the tyre geometry to measure; -1 measures every mesh of the scene, which is how an
 * aftermarket rim library is drawn (its slices carry no stock wheel mount). A tier with
 * nothing to draw reports nothing rather than seating the car on half a wheel. The
 * wheel hub matrices supply axle, track and hub height, as in the world pass. */
static float fe_showroom_tyre_lowest(const N2Scene *scene, int tier,
                                     const float wheel[4][16]) {
    if (!scene || !scene->meshes || scene->count <= 0 || !wheel) return 1e30f;
    int custom = tier < 0;
    if (!custom && tier >= scene->count) return 1e30f;
    uint32_t tierid = custom ? 0u : scene->meshes[tier].tierid;
    int measured = 0;
    float lowest = 1e30f;
    for (int i = 0; i < scene->count; i++) {
        const N2Mesh *m = &scene->meshes[i];
        if (custom) {
            /* The library pass draws all of it, so only actual geometry counts. */
            if (!m->verts || !m->idx || m->nverts <= 0 || m->nidx <= 0) continue;
        } else {
            if (m->car_mount != N2_MOUNT_WHEEL || m->tierid != tierid) continue;
            if (!m->verts || !m->idx || m->nverts <= 0 || m->nidx <= 0) return 1e30f;
        }
        measured++;
        for (int j = 0; j < m->nidx; j++) {
            if (m->idx[j] >= m->nverts) return 1e30f;
            const float *v = m->verts + (size_t)m->idx[j] * 5;
            for (int k = 0; k < 4; k++) {
                float z = wheel[k][2]*v[0] + wheel[k][6]*v[1] + wheel[k][10]*v[2] + wheel[k][14];
                if (!isfinite(z)) return 1e30f;
                if (z < lowest) lowest = z;
            }
        }
    }
    if (!measured || lowest > 1e29f) return 1e30f;
    return lowest;
}

/* Rest height includes the shared draw lift. The corner height stays at .15. */
static float fe_showroom_fitted_body_z(const float radius[4], const float mount_z[4]) {
    float z=.15f+N2_CAR_RENDER_Z_LIFT;
    for(int k=0;k<4;k++)z+=.25f*(radius[k]-mount_z[k]);
    return z;
}

typedef struct FeShowroomStance {
    float body;    /* body origin above the platform plane */
    float wheels;  /* wheel basis above the platform plane */
    int exact;     /* 1: the caller's body ride is the parked stance this geometry
                    * implies, so the displayed arch gap is the in-game one */
} FeShowroomStance;

/* Place a parked car on the showroom platform the way the world pass places it on
 * the road: one chassis basis, body at `body_ride` and wheel hubs at `wheel_ride`,
 * the pair lifted together so the authored tyre underside meets the plane. The
 * body/wheel relationship - the arch gap - is therefore whatever the car has in
 * game. `tyre_lowest` is the drawn tyre low point in that basis. A stationary car's
 * contact plane passes through that point, so the hub height is the tyre radius and
 * the body floor measurement is `body_floor`, how far the shell reaches below the body
 * origin (the bounds minimum negated, as the caller's bounds carry it). When the
 * caller's body ride is not what this geometry implies, the pair is still lifted whole
 * onto the plane (never sinking a tyre, never floating the body) and reported as not
 * exact. */
static FeShowroomStance fe_showroom_stance(float body_ride, float wheel_ride,
                                           float body_bottom, float tyre_lowest) {
    FeShowroomStance s;
    float floor = isfinite(body_bottom) ? body_bottom : 0.0f;
    float nominal = fe_showroom_body_ride(wheel_ride, floor, 0.02f);
    s.exact = fabsf(body_ride - nominal) <= 0.002f;
    float lift = body_ride > 1e29f || !isfinite(body_ride) ? nominal : body_ride;
    if (!isfinite(tyre_lowest) || tyre_lowest > 1e29f) {
        s.body = lift + wheel_ride;   /* no tyre geometry to seat: keep the body clear */
        s.wheels = wheel_ride;
        s.exact = 0;
        return s;
    }
    s.body = lift - wheel_ride - tyre_lowest;
    s.wheels = -tyre_lowest;
    return s;
}
/* 0x488fa0 returns the first matching marker from one object. */
static int fe_showroom_marker(const unsigned char *data, long len, long object,
                              uint32_t key, float frame[16]) {
    if (!data || object < 8 || object > len || n2_u32(data+object-4) > (unsigned long)(len-object))
        return 0;
    N2Leaf leaf[4];
    int count = 0;
    n2_find_leaves(data,object,object+n2_u32(data+object-4),0x13401a,leaf,&count,4);
    for (int i = 0; i < count; i++) {
        const unsigned char *p = data+leaf[i].off;
        long bytes = leaf[i].size;
        long pad = bytes % 80;
        if (n2_skip_filler(p,(int)pad) != pad) continue;
        for (long at = pad; at+80 <= bytes; at += 80) {
            if (n2_u32(p+at) != key) continue;
            memcpy(frame,p+at+16,16*sizeof(float));
            for (int j = 0; j < 16; j++) if (!isfinite(frame[j])) return 0;
            return 1;
        }
    }
    return 0;
}

static int fe_showroom_mirror_frame(const unsigned char *data, long len, long base,
                                    int right, float frame[16]) {
    if (!fe_showroom_marker(data,len,base,right?0x0ee87ec4u:0x9b971511u,frame)) return 0;
    /* 0x626a3c negates matrix +0x14 for the already right-handed model. */
    if (right) frame[5] = -frame[5];
    return 1;
}

static long fe_showroom_base_object(const unsigned char *data, long len, const N2Scene *car) {
    for (int i=0;i<car->count;i++) {
        char name[64];
        n2_car_source_name(data,len,car->meshes+i,name);
        if (strstr(name,"_BASE_A")) return car->meshes[i].car_source;
    }
    return 0;
}

static int fe_showroom_stock_mirror(const unsigned char *data, long len, const N2Mesh *mesh) {
    char name[64];
    n2_car_source_name(data,len,mesh,name);
    return strstr(name,"_LEFT_SIDE_") || strstr(name,"_RIGHT_SIDE_");
}

enum { FE_SHOWROOM_MIRROR_PART = N2_PART_COUNT+1 };

/* 0x134011 retains the full key even for truncated geometry names. */
static uint32_t showroom_object_key(const unsigned char *data,long off,long end) {
    N2Leaf header;
    int count=0;
    n2_find_leaves(data,off,end,0x00134011u,&header,&count,1);
    return count && header.size>=20?n2_u32(data+header.off+16):0;
}

typedef struct {
    uint32_t key;
    N2CarWalk walk;
} ShowroomObject;

static int showroom_load_object(const unsigned char *data,uint32_t tag,long off,long end,void *user) {
    if(tag!=0x80134010u)return tag>>28==8;
    ShowroomObject *object=user;
    if(showroom_object_key(data,off,end)==object->key)
        n2_car_chunk(data,tag,off,end,&object->walk);
    return 0;
}

static int showroom_attach_mirrors(const char *root,const unsigned char *data,long len,
                                    const CdVisualPart *part,N2Scene *car) {
    const char *library=part?cd_mirror_library(part->family):NULL;
    if(!library || !part->model_a[0] || !part->model_a[1])return 0;
    long base=fe_showroom_base_object(data,len,car);
    float frame[2][16];
    for(int side=0;side<2;side++)
        if(!fe_showroom_mirror_frame(data,len,base,side,frame[side]))return 0;

    char path[1024];
    snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",root,library);
    long bytes=0;
    unsigned char *geometry=n2_read_file(path,&bytes);
    if(!geometry)return 0;
    const uint32_t carbon=N2_TEX_CARBONFIBRE;
    N2Scene mirrors={0};
    ShowroomObject object={.walk={.scene=&mirrors,.exact_object=1,.keys=&carbon,.nkeys=part->carbon}};
    for(int side=0;side<2;side++) {
        int first=mirrors.count;
        object.key=part->model_a[side];
        asset_chunks_walk(geometry,0,bytes,showroom_load_object,&object);
        if(first==mirrors.count) {
            n2_free_scene(&mirrors);
            free(geometry);
            return 0;
        }
        for(int i=first;i<mirrors.count;i++) {
            N2Mesh *mesh=mirrors.meshes+i;
            n2_car_transform(mesh,frame[side],0);
            mesh->car_source=0;
            mesh->car_part=FE_SHOWROOM_MIRROR_PART;
            if(part->carbon && (mesh->car_material==N2_MAT_CARBONFIBRE ||
                mesh->car_material==N2_MAT_CARBONFIBER || mesh->car_material==0xb57aef2eu))
                mesh->texkey=carbon;
        }
    }
    free(geometry);
    N2Mesh *grown=realloc(car->meshes,(size_t)(car->count+mirrors.count)*sizeof *grown);
    if(!grown) {
        n2_free_scene(&mirrors);
        return 0;
    }
    car->meshes=grown;
    car->cap=car->count+mirrors.count;
    int kept=0;
    for(int i=0;i<car->count;i++) {
        N2Mesh *mesh=car->meshes+i;
        if(fe_showroom_stock_mirror(data,len,mesh)) {
            free(mesh->verts);
            free(mesh->idx);
            free(mesh->vcol);
        } else car->meshes[kept++]=*mesh;
    }
    memcpy(car->meshes+kept,mirrors.meshes,(size_t)mirrors.count*sizeof *grown);
    car->count=kept+mirrors.count;
    free(mirrors.meshes);
    return 1;
}

/* Door panels and decal surfaces share the moving outer skin's transform.
 * Door sills, trunk audio, and the engine stay on the chassis. */
static inline int showroom_panel(const char *name,int split) {
    if(strstr(name,"_DOOR_LE") || strstr(name,"_DOOR_PANEL_L") ||
       strstr(name,"_LEFT_DOOR"))return CAR_DOOR_LEFT;
    if(strstr(name,"_DOOR_RI") || strstr(name,"_DOOR_PANEL_R") ||
       strstr(name,"_RIGHT_DOOR"))return CAR_DOOR_RIGHT;
    const char *trunk=strstr(name,"_TRUNK");
    if(trunk && (!trunk[6] || (trunk[6]=='_' && trunk[7] && !trunk[8]) ||
                 !strncmp(trunk,"_TRUNK_UND",10)))return CAR_TRUNK;
    if(!strstr(name,"_HOOD"))return -1;
    if(!split)return CAR_HOOD;
    if(strstr(name,"_HOOD_L") || strstr(name,"_HOOD_UNDER_LEF"))return CAR_HOOD_LEFT;
    if(strstr(name,"_HOOD_R") || strstr(name,"_HOOD_UNDER_RIG"))return CAR_HOOD_RIGHT;
    return -1;
}

/* Body-space box (min xyz, max xyz) of what a retail slot shows, for the plain
 * part views. Parts in pairs give the one on the car's right, the side the
 * whole-car view shows. Returns 0 when the slot has no single place on the car. */
static int fe_showroom_part_box(const N2Scene *car,const unsigned char *data,long len,int slot,
                                const float wheel[4][16],float radius,float box[6]) {
    int part=-1,pair=0;
    const char *name=NULL;
    switch(slot) {
    case 1: part=N2_PART_FRONT; break;
    case 2: part=N2_PART_REAR; break;
    case 7: case 53: name="ROOF"; break;
    case 9: case 52: case 13: case 68: case 155: part=N2_PART_HOOD; break;
    case 11: part=N2_PART_SKIRT; pair=1; break;
    case 12: case 69: case 34: case 54: case 96: case 157: name="_TRUNK"; break;
    case 14: case 159: part=N2_PART_HEADLIGHT; pair=1; break;
    case 15: part=N2_PART_TAILLIGHT; pair=1; break;
    case 16: case 71: part=N2_PART_REAR; break;
    case 32: name="_SIDE_"; pair=1; break;
    case 56: case 95: case 160: name="_DOOR_"; pair=1; break;
    case 55: name="_DOOR_"; pair=2; break;
    case 27: case 29: case 70: case 73:
        if(!wheel || !(radius>0))return 0;
        for(int i=0;i<3;i++) {
            box[i]=wheel[1][12+i]-(i==1?.1f:radius);
            box[i+3]=wheel[1][12+i]+(i==1?.1f:radius);
        }
        return 1;
    case 57: case 58:   /* the rear quarter, round and above its wheel */
        if(!wheel || !(radius>0))return 0;
        for(int i=0;i<3;i++) {
            const float hub=wheel[slot==57?2:3][12+i];
            box[i]=hub-(i==1?.1f:i==2?radius:1.5f*radius);
            box[i+3]=hub+(i==1?.1f:i==2?2*radius:1.5f*radius);
        }
        return 1;
    default: return 0;
    }
    for(int i=0;i<3;i++){box[i]=1e30f;box[i+3]=-1e30f;}
    for(int i=0;i<car->count;i++) {
        const N2Mesh *m=car->meshes+i;
        if(name) {
            char source[64];
            n2_car_source_name(data,len,m,source);
            if(!strstr(source,name) || strstr(source,"_AUDIO"))continue;
        } else if(m->car_part!=part+1)continue;
        for(int j=0;j<m->nidx;j++) {
            const float *v=m->verts+(size_t)m->idx[j]*5;
            if((pair==1 && v[1]>0) || (pair==2 && v[1]<0))continue;
            for(int a=0;a<3;a++) {
                box[a]=fminf(box[a],v[a]);
                box[a+3]=fmaxf(box[a+3],v[a]);
            }
        }
    }
    return box[0]<=box[3];
}

/* Widens the trunk's box by where its lid stands when open. Returns 0 when the
 * car has no such movement. */
static int fe_showroom_open_box(const N2Scene *car,const unsigned char *data,long len,
                                const CarPanelClip *lid,float box[6]) {
    float time=0,swing[16];
    if(!car_panel_step(lid,&time,1,1e6f,swing))return 0;
    for(int i=0;i<car->count;i++) {
        const N2Mesh *m=car->meshes+i;
        char source[64];
        n2_car_source_name(data,len,m,source);
        if(showroom_panel(source,0)!=CAR_TRUNK)continue;
        for(int j=0;j<m->nidx;j++) {
            const float *v=m->verts+(size_t)m->idx[j]*5;
            for(int a=0;a<3;a++) {
                const float at=swing[a]*v[0]+swing[4+a]*v[1]+swing[8+a]*v[2]+swing[12+a];
                box[a]=fminf(box[a],at);
                box[a+3]=fmaxf(box[a+3],at);
            }
        }
    }
    return 1;
}

/* Panels a slot opens. A part view opens the hood for slot 68 alone (0x4c1f3a);
 * the neon views open hood and trunk for 155 and 157 (0x50f29d), trunk audio the
 * trunk (0x559479, 0x55953c), and the specialty screen a split hood or the
 * doors (0x5693e4-0x56945b). The paint screen opens the hood for its engine
 * colours as well (0x55ccbe). None of the callers of 0x61f820 is a body shop
 * list, so its hoods and trunks stay shut. */
static inline unsigned showroom_open_panels(unsigned slot) {
    if(slot==9 || slot==68 || slot==155)
        return (1u<<CAR_HOOD)|(1u<<CAR_HOOD_LEFT)|(1u<<CAR_HOOD_RIGHT);
    if(slot==160)return (1u<<CAR_DOOR_LEFT)|(1u<<CAR_DOOR_RIGHT);
    if((slot>=34 && slot<=46) || slot==72 || slot==157)
        return 1u<<CAR_TRUNK;
    return 0;
}

static void showroom_split_undersides(const unsigned char *data,long len,
                                      const char *car_name,int hood,N2Scene *car,
                                      const uint32_t *keys,int nkeys) {
    if(hood<122 || hood>126)return;
    const int first=car->count;
    ShowroomObject object={.walk={.scene=car,.exact_object=1,.keys=keys,.nkeys=nkeys}};
    static const char *const sides[]={"LEFT","RIGHT"};
    for(int side=0;side<2;side++) {
        char name[64];
        snprintf(name,sizeof name,"%s_KIT%02d_HOOD_UNDER_%s_A",car_name,hood-101,sides[side]);
        object.key=cd_hash(name);
        int start=car->count;
        asset_chunks_walk(data,0,len,showroom_load_object,&object);
        if(start==car->count) {
            for(int i=first;i<car->count;i++) {
                free(car->meshes[i].verts);
                free(car->meshes[i].idx);
                free(car->meshes[i].vcol);
            }
            car->count=first;
            return;
        }
        for(int i=start;i<car->count;i++) {
            car->meshes[i].car_under=1;
            car->meshes[i].showroom_panel=(unsigned char)(CAR_HOOD_LEFT+side+1);
        }
    }
    int kept=0;
    for(int i=0;i<car->count;i++) {
        N2Mesh *mesh=car->meshes+i;
        if(i<first && mesh->car_under) {
            free(mesh->verts);
            free(mesh->idx);
            free(mesh->vcol);
        } else car->meshes[kept++]=*mesh;
    }
    car->count=kept;
}

enum { FE_AUDIO_FIRST = 35, FE_AUDIO_COUNT = 12 };
#define FE_AUDIO_SKIN 0xa2a8f605u

static int showroom_audio_frame(const unsigned char *data,long len,long layout,
                                 unsigned slot,float frame[16]) {
    if(slot>=FE_AUDIO_COUNT)return 0;
    char name[32];
    snprintf(name,sizeof name,"MARKER_AUDIO_COMP_%u",slot);
    return fe_showroom_marker(data,len,layout,cd_hash(name),frame);
}

static uint32_t showroom_audio_empty(unsigned slot,int painted) {
    /* 0x630c32–0x630c83 selects a size in marker order. */
    static const unsigned char sizes[]={0,0,1,1,2,2,0,0,0,0,1,1};
    static const char *const names[]={"SMALL","MEDIUM","LARGE"};
    if(slot>=sizeof sizes)return 0;
    uint32_t key=cd_hash_continue(cd_hash("AUDIO_COMP_EMPTY_"),names[sizes[slot]]);
    return cd_hash_continue(key,painted?"_PAINT_A":"_A");
}

static void showroom_attach_audio(const char *root,const unsigned char *data,long len,
                                  const uint32_t keys[FE_AUDIO_COUNT],int painted,N2Scene *car) {
    long layout=0;
    for(int i=0;i<car->count;i++) {
        const N2Mesh *mesh=car->meshes+i;
        if(mesh->car_part!=N2_PART_AUDIO+1)continue;
        float frame[16];
        for(unsigned slot=0;slot<FE_AUDIO_COUNT;slot++)
            if(showroom_audio_frame(data,len,mesh->car_source,slot,frame)) {
                layout=mesh->car_source;
                break;
            }
        if(layout)break;
    }
    if(!layout)return;
    char path[1024];
    snprintf(path,sizeof path,"%s/CARS/AUDIO/GEOMETRY.BIN",root);
    long bytes=0;
    unsigned char *geometry=n2_read_file(path,&bytes);
    if(!geometry)return;
    const uint32_t audio_skin=FE_AUDIO_SKIN;
    ShowroomObject object={.walk={.scene=car,.keys=&audio_skin,.nkeys=1,.exact_object=1}};
    for(unsigned slot=0;slot<FE_AUDIO_COUNT;slot++) {
        float frame[16];
        if(!showroom_audio_frame(data,len,layout,slot,frame))continue;
        int first=car->count;
        object.key=keys[slot];
        if(object.key)asset_chunks_walk(geometry,0,bytes,showroom_load_object,&object);
        if(first==car->count) {
            object.key=showroom_audio_empty(slot,painted);
            asset_chunks_walk(geometry,0,bytes,showroom_load_object,&object);
        }
        for(int i=first;i<car->count;i++) {
            N2Mesh *mesh=car->meshes+i;
            n2_car_transform(mesh,frame,0);
            mesh->car_source=0;
            mesh->car_part=N2_PART_AUDIO+1;
            mesh->car_audio_lit=1;
        }
    }
    free(geometry);
}

/* 0x615869–0x615902 selects the front and rear running-light sockets.
 * The centre brake socket has zero gain with null FE racing state. */
static const uint32_t fe_showroom_lamp_socket[2][2] = {
    {0x9db90133u,0xd09091c6u}, {0x31a66786u,0xbf700a79u}
};

static int fe_showroom_lamp_frame(const unsigned char *data,long len,const N2Scene *car,
                                  int rear,int side,float frame[16])
{
    unsigned part=(rear?N2_PART_TAILLIGHT:N2_PART_HEADLIGHT)+1;
    uint32_t key=fe_showroom_lamp_socket[rear][side];
    for(int i=0;i<car->count;i++)
        if(car->meshes[i].car_part==part &&
           fe_showroom_marker(data,len,car->meshes[i].car_source,key,frame))return 1;
    return n2_car_socket_frame(data,len,car,key,frame,1)>0;
}

enum { N2_LAMP_FRONT_0, N2_LAMP_FRONT_1, N2_LAMP_REAR_0,
       N2_LAMP_REAR_1, N2_LAMP_CENTRE, N2_LAMP_COUNT };
typedef struct {
    int present;
    float position[3], axis[3];
} N2CarLampSocket;

/* The selector at 0x615869-0x615902 uses these five hashes. The flare
 * facing calculation uses frame +0x20, its third basis vector. Positions
 * and unit axes are in the loaded car's model space. */
static void n2_car_lamp_sockets(const unsigned char *data,long len,const N2Scene *car,
                                N2CarLampSocket out[N2_LAMP_COUNT]) {
    static const uint32_t keys[N2_LAMP_COUNT]={0x9db90133u,0xd09091c6u,
        0x31a66786u,0xbf700a79u,0xa2a2fc7cu};
    memset(out,0,sizeof(*out)*N2_LAMP_COUNT);
    if(!data || !car)return;
    for(int i=0;i<N2_LAMP_COUNT;i++) {
        float frame[16];
        int found=0;
        unsigned part=(i<2?N2_PART_HEADLIGHT:N2_PART_TAILLIGHT)+1;
        for(int j=0;j<car->count && !found;j++)
            if(car->meshes[j].car_part==part)
                found=fe_showroom_marker(data,len,car->meshes[j].car_source,keys[i],frame);
        if(!found)found=n2_car_socket_frame(data,len,car,keys[i],frame,1)>0;
        if(!found)continue;
        float norm=hypotf(hypotf(frame[8],frame[9]),frame[10]);
        if(!isfinite(norm) || norm<1e-6f)continue;
        out[i].present=1;
        for(int k=0;k<3;k++) {
            out[i].position[k]=frame[12+k];
            out[i].axis[k]=frame[8+k]/norm;
        }
    }
}

static void fe_showroom_bulb_rgb(const CdVisualPart *part, int preview, uint8_t rgb[3])
{
    /* 0x635d8b is the null-part fallback. The shop's Stock offer
       represents the type-56 STOCK row at GLOBALB.BUN:0x73154a. */
    static const uint8_t stock[] = {100,95,75}, missing[] = {144,170,144};
    memcpy(rgb,part?part->rgb:preview?stock:missing,3);
}

typedef struct {
    int level;
    double phase;
    float corner[4];
} FeShowroomHydraulics;

static float showroom_hydraulic_wave(double phase)
{
    /* 0x43c350 / 0x43c2b0, shared in retail_sin16.h. */
    return retail_sin16(phase);
}

static float showroom_hydraulics_step(FeShowroomHydraulics *state,int level,
                                      const float suspension[2],float dt,float wheel_lift[4])
{
    /* Level records at 0x7f6978, 0x7f6a8c and 0x7f6ba0. Each corner
       sums its enabled amplitude/frequency/phase/bias terms. */
    static const float terms[2][4][3][4]={
        {
            {{1,.5f,0,-.25f},{1,2.123f,40,0}},
            {{1,.678f,40,-.25f},{1,2,0,0}}
        },{
            {{1,.9f,0,-.15f},{1,.5f,36,0},{-1,.4f,0,-1}},
            {{1,.9f,40,-.15f},{1,.5f,10,0},{-1,.4f,0,-1}},
            {{1,.8f,40,0},{0},{1,.4f,0,-1}},
            {{1,.8f,0,0},{0},{1,.4f,0,-1}}
        }
    };
    float base[4]={0},target[4]={0};
    float step=dt*.25f,extra=0.f;
    if(level<0 || level>3)level=0;
    if(!isfinite(dt) || dt<0)dt=0;
    if(level!=state->level)state->phase=0;
    /* 0x4a6138–0x4a61ab adds the two axle offsets to the level base. */
    if(level)for(int i=0;i<4;i++)
        base[i]=(level<3?.01f:0.f)+(isfinite(suspension[i/2])?suspension[i/2]:0.f);

    int settle=0;
    if(state->level!=level && (level==3 || state->level==3)) {
        for(int i=0;i<4;i++)settle|=state->corner[i]>base[i];
    }
    if(settle) {
        memcpy(target,base,sizeof target);
        step=dt*(level==3?2.f:3.f);
        extra=level==3?10.f:.15f;
    } else if(level) {
        for(int i=0;i<4;i++) {
            float wave=0.f;
            if(level<3)for(int j=0;j<3;j++) {
                const float *term=terms[level-1][i][j];
                if(term[0])wave+=term[0]*showroom_hydraulic_wave(state->phase*term[1]+term[2])+term[3];
            }
            target[i]=(level<3 && wave>0.f?1.f:0.f)+base[i];
        }
        float combined[4];
        memcpy(combined,target,sizeof combined);
        for(int i=0;i<4;i++)
            target[i]=base[i]+(level<3?.1f:.5f)*fminf(1.f,combined[i]-.1f*combined[i^2]);
        step=dt*(level<3?.4f:2.f);
        extra=level<3?1.f:.15f;
        state->phase+=dt*(level==2?5.:4.);
    }
    /* 0x4a6483–0x4a64e7 approaches the targets at a fixed rate.
       0x4a7037–0x4a7082 keeps wheels planted up to the lift threshold. */
    float threshold=extra+fminf(fminf(base[0],base[1]),fminf(base[2],base[3]));
    float lift=0.f;
    for(int i=0;i<4;i++) {
        float delta=target[i]-state->corner[i];
        state->corner[i]+=fminf(step,fmaxf(-step,delta));
        wheel_lift[i]=fmaxf(0.f,state->corner[i]-threshold);
        lift+=state->corner[i];
    }
    if(!settle)state->level=level;
    return lift*.25f;
}

/* 0x4a6bfa–0x4a6d8c uses the summed diagonals of the raised hubs to
   orient the chassis. The wheels stay on their separate level matrices. */
static void showroom_hydraulic_up(const FeShowroomHydraulics *state,
                                   const float wheel[4][16],float heading,float up[3])
{
    float along[3]={0},across[3]={0};
    for(int k=0;k<4;k++)for(int c=0;c<3;c++) {
        float value=c==2?state->corner[k]:wheel[k][12+c];
        along[c]+=(k<2?value:-value);
        across[c]+=(k%2==0?value:-value);
    }
    float normal[3]={
        along[1]*across[2]-along[2]*across[1],
        along[2]*across[0]-along[0]*across[2],
        along[0]*across[1]-along[1]*across[0]
    };
    float length=hypotf(hypotf(normal[0],normal[1]),normal[2]);
    if(length<=0 || !isfinite(length))return;
    if(normal[2]<0)length=-length;
    float cs=cosf(heading),sn=sinf(heading);
    up[0]=(cs*normal[0]-sn*normal[1])/length;
    up[1]=(sn*normal[0]+cs*normal[1])/length;
    up[2]=normal[2]/length;
}

enum { FE_NEON_UNDER, FE_NEON_ENGINE, FE_NEON_CABIN, FE_NEON_TRUNK, FE_NEON_COUNT };
enum { FE_NEON_PAIRS = 9 };
typedef struct { float end[2][3]; } FeNeonPair;
typedef struct { FeNeonPair pair[FE_NEON_COUNT][FE_NEON_PAIRS]; int count[FE_NEON_COUNT]; } FeNeonMarkers;

static int fe_showroom_neon_pairs(const unsigned char *data, long len, long object,
                                  const char *prefix, int numbered_first, int limit, FeNeonPair *pairs) {
    int count = 0;
    for (int i = 0; i < limit; i++) {
        float a[16], b[16];
        char name[48];
        if (numbered_first) snprintf(name,sizeof name,"%s_NEON_%d_START",prefix,i);
        else snprintf(name,sizeof name,"%s_NEON_START_%d",prefix,i);
        if (!fe_showroom_marker(data,len,object,cd_hash(name),a)) continue;
        if (numbered_first) snprintf(name,sizeof name,"%s_NEON_%d_END",prefix,i);
        else snprintf(name,sizeof name,"%s_NEON_END_%d",prefix,i);
        if (!fe_showroom_marker(data,len,object,cd_hash(name),b)) continue;
        memcpy(pairs[count].end[0],a+12,3*sizeof(float));
        memcpy(pairs[count].end[1],b+12,3*sizeof(float));
        count++;
    }
    return count;
}

static FeNeonMarkers fe_showroom_neon_markers(const unsigned char *data, long len,
                                              const N2Scene *car, int wide, int cabin_level) {
    long base=fe_showroom_base_object(data,len,car), engine=0, trunk=0, widebody=0, under[3]={0};
    for (int i = 0; i < car->count; i++) {
        const N2Mesh *mesh = car->meshes+i;
        if (!mesh->car_source) continue;
        char name[64];
        n2_car_source_name(data,len,mesh,name);
        if (strstr(name,"_KITW") && strstr(name,"_BODY")) widebody=mesh->car_source;
        switch (mesh->car_part) {
        case N2_PART_FRONT+1: under[0]=mesh->car_source; break;
        case N2_PART_SKIRT+1: under[1]=mesh->car_source; break;
        case N2_PART_REAR+1: under[2]=mesh->car_source; break;
        case N2_PART_ENGINE+1: engine=mesh->car_source; break;
        case N2_PART_AUDIO+1: trunk=mesh->car_source; break;
        }
    }
    FeNeonMarkers markers={0};
    static const char *const names[]={"FRONT","SIDE","REAR"};
    for (int i=0;i<3;i++)
        markers.count[FE_NEON_UNDER] += fe_showroom_neon_pairs(data,len,wide?widebody:under[i],
            names[i],1,3,markers.pair[FE_NEON_UNDER]+markers.count[FE_NEON_UNDER]);
    static const int cabin_count[]={0,1,3,6};
    markers.count[FE_NEON_ENGINE]=fe_showroom_neon_pairs(data,len,engine,
        "ENGINE",0,5,markers.pair[FE_NEON_ENGINE]);
    markers.count[FE_NEON_TRUNK]=fe_showroom_neon_pairs(data,len,trunk,
        "MARKER_TRUNK",0,4,markers.pair[FE_NEON_TRUNK]);
    if (cabin_level>=1 && cabin_level<=3)
        markers.count[FE_NEON_CABIN]=fe_showroom_neon_pairs(data,len,base,
            "CABIN",0,cabin_count[cabin_level],markers.pair[FE_NEON_CABIN]);
    return markers;
}
/* 0x6227ce–0x622a83 derives pulse colour before submitting the strip and
 * the projected sheet. The showroom substitutes its FE delta for the FE clock. */
static void fe_showroom_neon_colour(const CdNeonColour *part, float time, float rgb[3], int *alpha) {
    /* 0x57a091 updates the FE clock in 4000 Hz units; 0x6227e5
       multiplies those units by .00025. */
    float phase=fabsf(sinf(time*4.7f));
    for(int i=0;i<3;i++)
        rgb[i]=fminf(254.f,part->rgba[i]+truncf(phase*(part->rgba2[i]-part->rgba[i])))/255.f;
    *alpha=(int)fminf(254.f,part->rgba[3]+truncf(phase*(part->rgba2[3]-part->rgba[3]))+
                      truncf(1.2f*fabsf(sinf(time*6.1f)*sinf(time*7.2f))));
}

#endif
