#ifndef OPENUG2_GAME_CATALOG_H
#define OPENUG2_GAME_CATALOG_H
#include <stdint.h>
/* Retail event/region/car catalogue built from the installed data (local only). */
#define GC_MAX_EVENTS 128
typedef struct GcEvent { int id; char region[8]; int kind,circuit,downhill,allows_reverse,length_m,area; uint32_t name_key, flags; } GcEvent;
typedef struct GcCar { char name[32]; int traffic, rated, retail_type; float rating[3]; /* accel, top speed, handling */ int opponent_scored; float opponent_score; } GcCar;
typedef struct GcRegion { char track[16],stem[8]; int nevents; } GcRegion;
typedef struct GameCatalog { GcEvent ev[GC_MAX_EVENTS]; int nev, retail_events; GcCar car[64]; int ncar; GcRegion region[8]; int nregion; } GameCatalog;
/* Retail selector 0x4984b0; area 5 mode dispatch at 0x4984f1. */
static inline uint32_t gcat_track_icon(int area,int kind) {
    static const uint32_t areas[]={0xb5a633a0u,0x79cead40u,0x4b938e3cu,0x4fde6febu,0x6ba31820u};
    if(area>=0 && area<5)return areas[area];
    if(area==5) {
        switch(kind) {
        case 3:return 0x9574fa59u;
        case 4:return 0x441467b4u;
        case 6:return 0xc5fa3835u;
        case 5:return 0x2b36255fu;
        }
    }
    return 0x74ce8c0bu;
}
/* Returns 1 on success (at least one event), 0 on failure. Events follow table order. */
int gcat_build(GameCatalog *c,const char *dataroot);
#endif
