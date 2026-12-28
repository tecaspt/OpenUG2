/* Inventory the installed player-car glass and trunk-audio geometry.
 * Usage: car_glass_check DATA_ROOT [--details] [--before]
 */
#include "nfsu2.h"
#include "car_lighting.h"
#include "render_params.h"
#include "fe_showroom_car.h"
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

/* Run the same regression against an archived pre-fix loader. */
#ifdef CAR_GLASS_BASELINE
#define AUDIO_LIT(mesh) 0
#define cl_audio_light_scale(p, role, open) ((void)0)
#else
#define AUDIO_LIT(mesh) ((mesh)->car_audio_lit)
#endif

static int shared_parts(const char *name) {
    static const char *const parts[] = {
        "AUDIO", "BRAKES", "EXHAUST", "PLATES", "ROOF", "WHEELS", "SPOILER",
        "SPOILER_HATCH", "SPOILER_SUV", "MIRRORS_BODY", "MIRRORS_HUMMER",
        "MIRRORS_POST", "MIRRORS_SUV"
    };
    for (size_t i = 0; i < sizeof parts / sizeof *parts; i++)
        if (!strcmp(name, parts[i])) return 1;
    return 0;
}

static int name_cmp(const void *a, const void *b) {
    return strcmp((const char *)a, (const char *)b);
}

static int path(char *out, size_t cap, const char *root, const char *name, const char *file) {
    int n = name ? snprintf(out, cap, "%s/CARS/%s/%s", root, name, file)
                 : snprintf(out, cap, "%s/%s", root, file);
    return n >= 0 && (size_t)n < cap;
}

static int has_key(const uint32_t *keys, int count, uint32_t key) {
    for (int i = 0; i < count; i++) if (keys[i] == key) return 1;
    return 0;
}

typedef struct { const char *car; int objects,stock_regular,bad; } AudioSources;
static int audio_source(const unsigned char *data,uint32_t tag,long beg,long end,void *context) {
    AudioSources *sources=context;
    if(tag!=0x80134010u)return (tag>>28)==8;
    N2Leaf header[4];int count=0;
    n2_find_leaves(data,beg,end,0x00134011u,header,&count,4);
    for(int h=0;h<count;h++) {
        if(header[h].size<0xa4+28)continue;
        const unsigned char *record=data+header[h].off;
        char stored[29];memcpy(stored,record+0xa4,28);stored[28]=0;
        if(!strstr(stored,"_TRUNK_AUD"))continue;
        size_t n=strlen(sources->car);
        if(n+6>=sizeof stored || strncmp(stored,sources->car,n) ||
           strncmp(stored+n,"_KIT",4) || !isdigit((unsigned char)stored[n+4]) ||
           !isdigit((unsigned char)stored[n+5])){sources->bad++;continue;}
        int kit=(stored[n+4]-'0')*10+stored[n+5]-'0',matches=0;
        for(int unlit=0;unlit<2;unlit++)for(char lod='A';lod<='D';lod++) {
            char full[96],loaded[64];
            snprintf(full,sizeof full,"%s_KIT%02d_TRUNK_AUDIO%s_%c",sources->car,kit,unlit?"_UNLIT":"",lod);
            if(cd_hash(full)!=n2_u32(record+16))continue;
            matches++;sources->objects++;sources->stock_regular+=!kit && !unlit;
            n2_car_mesh_name(data,beg,end,loaded);
            if(strcmp(full,loaded))sources->bad++;
        }
        if(matches!=1)sources->bad++;
    }
    return 0;
}

/* Expectations use full source model keys independently of loader role flags. */
static int regular_audio(const char *car,const unsigned char *data,long len,const N2Mesh *m) {
    if(m->car_source<8 || m->car_source>=len)return 0;
    long end=m->car_source+n2_u32(data+m->car_source-4);
    if(end>len)return 0;
    uint32_t key=showroom_object_key(data,m->car_source,end);
    for(int kit=0;kit<100;kit++)for(char lod='A';lod<='D';lod++) {
        char name[96];
        snprintf(name,sizeof name,"%s_KIT%02d_TRUNK_AUDIO_%c",car,kit,lod);
        if(key==cd_hash(name))return 1;
    }
    return 0;
}

