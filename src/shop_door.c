/* Each shop uses the same four panel models. The active zone's animation
 * pivots select one door independently of the car and camera marker. */
#include "shop_door.h"
#include "door_anim.h"
#include "career_data.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t door_models[4] = {0x10246183u, 0x142ef2a4u, 0x183983c5u, 0x1c4414e6u}; /* A..D */
static DoorAnim door;
static DoorAnimZone zones[CD_MAX_ZONES];
static int zone_count;
static uint32_t bound_zone;
static uint64_t selected[DOOR_ANIM_PANELS];
static float door_open;
static int door_logged_open;
typedef struct { const float *verts; int nverts; float *closed; float applied; uint32_t zone; } DoorMesh;
static DoorMesh *meshes;
static int nmeshes,cap;

int shop_door_model(uint32_t key) {
    for (int i = 0; i < DOOR_ANIM_PANELS; i++) if (key == door_models[i]) return 1;
    return 0;
}
int shop_door_load(const unsigned char *l4ra, size_t size) {
    bound_zone=0;door_open=0;door_logged_open=0;
    zone_count=door_anim_load_zones(&door,l4ra,size,zones,CD_MAX_ZONES);
    return zone_count>0;
}
void shop_door_set_open(float open01) {
    door_open=!isfinite(open01) || open01<0 ? 0 : open01>1 ? 1 : open01;
}
void shop_door_forget(const N2Mesh *ms, int count) {
    for (int i = 0; i < nmeshes;) {
        int gone = 0;
        for (int k = 0; k < count && !gone; k++) gone = ms[k].prop_door && ms[k].verts == meshes[i].verts;
        if (gone) { free(meshes[i].closed); meshes[i] = meshes[--nmeshes]; } else i++;
    }
    if(!nmeshes) { free(meshes);meshes=NULL;cap=0; }
}
static DoorMesh *cached(const N2Mesh *m) {
    /* The vertex buffer survives moves of the scene's mesh array. */
    for(int i=0;i<nmeshes;i++)
        if(meshes[i].verts==m->verts && meshes[i].nverts==m->nverts)return meshes+i;
    return NULL;
}
static int panel_index(const N2Mesh *m) {
    for(int i=0;i<DOOR_ANIM_PANELS;i++)
        if(m->world_model_key==door_models[i] || m->world_base_model_key==door_models[i])return i;
    return -1;
}

/* The static model supplies geometry only. Three sets of scenery panels
 * even have the opposite vertical order to the animated nodes. Use combined
 * material bounds to identify a unique source in XY, then place the model
 * directly at the named channel's key zero (M9-NIS section 8). */
uint32_t shop_door_place(const N2Scene *model,uint32_t key,const float placement[16],float out[16]) {
    if(!model || !model->meshes || model->count<=0 || !placement || !out || !zone_count)return 0;
    int panel=0;
    while(panel<DOOR_ANIM_PANELS && door_models[panel]!=key)panel++;
    if(panel==DOOR_ANIM_PANELS)return 0;
    for(int a=0;a<16;a++)if(!isfinite(placement[a]))return 0;
    float lo[2]={INFINITY,INFINITY},hi[2]={-INFINITY,-INFINITY};
    for(int j=0;j<model->count;j++) {
        const N2Mesh *m=model->meshes+j;
        if(!m->verts || m->nverts<=0)return 0;
        const float *v=m->verts;
        for(int i=0;i<m->nverts;i++,v+=5) {
            for(int c=0;c<2;c++) {
                float p=placement[c]*v[0]+placement[4+c]*v[1]+placement[8+c]*v[2]+placement[12+c];
                if(!isfinite(p))return 0;
                lo[c]=fminf(lo[c],p);hi[c]=fmaxf(hi[c],p);
            }
        }
    }
    uint32_t found=0;
    float pose[16];
    for(int i=0;i<zone_count;i++) {
        if(!door_anim_closed(&door,zones+i,panel,pose))continue;
        if(pose[12]<lo[0] || pose[12]>hi[0] || pose[13]<lo[1] || pose[13]>hi[1])continue;
        if(found)return 0;
        found=zones[i].zone;memcpy(out,pose,sizeof pose);
    }
    return found;
}

int shop_door_bind(const N2Scene *scene,uint32_t zone) {
    bound_zone=0;
    if(!zone_count || !scene || !scene->meshes ||
       !door_anim_select(&door,zones,zone_count,zone))return 0;
    uint64_t id[DOOR_ANIM_PANELS]={0};
    for(int j=0;j<scene->count;j++) {
        const N2Mesh *m=scene->meshes+j;
        if(!m->prop_door || m->door_zone!=zone)continue;
        int panel=panel_index(m);
        if(panel<0 || !m->placement_id || !m->verts || m->nverts<=0)return 0;
        if(id[panel] && id[panel]!=m->placement_id)return 0;
        for(int i=0;i<DOOR_ANIM_PANELS;i++)
            if(i!=panel && id[i]==m->placement_id)return 0;
        id[panel]=m->placement_id;
    }
    for(int i=0;i<DOOR_ANIM_PANELS;i++)if(!id[i])return 0;
    memcpy(selected,id,sizeof id);bound_zone=zone;
    return 1;
}
static DoorMesh *remember_closed(N2Mesh *m) {
    if (nmeshes == cap) {
        int n = cap ? cap * 2 : 16; DoorMesh *g = realloc(meshes, (size_t)n * sizeof *g);
        if (!g) return NULL;
        meshes = g; cap = n;
    }
    size_t size=(size_t)m->nverts*5*sizeof(float);
    float *closed=malloc(size);
    if(!closed)return NULL;
    memcpy(closed,m->verts,size);
    meshes[nmeshes]=(DoorMesh){.verts=m->verts,.nverts=m->nverts,.closed=closed};
    return meshes+nmeshes++;
}
int shop_door_update_mesh(N2Mesh *m) {
    if(!m || !m->prop_door || !m->verts || m->nverts<=0)return 0;
    int panel=panel_index(m);
    DoorMesh *d=cached(m);
    if(!bound_zone || m->door_zone!=bound_zone || panel<0 || selected[panel]!=m->placement_id || door_open==0) {
        if(!d || d->applied==0)return 0;
        memcpy(m->verts,d->closed,(size_t)d->nverts*5*sizeof(float));
        d->applied=0;m->prop_revision++;
        return 1;
    }
    if(!d)d=remember_closed(m);
    if(!d || (d->zone==bound_zone && d->applied==door_open))return 0;
    float mat[16];door_anim_pose(&door,panel,door_open_to_key(door_open),mat);
    for(int v=0;v<m->nverts;v++) {
        const float *c=d->closed+v*5; float *out=m->verts+v*5;
        for(int a=0;a<3;a++)out[a]=mat[a]*c[0]+mat[4+a]*c[1]+mat[8+a]*c[2]+mat[12+a];
    }
    if(door_open==1 && !door_logged_open) {
        door_logged_open=1;
        printf("shop door: open, panel %c vertex 0 at (%.2f %.2f %.2f)\n",'A'+panel,m->verts[0],m->verts[1],m->verts[2]);
    }
    d->zone=bound_zone;d->applied=door_open;m->prop_revision++;
    return 1;
}
