/* Career traffic: directional track data, density selection and installed records. */
#include "career_heats.h"
#include "nfsu2.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void put32(unsigned char *p, unsigned value)
{
    p[0]=(unsigned char)value; p[1]=(unsigned char)(value>>8);
    p[2]=(unsigned char)(value>>16); p[3]=(unsigned char)(value>>24);
}

static void putfloat(unsigned char *p, float value)
{
    memcpy(p,&value,sizeof value);
}

static void synthetic(void)
{
    unsigned char data[8+296]={0};
    put32(data,0x34201); put32(data+4,296);
    unsigned char *row=data+8;
    memcpy(row,"test",5); row[138]=123; put32(row+140,123);
    row[236+2]=5; row[236+3]=9;
    row[236+4]=255; row[236+5]=30;
    row[236+6]=7; row[236+7]=3;
    row[0xf4]=1;
    putfloat(row+0xf8,500); putfloat(row+0xfc,100);
    putfloat(row+0x100,31); putfloat(row+0x104,32);
    for(int d=0;d<4;d++)putfloat(row+0x108+4*d,.25f+.125f*d);
    N2EventInfo info={0};
    assert(!n2_event_info(data,8,123,&info));
    assert(!n2_event_info(data,sizeof data,124,&info));
    assert(n2_event_info(data,sizeof data,123,&info));
    assert(info.traffic_valid && info.traffic_count[1][0]==5 && info.traffic_count[1][1]==9);
    assert(info.traffic_count[2][0]==-1 && info.traffic_count[2][1]==30);
    assert(info.traffic_placement_valid && info.traffic_skip_start_forward);
    assert(info.traffic_start_distance[0]==500 && info.traffic_start_distance[1]==100);
    assert(info.traffic_start_spacing[0]==31 && info.traffic_start_spacing[1]==32);
    assert(info.traffic_oncoming_share[0]==.25f && info.traffic_oncoming_share[3]==.625f);
    assert(career_traffic_density(&info,0,5,-1)==1);
    assert(career_traffic_density(&info,1,9,-1)==1);
    assert(career_traffic_density(&info,1,6,-1)==1); /* tie with density 3 */
    assert(career_traffic_density(&info,1,15,-1)==2); /* source count clamps to 16 */
    assert(career_traffic_density(&info,0,0,-1)==0);
    assert(career_traffic_density(NULL,0,4,-1)==-1);
    assert(career_traffic_density(&info,2,4,-1)==-1);
    assert(career_traffic_density(&info,0,4,3)==3); /* explicit selection wins */
    assert(career_traffic_density(&info,0,4,0)==0);
    assert(career_traffic_density(&info,0,4,4)==-1);
    N2EventInfo no_density=info;
    no_density.traffic_count[1][0]=no_density.traffic_count[2][0]=no_density.traffic_count[3][0]=0;
    assert(career_traffic_density(&no_density,0,4,-1)==-1);
    put32(row+0x100,0x7fc00000u);
    assert(n2_event_info(data,sizeof data,123,&info) && !info.traffic_placement_valid && info.traffic_valid);
    putfloat(row+0x100,31); putfloat(row+0x10c,1.5f);
    assert(n2_event_info(data,sizeof data,123,&info) && !info.traffic_placement_valid);
    putfloat(row+0x10c,.375f);
    assert(n2_event_info(data,sizeof data,123,&info) && info.traffic_placement_valid);
    CdRace race={.nheat=1,.heat={{123,0,1}}};
    assert(career_heat_traffic_target(&race,0,123,&info)==0);
    race.raw[0x36]=1;
    assert(career_heat_options(&race,0).traffic==1);
    assert(career_heat_traffic_target(&race,0,123,&info)==5);
    race.heat[0].dir=1;
    assert(career_heat_traffic_target(&race,0,123,&info)==9);
    race.raw[0x36]=2; race.heat[0].dir=0;
    assert(career_heat_traffic_target(&race,0,123,&info)==0);
    race.heat[0].dir=1;
    assert(career_heat_traffic_target(&race,0,123,&info)==16);
    race.raw[0x36]=3;
    assert(career_heat_traffic_target(&race,0,123,&info)==3);
    race.raw[0x36]=4;
    assert(career_heat_options(&race,0).traffic==-1);
    assert(career_heat_traffic_target(&race,0,123,&info)==-1);
    race.raw[0x36]=1;
    assert(career_heat_traffic_target(NULL,0,123,&info)==-1);
    assert(career_heat_traffic_target(&race,0,123,NULL)==-1);
    assert(career_heat_traffic_target(&race,-1,123,&info)==-1);
    assert(career_heat_traffic_target(&race,1,123,&info)==-1);
    assert(career_heat_traffic_target(&race,0,124,&info)==-1);
    info.traffic_valid=0;
    assert(career_heat_traffic_target(&race,0,123,&info)==-1);
    assert(!career_traffic_allowed(12,N2_RACE_DRIFT,0));
    assert(career_traffic_allowed(12,N2_RACE_DRIFT,1));
    assert(career_traffic_allowed(12,N2_RACE_CIRCUIT,0) && !career_traffic_allowed(0,N2_RACE_CIRCUIT,0));
    assert(!career_traffic_allowed(12,N2_RACE_STREETX,0));
    assert(!career_traffic_allowed(-1,N2_RACE_DRIFT,0));
    assert(career_traffic_allowed(-1,N2_RACE_DRIFT,1));
    assert(!career_traffic_allowed(-1,N2_RACE_URL,0));
    assert(rr_traffic_target(&(RrOptions){-1,2,-1,0,0},7)==8);
    assert(rr_roam_traffic_target(7,0,0,0)==7);
}

