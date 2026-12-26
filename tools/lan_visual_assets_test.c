/* Installed-file validation and reproducible texture accounting; no sockets or renderer. */
#include "car_mod.h"
#include "lan_visual.h"
#include "preset_car.h"
#include <assert.h>
static size_t pixels(int w,int h) {
    size_t n=0;
    for(;;){n+=(size_t)w*h;if(w==1 && h==1)return n;if(w>1)w/=2;if(h>1)h/=2;}
}
static void texture_bytes(const N2Tex *t,size_t *native,size_t *decoded) {
    size_t bytes=pixels(t->w,t->h)*(t->alpha?4:3);
    *decoded+=bytes;
    if(t->dxt && t->dxtfmt && t->dxtlen>0) {
        int w=t->w,h=t->h;size_t off=0;
        for(;;){size_t n=(size_t)(w<4?1:w/4)*(h<4?1:h/4)*(t->dxtfmt==1?8:16);
            if(off+n>(size_t)t->dxtlen)break;
            off+=n;if(w==1 && h==1)break;if(w>1)w/=2;if(h>1)h/=2;}
        *native+=off;
    } else *native+=bytes;
}
static void free_tex(N2Tex *t) { free(t->rgb);free(t->alpha);free(t->dxt); }
int main(int argc,char **argv) {
    if(argc!=2)return 77;
    const char *root=argv[1];PresetCar pc;
    assert(pc_load(root,"DDAY_PLAYER_CAR",&pc));
    LanVisual v={.car=cd_hash(pc.car),.kit=pc.cfg.body_kit?(uint32_t)pc.cfg.body_kit-1:0,
        .widebody=(uint32_t)(pc.widebody+1),.rim=cd_hash(pc.rim_brand),.rim_style=(uint32_t)pc.rim_style};
    for(int k=0;k<11;k++)v.parts[k]=(uint32_t)pc.cfg.parts[k];
    v.parts[N2_PART_HOOD]=(uint32_t)pc.cfg.hood_style;
    v.parts[N2_PART_SPOILER]=1000u+(uint32_t)pc.cfg.spoiler_style-101u;
    static GarageCatalog catalog;static GarageRims rims;
    assert(n2_mod_garage_catalog(root,pc.car,&catalog) && lan_visual_parts_valid(&v,&catalog));
    assert(n2_mod_rim_catalog(root,&rims) && lan_visual_rim(&rims,v.rim,v.rim_style,cd_hash));
    assert(!lan_visual_rim(&rims,v.rim,999,cd_hash));
    LanVisual bad=v;bad.parts[N2_PART_FRONT]=5999;
    assert(lan_visual_valid(&bad) && !lan_visual_parts_valid(&bad,&catalog));
    char path[1024];long len=0,tlen=0,glen=0;
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);unsigned char *global=n2_read_file(path,&glen);assert(global);
    static CdPaint paints[CD_MAX_PAINT];static CdVinylPart vinyl_parts[1024];
    int np=cd_parse_paint(paints,global,glen),nv=cd_parse_vinyl_parts(vinyl_parts,1024,global,glen);
    for(int k=0;k<4;k++)if(pc.paint[k])assert(lan_visual_paint(paints,np,pc.paint[k],k));
    assert(!lan_visual_paint(paints,np,UINT32_MAX,0));
    snprintf(path,sizeof path,"%s/CARS/%s/VINYLS.BIN",root,pc.car);unsigned char *vinyl=n2_read_file(path,&len);assert(vinyl);
    size_t atlas=0;
    for(int k=0;k<4;k++)if(pc.vinyl[k].design) {
        int part=lan_visual_vinyl_part(vinyl_parts,nv,pc.vinyl[k].design);assert(part>=0);
        char token[96];N2SlotHdr art,mask;
        snprintf(token,sizeof token,"%s_%s",pc.car,vinyl_parts[part].texture);
        assert(n2_car_slot_header(vinyl,len,cd_hash(token),&art));
        snprintf(token,sizeof token,"%s_%s_MASK",pc.car,vinyl_parts[part].texture);
        assert(n2_car_slot_header(vinyl,len,cd_hash(token),&mask));
        assert(art.w==mask.w && art.h==mask.h);
        atlas=(size_t)art.w*art.h*4;
        for(int c=0;c<3;c++)if(pc.vinyl[k].colour[c])assert(lan_visual_paint(paints,np,pc.vinyl[k].colour[c],4));
        printf("vinyl %s: %d x %d\n",token,art.w,art.h);
    }
    assert(lan_visual_vinyl_part(vinyl_parts,nv,UINT32_MAX)<0);
    free(vinyl);
    snprintf(path,sizeof path,"%s/CARS/%s/GEOMETRY.BIN",root,pc.car);unsigned char *data=n2_read_file(path,&len);assert(data);
    snprintf(path,sizeof path,"%s/CARS/%s/TEXTURES.BIN",root,pc.car);unsigned char *texdata=n2_read_file(path,&tlen);assert(texdata);
    uint32_t keys[2048],used[128];int nk=n2_car_tex_keys(texdata,tlen,keys,2048),nu=0;
    N2Tpk tpk=n2_tpk_open(global,glen);nk+=n2_tpk_keys(global,tpk,keys+nk,2048-nk);
    N2CarConfig cfg={.body_kit=(int)v.kit,.widebody=(int)v.widebody};
    for(int k=0;k<11;k++)cfg.parts[k]=(int)v.parts[k];
    N2Scene scene={0};assert(n2_load_car(data,len,&scene,keys,nk,&cfg)>0 && n2_mod_assemble(root,data,len,&cfg,&scene));
    assert(n2_mod_add_plate(root,data,len,&scene)>=0);
    n2_car_prepare_wheels(&scene);
    size_t native=0,decoded=0;
    for(int i=0;i<scene.count;i++) {
        uint32_t key=scene.meshes[i].texkey;int seen=!key;
        for(int j=0;j<nu;j++)if(used[j]==key)seen=1;
        if(seen)continue;
        assert(nu<128);used[nu++]=key;N2Tex tex={0};
        int ok=n2_load_car_tex_by_key(texdata,tlen,key,&tex) || n2_tpk_decode(global,glen,tpk,key,&tex);
        if(ok)texture_bytes(&tex,&native,&decoded);
        free_tex(&tex);
    }
    n2_free_scene(&scene);free(data);free(texdata);free(tpk.blk);free(global);
    snprintf(path,sizeof path,"%s/CARS/WHEELS/GEOMETRY_%s.BIN",root,pc.rim_brand);data=n2_read_file(path,&len);
    snprintf(path,sizeof path,"%s/CARS/WHEELS/TEXTURES.BIN",root);texdata=n2_read_file(path,&tlen);
    nk=n2_car_tex_keys(texdata,tlen,keys,2048);scene=(N2Scene){0};
    assert(n2_mod_rim_scene(data,len,texdata,tlen,keys,nk,pc.rim_style,&scene));
    N2Tex tex={0};assert(n2_load_car_tex_by_key(texdata,tlen,scene.meshes[0].texkey,&tex));
    texture_bytes(&tex,&native,&decoded);free_tex(&tex);n2_free_scene(&scene);free(data);free(texdata);
    printf("350Z DDAY: %d body texture keys + 1 rim; two extra copies incl. atlas: native %zu bytes, RGB(A) %zu bytes; atlases %zu bytes\n",
        nu,2*(native+atlas),2*(decoded+atlas),2*atlas);
    puts("lan-visual-assets-test: parts, rims, paints and car-local vinyls ok");
    return 0;
}
