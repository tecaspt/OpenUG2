/* Game-thread state. Both maps borrow the current track's bundle. */
#ifndef OPENUG2_CITY_AMBIENCE_HOST_H
#define OPENUG2_CITY_AMBIENCE_HOST_H
#include "city_ambience_map.h"
#include "city_ambience_control.h"

typedef struct {
    CityAmbienceMap map;
    CityAmbienceControl control;
    const CityAmbienceMix *profile;
} CityAmbienceHost;

static inline void city_ambience_track(CityAmbienceHost *h, const unsigned char *bundle, long n) {
    *h=(CityAmbienceHost){0};
    city_ambience_map_load(&h->map,bundle,n);
}

static inline CityAmbienceLevel city_ambience_frame(CityAmbienceHost *h, const CityAmbienceMix *mix,
                                                    const float *pos, float dt, CityAmbienceInput in) {
    int zone, level;
    if (!mix || !(mix->engine_gain>0) || !isfinite(mix->engine_gain) || !pos ||
        !city_ambience_at(&h->map,pos[0],pos[1],&zone,&level) || zone<0) {
        h->profile=NULL;
        h->control=(CityAmbienceControl){0};
        return (CityAmbienceLevel){.zone=-1};
    }
    if (h->profile!=mix) {
        h->control=(CityAmbienceControl){0};
        h->profile=mix;
    }
    /* The final stream write takes the raw destination, without the
     * temporary Volumes-map adjustment (docs/parity/AUDIO.md). */
    return city_ambience_tick(mix,&h->control,zone,dt,in);
}
#endif
