#include "data_path.h"
#include "car_rating.h"
#include "game_catalog.h"
#include "world.h"
#include "resource.h"
#include "race.h"
#include "ugui/ugui_core.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct { GameCatalog *cat; const World *world; } EventRows;
static uint32_t row_u32(const unsigned char *p) {
    return (uint32_t)p[0] | (uint32_t)p[1]<<8 | (uint32_t)p[2]<<16 | (uint32_t)p[3]<<24;
}
static void event_rows(EventRows *rows,const unsigned char *data,size_t size) {
    if(size%296)return;
    rows->cat->retail_events=1;
    for(size_t at=0;at<size && rows->cat->nev<GC_MAX_EVENTS;at+=296) {
        const unsigned char *b=data+at;
        int id=(int16_t)((unsigned)b[138] | (unsigned)b[139]<<8);
        if(b[136] || row_u32(b+140)!=(uint32_t)id)continue;
        const WEvent *e=NULL;
        for(int i=0;i<rows->world->city.nev;i++)if(rows->world->city.ev[i].id==id){e=&rows->world->city.ev[i];break;}
        if(!e)continue;
        GcEvent *g=rows->cat->ev+rows->cat->nev++;
        char key[32];g->id=id;snprintf(g->region,sizeof g->region,"%s",e->reg);
        g->area=e->info.area;g->kind=e->info.kind;g->circuit=e->circuit;g->downhill=e->info.downhill;
        g->allows_reverse=e->info.allows_reverse;g->flags=row_u32(b+148);
        g->length_m=e->info.length>0?e->info.length:e->len100m*100;
        snprintf(key,sizeof key,"TRACK_NAME_%d",id);g->name_key=ug_hash_upper(key);
    }
}

int gcat_build(GameCatalog *c,const char *dataroot) {
    if(!c || !dataroot)return 0;
    memset(c,0,sizeof *c);
    char troot[1024];snprintf(troot,sizeof troot,"%s/TRACKS",dataroot);
    char tl[16][64];
    int nt,sel=0;
    nt=res_list_tracks(troot,tl,16,"",&sel);
    World *w=calloc(1,sizeof *w);
    if(!w)return 0;
    for(int k=0;k<nt && w->neighborhood.nreg<16;k++) {
        if(!strcmp(tl[k],"ALL") || !strcmp(tl[k],"STREAML4RH") || !strcmp(tl[k],"STREAML4RR"))continue;
        if(strncmp(tl[k],"STREAM",6))continue;
        snprintf(w->neighborhood.rgn[w->neighborhood.nreg++].name,64,"%.63s",tl[k]);
    }
    world_load_events(w,troot);
    char path[1024];long global_len=0;
    snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",dataroot);
    unsigned char *global=n2_read_file(path,&global_len);
    if(global) {
        N2Leaf leaves[8];int count=0;n2_find_leaves(global,0,global_len,0x34201u,leaves,&count,8);
        EventRows rows={c,w};
        for(int i=0;i<count;i++)event_rows(&rows,global+leaves[i].off,leaves[i].size);
        free(global);
    }
    for(int k=0;k<c->nev;k++) {
        int r;
        for(r=0;r<c->nregion;r++)if(!strcmp(c->region[r].stem,c->ev[k].region))break;
        if(r==c->nregion) {
            if(r>=8)continue;
            snprintf(c->region[r].stem,sizeof c->region[r].stem,"%s",c->ev[k].region);
            snprintf(c->region[r].track,sizeof c->region[r].track,"STREAM%s",c->ev[k].region);
            c->nregion++;
        }
        c->region[r].nevents++;
    }
    /* order regions by stem for stable output */
    for(int i=0;i<c->nregion;i++)for(int j=i+1;j<c->nregion;j++)
        if(strcmp(c->region[j].stem,c->region[i].stem)<0){GcRegion t=c->region[i];c->region[i]=c->region[j];c->region[j]=t;}
    free(w);
    char (*cl)[64]=malloc(64*sizeof *cl);
    if(!cl)return c->nev>0;
    CratData *rating=NULL;if(!crat_load(&rating,dataroot))rating=NULL;
    int n=res_list_cars(dataroot,cl,64,"",&sel);
    for(int i=0;i<n && c->ncar<64;i++) {
        char p[1100];snprintf(p,sizeof p,"%s/CARS/%s/TEXTURES.BIN",dataroot,cl[i]);
        FILE *f=n2_data_fopen(p, "rb");
        int empty=0;
        if(f){empty=fseek(f,0,SEEK_END)==0 && ftell(f)==0;fclose(f);}
        GcCar *g=c->car+c->ncar++;
        snprintf(g->name,sizeof g->name,"%s",cl[i]);g->traffic=empty;
        g->retail_type=-1;
        for(int type=0;rating && type<crat_count(rating);type++) {
            if(strncmp(crat_name(rating,type),g->name,sizeof g->name))continue;
            g->retail_type=type;
            break;
        }
        g->rated=rating && crat_rating(rating,g->name,g->rating);
        g->opponent_scored=rating && crat_stock_opponent_score(rating,g->name,&g->opponent_score);
    }
    free(cl);crat_free(rating);
    return c->nev>0;
}