int main(void)
{
    synthetic();
    const char *root=getenv("OPENUG2_DATA");
    if (!root || !*root) { puts("career_traffic_test: PASS synthetic; installed data skipped"); return 0; }
    char path[1024]; snprintf(path,sizeof path,"%s/GLOBAL/GLOBALB.BUN",root);
    FILE *f=fopen(path,"rb"); assert(f);
    assert(!fseek(f,0,SEEK_END)); long size=ftell(f); assert(size>0); rewind(f);
    unsigned char *data=malloc((size_t)size); assert(data);
    assert(fread(data,1,(size_t)size,f)==(size_t)size); fclose(f);
    static CareerData cd; assert(cd_parse_globalb(&cd,data,(size_t)size)>0);
    N2Leaf leaves[8]; int nleaves=0;
    n2_find_leaves(data,0,size,0x34201u,leaves,&nleaves,8);
    int heats=0,max_traffic=0,max_total=0,url=0,drift=0;
    for(int i=0;i<cd.nrace;i++) {
        const CdRace *race=&cd.race[i];
        for(int h=0;h<race->nheat;h++) {
            N2EventInfo info={0}; int id=race->heat[h].track;
            assert(n2_event_info(data,size,id,&info));
            assert(info.traffic_placement_valid);
            int matched=0;
            for(int l=0;l<nleaves && !matched;l++) {
                if(leaves[l].size%296)continue;
                for(long at=leaves[l].off;at<leaves[l].off+leaves[l].size;at+=296) {
                    const unsigned char *b=data+at;
                    if(n2_u32(b+140)!=(uint32_t)id || !memchr(b,0,64) || n2_u32(b+152)>100000)continue;
                    assert((int)(int16_t)(b[138] | b[139]<<8)==id);
                    matched=1; break;
                }
            }
            assert(matched);
            int n=career_heat_traffic_target(race,h,id,&info);
            assert(n>=0 && n<=16);
            assert(career_heat_options(race,h).traffic==race->raw[0x36]);
            if(n>max_traffic)max_traffic=n;
            if(n+race->nai+1>max_total)max_total=n+race->nai+1;
            if(race->category==CD_CAT_URL) { assert(n==0); url++; }
            if(info.kind==N2_RACE_DRIFT && !info.downhill && n>0) drift++;
            heats++;
        }
    }
    assert(cd.nrace==224 && heats==251 && max_traffic==12 && max_total==16);
    assert(url==51 && drift>0);
    printf("career_traffic_test: PASS %d races %d heats; max traffic %d, total %d; URL %d, drift with traffic %d\n",
           cd.nrace,heats,max_traffic,max_total,url,drift);
    free(data); return 0;
}
