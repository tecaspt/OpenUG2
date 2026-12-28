/* CPU asset validation of every named career rival; no window or race is opened. */
#include "car_mod.h"
#include "career_opponents.h"
#include "preset_car.h"
static CareerData cd;
static RaceAiSource source;
int main(int argc,char **argv) {
    if(argc!=2 || !cd_load(&cd,argv[1]))return 2;
    char path[1024];long len=0;
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",argv[1]);
    unsigned char *global=n2_read_file(path,&len);
    CdVinylPart parts[1024];
    int npart=global?cd_parse_vinyl_parts(parts,1024,global,(size_t)len):0;
    int ok=global && race_ai_source_read(global,len,&source),checked=0,vinyls=0;
    free(global);
    for(int p=0;ok && p<cd.npreset;p++) {
        int used=0;
        for(int e=0;e<source.count;e++)for(int k=0;k<source.event[e].count;k++)
            used|=source.event[e].driver[k].preset_hash==cd.preset[p].name_hash;
        if(!used)continue;
        PresetCar pc;
        if(!pc_load(argv[1],cd.preset[p].name,&pc)){ok=0;break;}
        N2CarConfig cfg;pc_runtime_config(&pc,&cfg);
        snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",argv[1],pc.car);
        unsigned char *data=n2_read_file(path,&len);N2Scene scene={0};
        int loaded=data?n2_load_car(data,len,&scene,NULL,0,&cfg):0;
        ok=loaded>0 && n2_mod_assemble(argv[1],data,len,&cfg,&scene);
        printf("%s geometry: %s (%d meshes)\n",pc.preset,ok?"PASS":"FAIL",scene.count);
        n2_free_scene(&scene);free(data);
        if(pc.rim_brand[0]) {
            snprintf(path,sizeof path,"%s/CARS/WHEELS/GEOMETRY_%s.BIN",argv[1],pc.rim_brand);
            data=n2_read_file(path,&len);long tlen=0;
            snprintf(path,sizeof path,"%s/CARS/WHEELS/TEXTURES.BIN",argv[1]);
            unsigned char *textures=n2_read_file(path,&tlen);uint32_t keys[512];
            int nkey=textures?n2_car_tex_keys(textures,tlen,keys,512):0;
            ok=ok && data && textures && n2_mod_rim_scene(data,len,textures,tlen,keys,nkey,pc.rim_style,&scene);
            n2_free_scene(&scene);free(data);free(textures);
        }
        for(int k=0;k<4;k++)if(pc.paint[k]) {
            int found=cd_find_paint(&cd,pc.paint[k]);
            if(found<0)printf("%s paint slot %d key %08x unavailable\n",pc.preset,k,pc.paint[k]);
            ok=ok && found>=0;
        }
        snprintf(path,sizeof path,"%s/CARS/%s/VINYLS.BIN",argv[1],pc.car);
        data=n2_read_file(path,&len);
        for(int k=0;k<CR_VINYL_LAYERS;k++)if(pc.vinyl[k].design) {
            int part=-1;for(int j=0;j<npart;j++)if(parts[j].key==pc.vinyl[k].design)part=j;
            if(part<0)continue; /* undecoded slots remain preserved in the preset */
            char token[96];N2SlotHdr art,mask;
            snprintf(token,sizeof token,"%s_%s",pc.car,parts[part].texture);
            int has_art=data && n2_car_slot_header(data,len,cd_hash(token),&art);
            if(!has_art)printf("missing artwork %s\n",token);
            ok=ok && has_art;
            snprintf(token,sizeof token,"%s_%s_MASK",pc.car,parts[part].texture);
            int has_mask=data && n2_car_slot_header(data,len,cd_hash(token),&mask);
            if(!has_mask)printf("missing mask %s remap=%d\n",token,parts[part].remap);
            ok=ok && has_mask;
            vinyls++;
        }
        free(data);checked++;
        printf("%s: %s, rims %s/%d, parts/paint/vinyl %s\n",pc.preset,pc.car,pc.rim_brand,pc.rim_style,ok?"PASS":"FAIL");
    }
    printf("career rival parts: %d presets, %d supported vinyl layers: %s\n",checked,vinyls,ok && checked==7?"PASS":"FAIL");
    return !ok || checked!=7;
}
