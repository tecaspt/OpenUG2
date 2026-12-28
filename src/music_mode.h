/* Music context, including a career visit to the frontend. */
#ifndef MUSIC_MODE_H
#define MUSIC_MODE_H

#include "game_flow.h"
#include "music_player.h"

/* returning: the trip back to Main is loading. loading: a car/track/garage load is outstanding. */
static inline MusicMode music_mode_for(MusicMode now, int flow_enabled, int flow_state,
                                       int returning, int loading, int frontend_visit)
{
    if (!flow_enabled) return MUSIC_WORLD;
    if (returning || flow_state == GF_QUIT_MAIN || flow_state == GF_QUIT_STOP || flow_state == GF_QUIT_READY)
        return MUSIC_SILENT;
    if (frontend_visit) return MUSIC_FRONT;
    if (flow_state == GF_IDLE || flow_state == GF_QR_TRACK) return MUSIC_FRONT;
    if (now == MUSIC_WORLD) return MUSIC_WORLD;     /* reloads inside the world keep the song */
    if (!loading && (flow_state == GF_RUNNING || flow_state == GF_WAIT_RACE || flow_state == GF_RESULTS))
        return MUSIC_WORLD;
    return MUSIC_SILENT;
}

#endif
