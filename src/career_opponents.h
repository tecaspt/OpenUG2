#ifndef OPENUG2_CAREER_OPPONENTS_H
#define OPENUG2_CAREER_OPPONENTS_H
#include "career_data.h"
#include "race_ai_source.h"
#include <string.h>
#include <stdio.h>

typedef struct CareerOpponentCar { char car[32], preset[32]; } CareerOpponentCar;
static int career_opponent_suv(const char *car) {
    return !strcmp(car,"ESCALADE") || !strcmp(car,"HUMMER") || !strcmp(car,"NAVIGATOR");
}
/* Rivals without a car of their own come in one of the `keep` models nearest to the player's in pace (our choice, as the
 * project has it upstream). seconds: a stock car's time to about 100 km/h, 0 when unknown; far[j]=1 for one too far off.
 * Without the player's time, or with no more than `keep` models to choose from, none is. */
static void career_opponent_pace(char names[][64],const float *seconds,int count,const char *player,int suv,int keep,
        unsigned char *far) {
    float own=0;memset(far,0,(size_t)count);
    for(int j=0;j<count;j++)if(!strcmp(names[j],player))own=seconds[j];
    if(!(own>0) || keep<1)return;
    for(int j=0;j<count;j++) {
        if(!strcmp(names[j],player) || career_opponent_suv(names[j])!=(suv!=0) || !(seconds[j]>0))continue;
        float apart=seconds[j]>own?seconds[j]-own:own-seconds[j];int nearer=0;
        for(int n=0;n<count;n++) {
            if(n==j || !strcmp(names[n],player) || career_opponent_suv(names[n])!=(suv!=0) || !(seconds[n]>0))continue;
            float other=seconds[n]>own?seconds[n]-own:own-seconds[n];
            nearer+=other<apart || (other==apart && n<j);
        }
        far[j]=nearer>=keep;
    }
}
/* The event id and installed model order select ordinary cars deterministically. far: from above, or NULL. */
static CareerOpponentCar career_opponent_car(const CareerData *cd,const RaceAiSourceEvent *event,
        char names[][64],int count,const char *player,int suv,unsigned event_id,int slot,
        const CareerOpponentCar previous[],int nprevious,const unsigned char *far) {
    CareerOpponentCar out={{0},{0}};
    if(event && slot<event->count && event->driver[slot].preset_hash)
        for(int p=0;p<cd->npreset;p++)if(cd->preset[p].name_hash==event->driver[slot].preset_hash) {
            snprintf(out.car,sizeof out.car,"%s",cd->preset[p].car);
            snprintf(out.preset,sizeof out.preset,"%s",cd->preset[p].name);
            return out;
        }
    for(int pass=far?-1:0;pass<3 && !out.car[0];pass++)for(int j=0;j<count;j++) {
        int at=(int)((j+(unsigned)slot*7919u+event_id)%(unsigned)count);
        const char *candidate=names[at];
        int used=0;
        if(pass<0 && far[at])continue;
        if(pass<=0 && player && !strcmp(candidate,player))continue;
        for(int n=0;n<nprevious;n++)if(!strcmp(candidate,previous[n].car))used=1;
        if(event)for(int n=slot+1;n<event->count;n++)
            for(int p=0;p<cd->npreset;p++)
                if(event->driver[n].preset_hash && cd->preset[p].name_hash==event->driver[n].preset_hash &&
                   !strcmp(candidate,cd->preset[p].car))used=1;
        if(career_opponent_suv(candidate)!=(suv!=0) || (pass<2 && used))continue;
        snprintf(out.car,sizeof out.car,"%.31s",candidate);break;
    }
    return out;
}
/* An opponent without a preset wears one of the catalogue's gloss or metallic paints: which one is our choice,
 * fixed per event and place on the grid so that a restart shows the same field. 0 without a catalogue. */
static uint32_t career_opponent_paint(const CareerData *cd,unsigned event_id,int slot) {
    int n=0;
    for(int k=0;k<cd->npaint;k++)n+=cd->paint[k].group<=CD_PAINT_METAL;
    if(!n || slot<0)return 0;
    int want=(int)((event_id*37u+(unsigned)slot*53u)%(unsigned)n);
    for(int k=0;k<cd->npaint;k++)if(cd->paint[k].group<=CD_PAINT_METAL && !want--)return cd->paint[k].key;
    return 0;
}
#endif