static int check_light(const ClData *light,const N2Mesh *mesh,int regular,int before) {
    static const float identity[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    static const float openness[]={0,.5f,1,.5f,0},gain[]={0,.45f,.9f,.45f,0};
    UG2Params base={0};base.uEnvReady=1;base.uAlpha=.63f;base.uTextureAlpha=1;
    if(!cl_draw_setup(light,cl_driving_set(),NULL,0,0,2.78f,&base,identity,identity,
                     (float[3]){-3,-2,2},mesh->car_material,mesh->car_material_flags))return 1;
    float energy=0;
    for(int i=0;i<10;i++)for(int k=0;k<4;k++)energy+=fabsf(base.uCarSH[i][k]);
    if(energy<=0)return 1;
    for(size_t s=0;s<sizeof openness/sizeof *openness;s++) {
        UG2Params actual=base;
        if(!before)cl_audio_light_scale(&actual,AUDIO_LIT(mesh),openness[s]);
        for(int i=0;i<10;i++)for(int k=0;k<4;k++)
            if(fabsf(actual.uCarSH[i][k]-base.uCarSH[i][k]*(regular?gain[s]:1))>.000001f)return 1;
        memcpy(actual.uCarSH,base.uCarSH,sizeof base.uCarSH);
        if(memcmp(&actual,&base,sizeof base))return 1;
    }
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 2 || argc > 4) {
        fprintf(stderr, "usage: %s DATA_ROOT [--details] [--before]\n", argv[0]);
        return 2;
    }
    const char *root = argv[1];
    int details=0,before=0,errors=0,affected_before=0,affected_after=0,source_objects=0;
    for(int i=2;i<argc;i++) {
        if(!strcmp(argv[i],"--details"))details=1;
        else if(!strcmp(argv[i],"--before"))before=1;
        else return 2;
    }
    ClData light;
    if(!cl_load(&light,root)){cl_free(&light);return 1;}
    char file[2048], names[128][32];
    long glen = 0;
    if (!path(file, sizeof file, root, NULL, "GLOBAL/GLOBALB.BUN")) return 2;
    unsigned char *global = n2_read_file(file, &glen);
    N2GlobalCarTable table;
    if (!global || !n2_global_car_table(global, glen, &table)) {
        fprintf(stderr, "cannot read car catalogue: %s\n", file);
        free(global);
        return 1;
    }
    uint32_t global_keys[4096], shared_keys[4096];
    N2Tpk global_tpk=n2_tpk_open(global,glen);
    int nglobal=n2_tpk_keys(global,global_tpk,global_keys,4096),nshared=0;
    free(global_tpk.blk);
    long shared_len = 0;
    if (!path(file, sizeof file, root, NULL, "CARS/TEXTURES.BIN")) { free(global); return 2; }
    unsigned char *shared = n2_read_file(file, &shared_len);
    if (shared) nshared = n2_car_tex_keys(shared, shared_len, shared_keys, 4096);
    free(shared);
    if (!path(file, sizeof file, root, NULL, "CARS")) { free(global); return 2; }
    DIR *dir = opendir(file);
    if (!dir) { perror(file); free(global); return 1; }
    int count = 0;
    for (struct dirent *entry; (entry = readdir(dir));) {
        const char *name = entry->d_name;
        struct stat geom, tex;
        if (name[0] == '.' || strlen(name) > 31 || shared_parts(name)) continue;
        if (!path(file, sizeof file, root, name, "GEOMETRY.BIN") || stat(file, &geom)) continue;
        if (!path(file, sizeof file, root, name, "TEXTURES.BIN") || stat(file, &tex) || tex.st_size <= 0) continue;
        if (n2_global_car_record(global, glen, name) < 0) {
            fprintf(stderr, "%s: missing or invalid catalogue record\n", name);
            errors++;
            continue;
        }
        if (count == (int)(sizeof names / sizeof *names)) {
            fprintf(stderr, "too many installed cars\n"); errors++; break;
        }
        strcpy(names[count++], name);
    }
    closedir(dir);
    free(global);
    qsort(names, (size_t)count, sizeof names[0], name_cmp);
    if (!count) { fprintf(stderr, "no installed player cars\n"); return 1; }

    for (int c = 0; c < count; c++) {
        long gl = 0, tl = 0;
        if (!path(file, sizeof file, root, names[c], "GEOMETRY.BIN")) return 2;
        unsigned char *geometry = n2_read_file(file, &gl);
        if (!path(file, sizeof file, root, names[c], "TEXTURES.BIN")) { free(geometry); return 2; }
        unsigned char *textures = n2_read_file(file, &tl);
        if (!geometry || !textures) {
            fprintf(stderr, "%s: cannot read geometry or textures\n", names[c]);
            free(geometry); free(textures); errors++; continue;
        }
        uint32_t keys[2048];
        int nkeys = n2_car_tex_keys(textures, tl, keys, (int)(sizeof keys / sizeof *keys));
        int nlocal=nkeys;
        for(int i=0;i<nglobal && nkeys<(int)(sizeof keys/sizeof *keys);i++)
            if(!has_key(keys,nkeys,global_keys[i]))keys[nkeys++]=global_keys[i];
        N2Scene car = {0};
        int loaded = n2_load_car(geometry, gl, &car, keys, nkeys, NULL);
        int glass = 0, glass_indices = 0, audio = 0, audio_indices = 0;
        int regular=0,unlit=0,bad=0;
        AudioSources sources={.car=names[c]};
        if(!asset_chunks_walk(geometry,0,gl,audio_source,&sources))bad++;
        bad+=sources.bad;source_objects+=sources.objects;
        if(!sources.stock_regular)bad++;
        if (loaded <= 0) { fprintf(stderr, "%s: no car geometry\n", names[c]); errors++; }
        for (int i = 0; i < car.count; i++) {
            const N2Mesh *m = car.meshes + i;
            if (m->cat == N2_CAR_GLASS) { glass++; glass_indices += m->nidx; }
            if (m->car_part == N2_PART_AUDIO + 1) { audio++; audio_indices += m->nidx; }
            int lit=regular_audio(names[c],geometry,gl,m);
            if(lit)regular++;
            else if(m->car_part==N2_PART_AUDIO+1)unlit++;
            if((!!AUDIO_LIT(m))!=lit || check_light(&light,m,lit,before))bad++;
        }
        if(!glass || !regular || !unlit)bad++;
        N2Scene equipped={0};N2CarConfig equipped_config={0};
        equipped_config.parts[N2_PART_AUDIO]=3;
        if(n2_load_car(geometry,gl,&equipped,keys,nkeys,&equipped_config)<=0)bad++;
        int first=equipped.count;
        uint32_t components[FE_AUDIO_COUNT]={0};
        components[0]=cd_hash("AUDIO_COMP_SPEAKER0_8_PAINT_A");
        showroom_attach_audio(root,geometry,gl,components,1,&equipped);
        for(int i=0;i<equipped.count;i++) {
            int lit=i>=first?1:regular_audio(names[c],geometry,gl,equipped.meshes+i);
            if((!!AUDIO_LIT(equipped.meshes+i))!=lit || check_light(&light,equipped.meshes+i,lit,before))bad++;
        }
        int attached=equipped.count-first;
        if(!attached)bad++;
        n2_free_scene(&equipped);
        N2Scene low={0};N2CarConfig config={.min_lod=1};
        if(n2_load_car(geometry,gl,&low,keys,nkeys,&config)<=0)bad++;
        for(int i=0;i<low.count;i++) {
            int lit=regular_audio(names[c],geometry,gl,low.meshes+i);
            if((!!AUDIO_LIT(low.meshes+i))!=lit || check_light(&light,low.meshes+i,lit,before))bad++;
        }
        n2_free_scene(&low);
        affected_before+=sources.stock_regular>0;affected_after+=bad>0;errors+=bad;
        printf("%-16s before=%s after=%s glass=%d/%d audio=%d/%d regular=%d unlit=%d components=%d\n",
               names[c],sources.stock_regular?"affected":"clear",bad?"FAIL":"clear",glass,glass_indices,
               audio,audio_indices,regular,unlit,attached);
        if (details && (!strcmp(names[c], "HUMMER") || !strcmp(names[c], "350Z") || !strcmp(names[c], "CIVIC"))) {
            for (int i = 0; i < car.count; i++) {
                const N2Mesh *m = car.meshes + i;
                if (m->cat != N2_CAR_GLASS && m->car_part != N2_PART_AUDIO + 1) continue;
                char name[64];
                n2_car_source_name(geometry, gl, m, name);
                float low=INFINITY,high=-INFINITY;
                for(int v=0;v<m->nidx;v++) {
                    float z=m->verts[m->idx[v]*5+2];low=fminf(low,z);high=fmaxf(high,z);
                }
                printf("  %-32s cat=%d part=%u mat=%08x tex=%08x flags=%04x indices=%d z=%.3f..%.3f\n",
                       name, m->cat, m->car_part, m->car_material, m->texkey,
                       m->car_material_flags, m->nidx,low,high);
                if (m->car_part == N2_PART_AUDIO + 1 && m->car_source >= 8 && m->car_source <= gl) {
                    long end = m->car_source + n2_u32(geometry + m->car_source - 4);
                    if (end <= gl) {
                        uint32_t slots[16];
                        int nslots = n2_mesh_texslots(geometry, m->car_source, end, slots, 16);
                        printf("    slots:");
                        for (int j = 0; j < nslots; j++)
                            printf(" %08x(local=%d shared=%d global=%d)", slots[j],
                                   has_key(keys, nlocal, slots[j]), has_key(shared_keys, nshared, slots[j]),
                                   has_key(global_keys, nglobal, slots[j]));
                        puts("");
                    }
                }
            }
        }
        n2_free_scene(&car);
        free(geometry); free(textures);
    }
    cl_free(&light);
    printf("cars=%d source_objects=%d affected_before=%d affected_after=%d errors=%d%s\n",count,
           source_objects,affected_before,affected_after,errors,before?" (previous unscaled lighting)":"");
    return errors ? 1 : 0;
}
