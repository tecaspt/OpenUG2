/* CPU-only union census: longest authored Circuit and greatest supported-course diameter. No renderer. */
#include "../src/world_instance.c"
#include "world.h"
#include <dirent.h>

static size_t gpu_bytes(const N2Scene *scene) {
    size_t bytes=0;
    for(int i=0;i<scene->count;i++)bytes+=(size_t)scene->meshes[i].nverts*36+(size_t)scene->meshes[i].nidx*2;
    return bytes;
}

int main(int argc,char **argv) {
    if(argc!=2){fprintf(stderr,"usage: split_stream_audit TRACKS\n");return 2;}
    char path[1024],best_path[1024]={0},bundle[64]={0};
    snprintf(path,sizeof path,"%s/../GLOBAL/GLOBALB.BUN",argv[1]);
    long glen=0;unsigned char *global=n2_read_file(path,&glen);
    if(!global)return 2;
    DIR *tracks=opendir(argv[1]);if(!tracks){free(global);return 2;}
    struct dirent *entry;int best=0,best_length=0;
    double greatest=0;float extreme[2][2]={{0}};char extreme_bundle[64]={0};int extreme_event=0;
    while((entry=readdir(tracks))) {
        if(strncmp(entry->d_name,"ROUTES",6))continue;
        snprintf(path,sizeof path,"%s/%s",argv[1],entry->d_name);
        DIR *routes=opendir(path);if(!routes)continue;
        struct dirent *file;
        while((file=readdir(routes))) {
            int id=0;char tail=0;
            if(sscanf(file->d_name,"Paths%d.bin%c",&id,&tail)!=1)continue;
            N2EventInfo info;
            if(!n2_event_info(global,glen,id,&info) || (info.kind!=N2_RACE_CIRCUIT && info.kind!=N2_RACE_SPRINT && info.kind!=N2_RACE_STREETX))continue;
            char route_path[1024];snprintf(route_path,sizeof route_path,"%s/%s/%s",argv[1],entry->d_name,file->d_name);
            long len=0;unsigned char *route=n2_read_file(route_path,&len);N2Leaf nodes_leaf[2];int leaves=0;
            if(route)n2_find_leaves(route,0,len,0x34148,nodes_leaf,&leaves,2);
            if(leaves==1)for(long i=0;i<nodes_leaf[0].size/24;i++)for(long j=i+1;j<nodes_leaf[0].size/24;j++) {
                const unsigned char *a=route+nodes_leaf[0].off+i*24,*b=route+nodes_leaf[0].off+j*24;
                double dx=winst_f32(a)-winst_f32(b),dy=winst_f32(a+4)-winst_f32(b+4),d=dx*dx+dy*dy;
                if(d>greatest) {
                    greatest=d;extreme_event=id;
                    for(int k=0;k<2;k++){extreme[0][k]=winst_f32(a+4*k);extreme[1][k]=winst_f32(b+4*k);}
                    snprintf(extreme_bundle,sizeof extreme_bundle,"STREAM%.50s",entry->d_name+6);
                }
            }
            free(route);
            if(info.kind!=N2_RACE_CIRCUIT || info.length<=best_length)continue;
            best=id;best_length=info.length;
            snprintf(best_path,sizeof best_path,"%s/%s/%s",argv[1],entry->d_name,file->d_name);
            snprintf(bundle,sizeof bundle,"STREAM%.50s",entry->d_name+6);
        }
        closedir(routes);
    }
    closedir(tracks);free(global);
    long plen=0;unsigned char *paths=n2_read_file(best_path,&plen);
    N2Leaf leaf[2];int count=0;if(!paths)return 2;
    n2_find_leaves(paths,0,plen,0x34148,leaf,&count,2);if(count!=1){free(paths);return 2;}
    int nodes=leaf[0].size/24,a=0,b=0;double distance=0;
    for(int i=0;i<nodes;i++)for(int j=i+1;j<nodes;j++) {
        float x=winst_f32(paths+leaf[0].off+i*24)-winst_f32(paths+leaf[0].off+j*24);
        float y=winst_f32(paths+leaf[0].off+i*24+4)-winst_f32(paths+leaf[0].off+j*24+4);
        double d=(double)x*x+(double)y*y;
        if(d>distance){distance=d;a=i;b=j;}
    }
    float focus[2][2];int ids[2]={a,b};
    for(int i=0;i<2;i++)for(int k=0;k<2;k++)
        focus[i][k]=floorf(winst_f32(paths+leaf[0].off+ids[i]*24+k*4)/400+.5f)*400;
    free(paths);
    printf("event=%d length=%d bundle=%s nodes=%d diameter=%.3f centers=(%.0f,%.0f),(%.0f,%.0f)\n",
        best,best_length,bundle,nodes,sqrt(distance),focus[0][0],focus[0][1],focus[1][0],focus[1][1]);
    for(int scenario=0;scenario<2;scenario++) {
    if(scenario) {
        snprintf(bundle,sizeof bundle,"%s",extreme_bundle);best=extreme_event;
        for(int i=0;i<2;i++)for(int k=0;k<2;k++)focus[i][k]=floorf(extreme[i][k]/400+.5f)*400;
        printf("greatest-split-course-diameter event=%d bundle=%s diameter=%.3f centers=(%.0f,%.0f),(%.0f,%.0f)\n",
            best,bundle,sqrt(greatest),focus[0][0],focus[0][1],focus[1][0],focus[1][1]);
    }
    const char *bundles[]={bundle};
    for(int mode=0;mode<3;mode++) {
        WorldNeighborhood world={0};
        WLoadOptions options={1,focus[mode==1][0],focus[mode==1][1],1400,best,0,mode==2,{focus[1][0],focus[1][1]}};
        int ok=world_neighborhood_load(&world,argv[1],bundles[0],&options)>0;
        WInstStats stats=world.inst_stats;
        const N2Scene *scene=&world.scene,*vista=&world.vista;
        printf("%s ok=%d meshes=%d vista=%d geometry_bytes=%zu gpu_payload_projection=%zu required_geometry_bytes=%zu limited=%d placements=%d ranges=%d zones=%d collision_polygons=%zu lights=%d flares=%d\n",
            mode==2?"union":mode?"second":"first",ok,scene->count,vista->count,
            winst_scene_bytes(scene)+winst_scene_bytes(vista),gpu_bytes(scene)+gpu_bytes(vista),
            stats.union_bytes,stats.union_limited,world.scenery.nplace,world.scenery.nnode,world.scenery.nzone,
            world.track_collision.count,world.nlights,world.nflares);
        world_neighborhood_free(&world);
        if(!ok && !stats.union_limited)return 1;
    }
    }
    return 0;
}
