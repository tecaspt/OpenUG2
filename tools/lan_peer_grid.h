/* Stand-in placement reads installed markers once at loading, never coordinates
 * copied into the tool. Grid numbers are compact participant order, one based. */
#ifndef OPENUG2_LAN_PEER_GRID_H
#define OPENUG2_LAN_PEER_GRID_H
#include "nfsu2.h"
#include "lan.h"
#include <dirent.h>
static int peer_grid(const char *data,const LanRace *race,float grid[LAN_PLAYERS][3],float *heading) {
    if(!data || !race)return 0;
    char root[1024];snprintf(root,sizeof root,"%s/TRACKS",data);
    DIR *dir=opendir(root);if(!dir)return 0;
    struct dirent *entry;int found=0;
    while((entry=readdir(dir))!=NULL) {
        if(strncmp(entry->d_name,"ROUTES",6))continue;
        char file[1400];snprintf(file,sizeof file,"%s/%s/TrackPosMarkersAll.bin",root,entry->d_name);
        long bytes=0;unsigned char *b=n2_read_file(file,&bytes);if(!b)continue;
        N2Leaf leaf[4];int count=0;n2_find_leaves(b,0,bytes,0x34146u,leaf,&count,4);
        for(int k=0;k<count;k++)for(long off=leaf[k].off+8;off+48<=leaf[k].off+leaf[k].size;off+=48) {
            uint32_t name,slot,event;uint16_t angle;float pos[3];
            memcpy(&name,b+off+8,4);memcpy(&slot,b+off+12,4);memcpy(&event,b+off+36,4);
            if(event!=race->event || name!=(race->reverse?0x8f90f7bfu:0x8e55c895u) || slot>=LAN_PLAYERS)continue;
            memcpy(pos,b+off+16,sizeof pos);memcpy(&angle,b+off+32,2);
            if(!isfinite(pos[0]) || !isfinite(pos[1]) || !isfinite(pos[2]) || (found & (1<<slot))) { free(b);closedir(dir);return 0; }
            memcpy(grid[slot],pos,sizeof pos);found|=1<<slot;
            if(!slot)*heading=angle*(6.28318530718f/65536.0f);
        }
        free(b);
    }
    closedir(dir);return found;
}
static void peer_beside(LanPose *pose,float forward,float side) {
    float c=cosf(pose->heading),s=sinf(pose->heading);
    pose->pos[0]+=c*forward-s*side;pose->pos[1]+=s*forward+c*side;
}
#endif
