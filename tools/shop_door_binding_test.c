#include "door_anim.h"
#include "shop_door.h"
#include "nfsu2.h"

#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { PANEL_VERTS = 4, PANEL_FLOATS = PANEL_VERTS * 5, ZONE_SHOP = 0xffcc6a4b };
static const float marker_x = -719.997f, marker_y = -876.376f;
static float verts[10][PANEL_FLOATS], original[10][PANEL_FLOATS];
static N2Mesh meshes[10];

static void mesh_init(int i, uint32_t model, uint64_t placement, float x, float y, float z,
                      int door, uint32_t base_model) {
    float p[4][3]={{x-.5f,y-.5f,z},{x+.5f,y-.5f,z},{x+.5f,y+.5f,z},{x-.5f,y+.5f,z}};
    for(int v=0;v<4;v++) {
        memcpy(verts[i]+v*5,p[v],3*sizeof(float));
        verts[i][v*5+3]=.125f*(v+1); verts[i][v*5+4]=.875f-.125f*v;
    }
    memcpy(original[i],verts[i],sizeof verts[i]);
    meshes[i]=(N2Mesh){.verts=verts[i],.nverts=PANEL_VERTS,.world_model_key=model,
        .world_base_model_key=base_model,.placement_id=placement,.prop_id=placement+1000,
        .prop_door=(unsigned char)door,.door_zone=ZONE_SHOP};
}

static void reset_scene(const uint32_t model[4]) {
    memset(meshes,0,sizeof meshes);
    for(int i=0;i<4;i++)mesh_init(i,model[i],100+i,marker_x,marker_y,23.673f-1.494f*i,1,model[i]);
    /* Only the union of these two material slices contains the pivot. */
    mesh_init(0,model[0],100,marker_x-.8f,marker_y,23.673f,1,model[0]);
    mesh_init(4,model[0],100,marker_x+.8f,marker_y,23.673f,1,model[0]);
    meshes[2].world_model_key=0; /* an alternate LOD keeps its base model key */
    for(int i=5;i<9;i++) {
        mesh_init(i,model[i-5],200+i,marker_x+500,marker_y+500,23.673f-1.494f*(i-5),1,model[i-5]);
        meshes[i].door_zone=ZONE_SHOP+1;
    }
    /* Nearby non-door with a valid base key must not be animated. */
    mesh_init(9,0xdeadbeefu,900,marker_x,marker_y,23.673f,0,model[0]);
}

static void unchanged(int i) { assert(!memcmp(meshes[i].verts,original[i],sizeof original[i])); }
static int moved(int i) { return memcmp(meshes[i].verts,original[i],sizeof original[i])!=0; }
static void forget(void) { shop_door_forget(meshes,10); }

