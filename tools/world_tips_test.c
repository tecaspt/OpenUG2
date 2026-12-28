/* World tip regression. The data root is read-only. */
#include "career.h"
#include "settings.h"
#include "world_tips.h"
#include "world_tip_assets.h"
#include "nfsu2.h"
#include "tire_marks.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failed;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #x); failed++; } } while (0)

static void textures(const char *root, const ShopMarkers *assets) {
    unsigned found=0;
    for(int pack=0;pack<2;pack++) {
        char path[1024];long len=0;
        snprintf(path,sizeof path,"%s/GLOBAL/%s",root,pack?"GLOBALB.BUN":"InGameCommon.bun");
        unsigned char *data=n2_read_file(path,&len);CHECK(data!=NULL);
        if(!data)continue;
        N2Tpk tpk=n2_tpk_open(data,len);
        if(!pack)for(int b=0;b<tpk.nblk;b++)tpk.blk[b].dbase=tm_payload_base(data,tpk.blk[b].dbase);
        for(int i=0;i<assets->ntexture;i++)if(!(found&(1u<<i))) {
            N2Tex tex={0};
            if(n2_tpk_decode(data,len,tpk,cd_hash(assets->texture[i]),&tex)) {
                CHECK(tex.rgb && tex.w>0 && tex.h>0);
                printf("tip texture %s: %dx%d decoded\n",assets->texture[i],tex.w,tex.h);
                found|=1u<<i;
            }
            free(tex.rgb);free(tex.alpha);free(tex.dxt);
        }
        free(tpk.blk);free(data);
    }
    CHECK(found==3);
}

static void zone(CdZone *z, uint32_t hash, float x) {
    z->hash=hash; z->cx=x; z->cy=0;
    z->poly[0][0]=x-4; z->poly[0][1]=-4;
    z->poly[1][0]=x+4; z->poly[1][1]=-4;
    z->poly[2][0]=x+4; z->poly[2][1]=4;
    z->poly[3][0]=x-4; z->poly[3][1]=4;
}
int main(int argc, char **argv) {
    if (argc != 2) { fprintf(stderr, "usage: %s DATA\n", argv[0]); return 2; }
    CareerData *cd=calloc(1,sizeof *cd), *fixture=calloc(1,sizeof *fixture);
    CareerState *s=calloc(1,sizeof *s), *loaded=calloc(1,sizeof *loaded);
    uint8_t *save=malloc(1024*1024);
    if (!cd || !fixture || !s || !loaded || !save || !cd_load(cd,argv[1])) {
        fprintf(stderr,"career data unavailable: %s\n",cd?cd->error:"allocation"); return 2;
    }
    char path[1024]; snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",argv[1]);
    FILE *f=fopen(path,"rb"); CHECK(f!=NULL);
    if(f) {
        CHECK(fseek(f,0,SEEK_END)==0); long len=ftell(f); CHECK(len>0); rewind(f);
        unsigned char *data=len>0?malloc((size_t)len):NULL; CHECK(data!=NULL);
        if(data) {
            CHECK(fread(data,1,(size_t)len,f)==(size_t)len);
            ShopMarkers *assets=calloc(1,sizeof *assets); CHECK(assets!=NULL);
            if(assets) {
                CHECK(world_tip_markers_read(assets,data,len)==2);
                CHECK(assets->ndef==2 && assets->ntexture==2);
                int parts=0;
                for(int i=0;i<assets->nplacement;i++) {
                    ShopFxDef *def=&assets->def[assets->placement[i].def];
                    if(def->hash==0x1a15932fu && def->part==SHOP_FX_ICON &&
                       !strcmp(assets->texture[def->texture],"ICON_INFO_SIGN"))parts|=1;
                    if(def->hash==0x336fa776u && def->part==SHOP_FX_RING &&
                       !strcmp(assets->texture[def->texture],"XE_RINGWAVEA"))parts|=2;
                }
                CHECK(parts==3);textures(argv[1],assets);free(assets);
            }
            free(data);
        }
        fclose(f);
    }
    int tip=cd_find_sms(cd,0x5f04c43au), z=cd_find_zone(cd,0x5f04c43au), count=0;
    CHECK(tip>=0); CHECK(z>=0);
    for(int i=0;i<cd->nsms;i++) if(cd->sms[i].kind==CD_SMS_TIP && cd->sms[i].trigger==15) {
        count++; CHECK(cd_find_zone(cd,cd->sms[i].arg)>=0);
    }
    CHECK(count==42);
    s->started=1; s->stage=0;
    const float airport[3]={1695.17163f,-883.59137f,53.48917f};
    CHECK(world_tip_nearest(cd,s,airport)==z);
    if(z>=0){CHECK(cd->zone[z].cx==1713.0f);CHECK(cd->zone[z].cy==-846.0f);}

    /* No progress-based grant, even in a later stage or migration. */
    fixture->nsms=2; fixture->nzone=2;
    for(int i=0;i<2;i++) {
        fixture->sms[i].kind=CD_SMS_TIP;fixture->sms[i].trigger=15;
        fixture->sms[i].name_hash=fixture->sms[i].arg=100u+i;
        zone(&fixture->zone[i],100u+i,(float)i*100);
    }
    fixture->sms[0].raw[12]=2; fixture->sms[0].raw[14]=1; /* 65538, not 16-bit 2 */
    memset(s,0,sizeof *s);s->started=1;s->stage=1;s->bank=7;
    CHECK(cr_sms_deliver(s,fixture,-1,0,0)==0 && s->nsms==0);
    CHECK(cr_sms_deliver(s,fixture,-1,0,1)==0 && s->nsms==0);
    s->stage=0;
    float p[3]={-200,0,0};
    CHECK(world_tip_nearest(fixture,s,p)==-1);
    p[0]=-199;CHECK(world_tip_nearest(fixture,s,p)==0);
    CHECK(world_tip_collect(fixture,s,-5,0)==-1 && s->bank==7);
    CHECK(world_tip_collect(fixture,s,0,0)==0 && s->bank==65545 && s->nsms==1);
    CHECK(s->sms[0].hash==100 && !s->sms[0].read && cr_sms_unread(s)==1);
    CHECK(world_tip_collect(fixture,s,0,0)==-1 && s->bank==65545);
    p[0]=0;CHECK(world_tip_nearest(fixture,s,p)==1);
    CHECK(cr_sms_read(s,100)==1 && world_tip_nearest(fixture,s,p)==1);
    size_t n=cr_serialize(s,save,1024*1024);
    CHECK(n>0);
    if(n){CHECK(cr_parse(loaded,save,n)==ST_OK);CHECK(world_tip_received(loaded,100));CHECK(loaded->bank==65545);}
    fixture->sms[1].raw[12]=0xff;fixture->sms[1].raw[13]=0xff;
    fixture->sms[1].raw[14]=0xff;fixture->sms[1].raw[15]=0xff; /* -1 */
    CHECK(world_tip_collect(fixture,s,100,0)==1 && s->bank==65544);
    free(save);free(loaded);free(s);free(fixture);free(cd);
    if(failed)fprintf(stderr,"world tips: %d failures\n",failed);
    else puts("world tips: checks pass");
    return failed?1:0;
}
