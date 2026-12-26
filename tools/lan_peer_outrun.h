#ifndef OPENUG2_LAN_PEER_OUTRUN_H
#define OPENUG2_LAN_PEER_OUTRUN_H
#include "lan_outrun_game.h"
/* Fixed storage, populated only before loading. Same authored segment format
 * as ai_roads_read; the stand-in needs no vehicle AI or renderer. */
#define PEER_ROAD_POINTS 65536
typedef struct { float xy[PEER_ROAD_POINTS*2];int next[PEER_ROAD_POINTS],n; } PeerRoads;
static inline int peer_roads(const char *data,PeerRoads *r) {
    char root[1024];if(!data)return 0;
    snprintf(root,sizeof root,"%s/TRACKS",data);DIR *dir=opendir(root);if(!dir)return 0;
    struct dirent *entry;r->n=0;
    while((entry=readdir(dir))!=NULL) {
        if(strncmp(entry->d_name,"ROUTES",6))continue;
        char path[1400];snprintf(path,sizeof path,"%s/%s/RoutesFreeRoam.bin",root,entry->d_name);
        long bytes=0;unsigned char *b=n2_read_file(path,&bytes);if(!b)continue;
        N2Leaf leaf[2];int nl=0;n2_find_leaves(b,0,bytes,0x34121u,leaf,&nl,2);
        if(nl==1) {
            long at=leaf[0].off+8,end=leaf[0].off+leaf[0].size;
            while(at+128<=end) {
                uint32_t pair=n2_u32(b+at+44);int count=(int)(pair&65535u);
                if(count<1 || count>4096 || (int)(pair>>16)!=count ||
                   at+128L+56L*count>end || r->n+count>PEER_ROAD_POINTS)break;
                for(int k=0;k<count;k++) {
                    int i=r->n++;memcpy(r->xy+2*i,b+at+128+56*k+4,8);
                    r->next[i]=k+1<count?i+1:-1;
                }
                at+=140L+56L*count;
            }
        }
        free(b);
    }
    closedir(dir);return r->n>0;
}
/* Returns 1 to leave. Tick is race-relative, resetting at every district. */
static inline int peer_outrun_effect(LanPose *p,const LanPose *grid,const char *effect,
                                    uint32_t tick,uint32_t leave_tick) {
    if(effect && !strcmp(effect,"behind"))*p=*grid;
    p->tick=tick;
    if(effect && !strcmp(effect,"away")) {
        p->pos[0]+=cosf(p->heading)*tick;p->pos[1]+=sinf(p->heading)*tick;
        p->vel[0]+=cosf(p->heading)*60;p->vel[1]+=sinf(p->heading)*60;
    }
    return effect && !strcmp(effect,"leave") && tick>=leave_tick;
}
#endif
