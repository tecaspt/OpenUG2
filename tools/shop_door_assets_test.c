/* Installed placements, without a renderer or a window. */
#include "career_data.h"
#include "world.h"
#include "world_scenery.h"
#include "shop_door.h"
#include "door_anim.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { N2Mesh *mesh; float *closed; size_t bytes; } SavedDoor;
static int contains(const uint64_t *ids,int count,uint64_t id) {
    for(int i=0;i<count;i++)if(ids[i]==id)return 1;
    return 0;
}
int main(int argc,char **argv) {
    const char *data=argc>1?argv[1]:getenv("OPENUG2_DATA");
    if(!data){fprintf(stderr,"Usage: shop_door_assets_test DATAROOT\n");return 2;}
    CareerData *cd=calloc(1,sizeof *cd);WorldNeighborhood *nb=calloc(1,sizeof *nb);assert(cd && nb);
    assert(cd_load(cd,data));
    char path[1024],root[1024];snprintf(path,sizeof path,"%s/TRACKS/L4RA.BUN",data);
    long length=0;unsigned char *bundle=n2_read_file(path,&length);
    DoorAnim clip;
    assert(bundle && length>0 && shop_door_load(bundle,(size_t)length));
    assert(door_anim_load(&clip,bundle,(size_t)length));free(bundle);
    snprintf(root,sizeof root,"%s/TRACKS",data);
    WLoadOptions opt={.enabled=1,.focus_x=0,.focus_y=0,.view_radius=6000,.scenery_markers=WG_MARKERS_NONE};
    assert(world_neighborhood_load(nb,root,"STREAML4RA",&opt));
    N2Scene *scene=&nb->scene;
    SavedDoor *saved=calloc((size_t)scene->count,sizeof *saved);assert(saved);
    int count=0;
    for(int i=0;i<scene->count;i++) {
        N2Mesh *m=&scene->meshes[i];
        if(!m->prop_door || !m->verts || m->nverts<=0)continue;
        size_t bytes=(size_t)m->nverts*5*sizeof(float);
        saved[count]=(SavedDoor){m,malloc(bytes),bytes};assert(saved[count].closed);
        memcpy(saved[count].closed,m->verts,bytes);count++;
    }
    assert(count>0);
    int bound=0,unbound=0,opening=0,marked=0;
    for(int i=0;i<cd->nshop;i++) {
        const CdShop *shop=&cd->shop[i];int marker=cd_find_marker(cd,shop->hash);
        if(marker<0){printf("SKIP %s missing marker\n",shop->name);unbound++;continue;}
        marked++;
        if(!shop_door_bind(scene,shop->zone_hash)) {
            printf("SKIP %s zone=%08x no unique door\n",shop->name,shop->zone_hash);unbound++;continue;
        }
        /* In three shops the unused static rows increase in Z from A to D.
         * Their animated nodes must still carry A at the top and D below C. */
        float top[4]={-INFINITY,-INFINITY,-INFINITY,-INFINITY};
        for(int j=0;j<count;j++) {
            N2Mesh *m=saved[j].mesh;
            if(m->door_zone!=shop->zone_hash)continue;
            int panel=0;
            while(panel<4 && door_anim_panel_model(&clip,panel)!=m->world_model_key)panel++;
            assert(panel<4);
            for(int v=0;v<m->nverts;v++)top[panel]=fmaxf(top[panel],m->verts[5*v+2]);
        }
        for(int p=0;p<4;p++)assert(isfinite(top[p]) && (!p || top[p]<top[p-1]));
        uint64_t changed[4]={0};int nchanged=0;
        shop_door_set_open(1);
        for(int j=0;j<count;j++) {
            N2Mesh *m=saved[j].mesh;shop_door_update_mesh(m);
            assert((m->door_zone==shop->zone_hash)==(memcmp(m->verts,saved[j].closed,saved[j].bytes)!=0));
            for(int v=0;v<m->nverts;v++) {
                for(int a=0;a<3;a++)assert(isfinite(m->verts[5*v+a]));
                assert(!memcmp(m->verts+5*v+3,saved[j].closed+5*v+3,2*sizeof(float)));
            }
            if(memcmp(m->verts,saved[j].closed,saved[j].bytes) && !contains(changed,nchanged,m->placement_id)) {
                assert(m->placement_id && nchanged<4);changed[nchanged++]=m->placement_id;
            }
        }
        assert(nchanged==4);
        for(int j=0;j<count;j++)if(!contains(changed,nchanged,saved[j].mesh->placement_id))
            assert(!memcmp(saved[j].mesh->verts,saved[j].closed,saved[j].bytes));
        assert(shop_door_bind(scene,shop->zone_hash));
        for(int j=0;j<count;j++) {
            shop_door_update_mesh(saved[j].mesh);
            if(contains(changed,nchanged,saved[j].mesh->placement_id))
                assert(memcmp(saved[j].mesh->verts,saved[j].closed,saved[j].bytes));
            else assert(!memcmp(saved[j].mesh->verts,saved[j].closed,saved[j].bytes));
        }
        shop_door_set_open(0);
        for(int j=0;j<count;j++) {shop_door_update_mesh(saved[j].mesh);assert(!memcmp(saved[j].mesh->verts,saved[j].closed,saved[j].bytes));}
        if(!strcmp(shop->name,"CC_CAR_LOT_1"))opening=1;
        bound++;printf("PASS %s zone=%08x four placements\n",shop->name,shop->zone_hash);
    }
    printf("door shops bound=%d skipped=%d meshes=%d opening=%d\n",bound,unbound,count,opening);
    shop_door_forget(scene->meshes,scene->count);
    for(int i=0;i<count;i++)free(saved[i].closed);
    free(saved);world_neighborhood_free(nb);free(nb);free(cd);
    return opening && bound==marked && bound==23 && count==92 ? 0 : 1;
}
