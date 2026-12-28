/* Race-load adapter. All names below come from installed catalogs; wire values
 * only select entries. Included by main.c after the car and paint helpers. */
#ifndef OPENUG2_LAN_CAR_H
#define OPENUG2_LAN_CAR_H
#include "lan_visual.h"
static const CdPaint *lan_car_paint(uint32_t key, int slot) {
    return lan_visual_paint(stock_paint_parts,stock_paint_part_count,key,slot);
}
typedef struct { uint32_t value; int found; } LanWidebody;
static int lan_car_widebody(const unsigned char *d,uint32_t tag,long p,long end,void *user) {
    LanWidebody *w=user;
    if(tag==0x80134010u) {
        char name[64],token[32];n2_car_mesh_name(d,p,end,name);
        snprintf(token,sizeof token,"_KITW%02u_BODY",w->value-1);
        if(strstr(name,token))w->found=1;
        return 0;
    }
    return (tag>>28)==8;
}
static int lan_car_config(const char *root,const char *name,const LanVisual *v,
                          N2CarConfig *cfg,GarageRimOption *rim) {
    static GarageCatalog catalog;
    static GarageRims rims;
    if(!lan_visual_valid(v) || v->car!=cd_hash(name) || !n2_mod_garage_catalog(root,name,&catalog))return 0;
    if(!lan_visual_parts_valid(v,&catalog))return 0;
    *rim=(GarageRimOption){0};
    if(v->rim) {
        if(!n2_mod_rim_catalog(root,&rims))return 0;
        const GarageRimOption *option=lan_visual_rim(&rims,v->rim,v->rim_style,cd_hash);
        if(!option)return 0;
        *rim=*option;
    }
    for(int k=0;k<4;k++)if(v->paint[k] && !lan_car_paint(v->paint[k],k))return 0;
    *cfg=(N2CarConfig){.body_kit=(int)v->kit,.hood_style=(int)v->hood,
        .widebody=(int)v->widebody,.showroom_carbon=v->carbon};
    for(int k=0;k<N2_PART_COUNT;k++)cfg->parts[k]=(int)v->parts[k];
    return 1;
}
/* Replace the stock wheel tier with the complete local rim at the same hubs. */
static int lan_car_rim(const char *root,const GarageRimOption *rim,CarSwitchCandidate *v) {
    if(!rim->brand[0] || (!strcmp(rim->brand,"NFSU") && rim->style==1))return 1;
    char path[1024];long len=0,tlen=0;
    snprintf(path,sizeof path,"%s/CARS/WHEELS/GEOMETRY_%s.BIN",root,rim->brand);
    unsigned char *data=n2_read_file(path,&len);
    snprintf(path,sizeof path,"%s/CARS/WHEELS/TEXTURES.BIN",root);
    unsigned char *textures=n2_read_file(path,&tlen);
    uint32_t keys[512];int nk=textures?n2_car_tex_keys(textures,tlen,keys,512):0;
    N2Scene scene={0};int ok=data && textures && n2_mod_rim_scene_sized(data,len,textures,tlen,keys,nk,rim->style,v->profile.wheel_r,&scene);
    if(ok) {
        float bb[6];n2_mesh_bbox(&scene.meshes[0],bb);
        float radius=.25f*((bb[1]-bb[0])+(bb[5]-bb[4]));
        ok=isfinite(radius) && radius>1e-4f && v->ntextures<128;
        if(ok) {
            for(int i=0;i<scene.count;i++) {
                N2Mesh *m=&scene.meshes[i];n2_prepare_wheel_mesh(m);
                for(int j=0;j<m->nverts;j++)for(int a=0;a<3;a++)m->verts[j*5+a]*=v->profile.wheel_r/radius;
                m->wheel_face*=v->profile.wheel_r/radius;m->wheel_brake*=v->profile.wheel_r/radius;
            }
            for(int i=0;i<scene.count;i++)n2_open_wheel_backing(&scene,i);
            for(int i=0;i<scene.count;i++) {
                scene.meshes[i].car_mount=N2_MOUNT_WHEEL;scene.meshes[i].tierid=UINT32_MAX;
                scene.meshes[i].car_source=0; /* belongs to the wheel archive, not the car */
            }
            N2Tex tex={0};uint32_t key=scene.meshes[0].texkey;
            ok=n2_load_car_tex_by_key(textures,tlen,key,&tex);
            RhiTexture uploaded=ok?upload_tpk_keyed(key,"WHEELS",&tex):(RhiTexture){0};
            ok=uploaded.id!=0;
            if(ok) {
                int at=v->ntextures++;v->tex_keys[at]=key;v->textures[at]=uploaded;
                v->alpha[at]=tex.alpha!=NULL;v->mode[at]=(char)n2_tex_mode(&tex);
                render_texture_clamp(uploaded);
            }
            free(tex.rgb);free(tex.alpha);free(tex.dxt);
            if(ok) {
                int old=v->scene.count,n=old+scene.count;
                N2Mesh *merged=realloc(v->scene.meshes,(size_t)n*sizeof *merged);
                if(!merged)ok=0;
                else {
                    v->scene.meshes=merged;
                    memcpy(merged+old,scene.meshes,(size_t)scene.count*sizeof *merged);
                    free(scene.meshes);scene=(N2Scene){0};
                    free_scene_gpu(v->gpu,v->nmesh);v->nmesh=v->scene.count=v->scene.cap=n;
                    v->gpu=upload_scene(&v->scene);v->stock_wheel=old;ok=v->gpu!=NULL;
                    wheel_config_mount(&v->wheel,&v->scene,old,v->config.widebody);
                }
            }
        }
    }
    n2_free_scene(&scene);free(data);free(textures);return ok;
}
static int load_lan_visual(const char *root,const char *name,const LanVisual *look,
                            CarSwitchCandidate *v,GpuMesh *wheel) {
    N2CarConfig cfg;GarageRimOption rim;
    if(!lan_car_config(root,name,look,&cfg,&rim) || !prepare_car_switch(v,root,name,&cfg))return 0;
    if(cfg.widebody) {
        LanWidebody wide={look->widebody,0};
        asset_chunks_walk(v->data,0,v->len,lan_car_widebody,&wide);
        if(!wide.found)goto failed;
    }
    DecalCatalog decal_catalog;
    if(!decal_catalog_parse(&g_career.cd,v->data,v->len,&decal_catalog))goto failed;
    DecalSelection decals={0};
    for(unsigned zone=0;zone<CR_DECAL_ZONES;zone++) {
        const DecalLayout *layout=NULL;
        for(int i=0;i<decal_catalog.count;i++) {
            const DecalLayout *entry=&decal_catalog.entries[i];
            unsigned kit=zone<3?0:cfg.widebody>1?(unsigned)cfg.widebody:0;
            if(entry->model==look->decal_model[zone] && entry->zone==zone && entry->widebody==kit)
                layout=entry;
        }
        if(look->decal_model[zone] && !layout)goto failed;
        decals.model[zone]=look->decal_model[zone];
        for(unsigned j=0;j<8;j++) {
            unsigned at=zone*8+j;uint32_t key=look->decal_texture[at];
            if(!key)continue;
            if(!layout || !(layout->slot_mask&(1u<<j)))goto failed;
            int valid=0;
            for(int i=0;i<g_career.cd.nvisual_part;i++) {
                const CdVisualPart *part=&g_career.cd.visual_part[i];
                if(cd_extra_visual_category(CR_DECAL_FIRST+at,part) &&
                   cr_visual_decal_texture(part,CR_DECAL_FIRST+at)==key){valid=1;break;}
            }
            if(!valid)goto failed;
            decals.texture[at]=key;decals.colour[at]=look->decal_colour[at];
        }
    }
    if(!candidate_decals(v,root,name,&decals))goto failed;
    if(!lan_car_rim(root,&rim,v))goto failed;
    for(int k=0;k<4;k++)v->net_paint[k]=look->paint[k]?lan_car_paint(look->paint[k],k):NULL;
    const CdPaint *body=v->net_paint[0]?v->net_paint[0]:v->paint.part;
    if(look->body_rgb & 0x1000000u) {
        v->net_body=body?*body:(CdPaint){.key=1,.group=CD_PAINT_GLOSS,.gloss=255};
        for(int k=0;k<3;k++)v->net_body.rgb[k]=(uint8_t)(look->body_rgb>>(8*k));
        body=&v->net_body;v->net_paint[0]=body;
    }
    char path[1024];long len=0;
    snprintf(path,sizeof path,"%s/CARS/%s/VINYLS.BIN",root,name);
    unsigned char *data=NULL;FeShowroomVinyl vinyl={0};
    for(int k=0;k<4;k++) {
        if(!look->vinyl[k][0]) {
            for(int c=1;c<4;c++)if(look->vinyl[k][c])goto vinyl_failed;
            continue;
        }
        int part=lan_visual_vinyl_part(g_vinyl_parts,g_vinyl_part_count,look->vinyl[k][0]);
        if(part<0)goto vinyl_failed;
        if(!data)data=n2_read_file(path,&len);
        if(!data)goto vinyl_failed;
        char token[96];FeShowroomVinylSlot *slot=&vinyl.slot[k];
        snprintf(token,sizeof token,"%s_%s",name,g_vinyl_parts[part].texture);slot->artwork=cd_hash(token);
        snprintf(token,sizeof token,"%s_%s_MASK",name,g_vinyl_parts[part].texture);slot->mask=cd_hash(token);
        slot->remap=g_vinyl_parts[part].remap;
        N2SlotHdr art,mask;
        if(!n2_car_slot_header(data,len,slot->artwork,&art) || !n2_car_slot_header(data,len,slot->mask,&mask))goto vinyl_failed;
        for(int c=0;c<3;c++) {
            uint32_t key=look->vinyl[k][c+1];const CdPaint *paint=lan_car_paint(key,4);
            if(key && !paint)goto vinyl_failed;
            if(paint){memcpy(slot->colors[c],paint->rgb,3);slot->colors[c][3]=paint->gloss;}
            else slot->colors[c][c]=255;
        }
    }
    vinyl.data=data;vinyl.len=len;
    if(body) {
        FeShowroomPaintAtlas cache={0};
        RhiTexture atlas=fe_showroom_select_paint_atlas(&cache,body,NULL,(RhiTexture){0},(RhiTexture){0},
            vinyl,name,v->texdata,v->texlen,g_tex_aniso);
        if(!atlas.id)goto vinyl_failed;
        rhi_texture_destroy(v->paint.atlas);v->paint.atlas=atlas;v->paint.part=body;
    } else for(int k=0;k<4;k++)if(look->vinyl[k][0])goto vinyl_failed;
    free(data);v->net_visual=1;
    v->body_floor=car_body_floor(&v->scene,v->bb[2]);
    if(v->stock_wheel<0)*wheel=make_wheel(v->profile.wheel_r,fmaxf(.04f,.5f*v->profile.wheel_w));
    car_exhaust_mounts(&v->exhaust,v->data,v->len,&v->scene);
    free(v->data);v->data=NULL;free(v->texdata);v->texdata=NULL;
    free(v->globaltpk.blk);v->globaltpk.blk=NULL;free(v->globaldata);v->globaldata=NULL;
    return 1;
vinyl_failed:
    free(data);
failed:
    car_switch_release(v);return 0;
}
static void lan_car_send(Lan *l,const char *name,const N2CarConfig *cfg,const char *rim,int style,const float rgb[3]) {
    if(lan_state(l)!=LAN_LOBBY)return;
    LanVisual v={.car=cd_hash(name),.kit=(uint32_t)cfg->body_kit,
        .hood=cfg->parts[N2_PART_HOOD] || cfg->hood_style>99?0:(uint32_t)cfg->hood_style,
        .widebody=(uint32_t)cfg->widebody,.carbon=cfg->showroom_carbon,.rim=cd_hash(rim),.rim_style=(uint32_t)style};
    v.body_rgb=0x1000000u;
    for(int k=0;k<3;k++)v.body_rgb|=(uint32_t)lroundf(fmaxf(0,fminf(1,rgb[k]))*255)<<(8*k);
    for(int k=0;k<N2_PART_COUNT;k++)v.parts[k]=(uint32_t)cfg->parts[k];
    for(int k=0;k<4;k++){const CdPaint *p=career_car_paint(name,k);if(p)v.paint[k]=p->key;}
    for(int k=0;k<4;k++)if(g_showroom_vinyl.slot[k].artwork) {
        int part=showroom_vinyl_part(0,g_showroom_vinyl.slot[k].artwork);
        if(part>=0)v.vinyl[k][0]=g_vinyl_parts[part].key;
        const PresetCar *loan=ch_loan_look(&g_career,name);
        const CrVinyl *layer=loan?&loan->vinyl[k]:g_career.active?cr_vinyl_layer(&g_career.st,k):NULL;
        if(layer)for(int c=0;c<3;c++)v.vinyl[k][c+1]=layer->colour[c];
    }
    DecalSelection decals={0};
    career_decal_selection(selected_car_career(name),&g_career.cd,g_career.dataroot,name,
        NULL,0,cfg->widebody,CD_VISUAL_SLOTS,0,&decals);
    memcpy(v.decal_model,decals.model,sizeof v.decal_model);
    memcpy(v.decal_texture,decals.texture,sizeof v.decal_texture);
    memcpy(v.decal_colour,decals.colour,sizeof v.decal_colour);
    lan_set_car(l,name);lan_set_visual(l,&v);
}
#endif