int main(void) {
    const char *root=getenv("OPENUG2_DATA");if(!root)root="data";
    char path[1024];snprintf(path,sizeof path,"%s/TRACKS/L4RA.BUN",root);
    long length=0;unsigned char *bundle=n2_read_file(path,&length);
    if(!bundle || length<=0) { free(bundle); puts("shop_door_binding_test: SKIP (L4RA.BUN absent)"); return 0; }
    DoorAnim anim={0};assert(door_anim_load(&anim,bundle,(size_t)length));
    assert(shop_door_load(bundle,(size_t)length));
    uint32_t model[4];for(int i=0;i<4;i++)model[i]=door_anim_panel_model(&anim,i);
    free(bundle);
    for(int i=0;i<4;i++)assert(model[i] && shop_door_model(model[i]));

    reset_scene(model);N2Scene scene={.meshes=meshes,.count=10,.cap=10};
    assert(shop_door_bind(&scene,ZONE_SHOP));
    shop_door_set_open(1);
    unsigned before[10];for(int i=0;i<10;i++)before[i]=meshes[i].prop_revision;
    for(int i=0;i<10;i++)shop_door_update_mesh(&meshes[i]);
    for(int i=0;i<4;i++)assert(moved(i) && meshes[i].prop_revision==before[i]+1);
    assert(moved(4) && meshes[4].prop_revision==before[4]+1); /* split slice */
    for(int i=5;i<10;i++) { unchanged(i); assert(meshes[i].prop_revision==before[i]); }

    /* Rebind while open; it must not treat the moving bounds as the closed source. */
    assert(shop_door_bind(&scene,ZONE_SHOP));
    for(int i=0;i<10;i++)shop_door_update_mesh(&meshes[i]);
    assert(moved(0) && moved(4));
    shop_door_set_open(0);
    for(int i=0;i<10;i++)shop_door_update_mesh(&meshes[i]);
    for(int i=0;i<5;i++) { unchanged(i); assert(meshes[i].prop_revision>=before[i]+2); }
    for(int i=5;i<10;i++)unchanged(i);

    /* Failed binds disable the old selection; its next update restores closed bytes. */
    shop_door_set_open(1);
    for(int i=0;i<4;i++)shop_door_update_mesh(&meshes[i]);
    assert(moved(0));
    assert(!shop_door_bind(&scene,0x12345678));
    shop_door_update_mesh(&meshes[0]);unchanged(0);
    assert(!shop_door_bind(NULL,ZONE_SHOP));
    shop_door_update_mesh(&meshes[1]);unchanged(1);

    /* Missing panel and a second distinct placement at the same pivot are ambiguous. */
    forget();reset_scene(model);scene=(N2Scene){.meshes=meshes,.count=3,.cap=10};
    assert(!shop_door_bind(&scene,ZONE_SHOP));
    reset_scene(model);mesh_init(5,model[0],777,marker_x,marker_y,18.0f,1,model[0]);
    scene=(N2Scene){.meshes=meshes,.count=6,.cap=10};
    assert(!shop_door_bind(&scene,ZONE_SHOP));

    /* Different panel A-D static order is identified by model, not Z ordering. */
    reset_scene(model);mesh_init(1,model[1],101,marker_x,marker_y,19.191f,1,model[1]);
    scene=(N2Scene){.meshes=meshes,.count=10,.cap=10};
    assert(shop_door_bind(&scene,ZONE_SHOP));
    for(int i=0;i<4;i++)assert(meshes[i].door_zone==ZONE_SHOP);
    shop_door_forget(meshes,10);

    /* Zone is required on all four panel identities, independent of static order. */
    reset_scene(model);meshes[2].door_zone=ZONE_SHOP+1;
    assert(!shop_door_bind(&scene,ZONE_SHOP));
    shop_door_forget(meshes,10);

    /* Placement lookup unions source slices; each individual split misses. */
    reset_scene(model);
    N2Mesh slices[2]={meshes[0],meshes[4]};N2Scene model_scene={.meshes=slices,.count=2,.cap=2};
    float placement[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},out[16];
    N2Scene one={.meshes=slices,.count=1,.cap=1};
    assert(!shop_door_place(&one,model[0],placement,out));
    one.meshes=slices+1;assert(!shop_door_place(&one,model[0],placement,out));
    assert(shop_door_place(&model_scene,model[0],placement,out)==ZONE_SHOP);
    assert(fabsf(out[12]-marker_x)<.002f && fabsf(out[13]-marker_y)<.002f &&
           fabsf(out[14]-23.673f)<.002f);
    placement[14]=10;
    assert(shop_door_place(&model_scene,model[0],placement,out)==ZONE_SHOP);
    assert(fabsf(out[12]-marker_x)<.002f && fabsf(out[13]-marker_y)<.002f &&
           fabsf(out[14]-23.673f)<.002f);
    placement[12]=1000;
    assert(!shop_door_place(&model_scene,model[0],placement,out));
    placement[12]=0;placement[0]=NAN;
    assert(!shop_door_place(&model_scene,model[0],placement,out));
    assert(!shop_door_place(&model_scene,model[0],NULL,out));
    assert(!shop_door_place(NULL,model[0],placement,out));
    assert(!shop_door_place(&model_scene,model[0],(const float[16]){1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1},NULL));
    assert(!shop_door_place(&model_scene,0xdeadbeefu,placement,out));
    shop_door_forget(meshes,10);

    reset_scene(model);meshes[2].door_zone=0;
    assert(!shop_door_bind(&scene,ZONE_SHOP));
    shop_door_forget(meshes,10);
    puts("shop_door_binding_test: PASS");
    return 0;
}
