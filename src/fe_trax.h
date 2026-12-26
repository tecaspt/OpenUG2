#ifndef FE_TRAX_H
#define FE_TRAX_H
/* EA TRAX options page (EA_Trax_Jukebox.fng, screen class EATraxScreen: constructor 0x553c70, message
 * handler 0x56b1c0): the play order and, per song, where it plays. Held moves update the profile
 * immediately (0x551052); other edits are committed on Back. */
#include "gui_view.h"
#include "music_chyron.h"
#include "settings.h"

#define FTX_ROWS 4                       /* visible songs (0x553cd8) */
typedef struct FeTrax {
    StTraxEntry entry[ST_TRAX_COUNT];
    uint32_t order;                      /* 0 sequential, 1 random */
    int focus, top, shown, grabbed;
    StProfile *profile;
    GvScreen *scr;
    int number[FTX_ROWS], artist[FTX_ROWS], title[FTX_ROWS], album[FTX_ROWS], mode[FTX_ROWS];
    int box[FTX_ROWS], left[FTX_ROWS], right[FTX_ROWS];
    int header, header_left, header_right, tab, rail, up, down, grab_caption;
    char number_text[FTX_ROWS][12], title_text[FTX_ROWS][CHYRON_TEXT + 3];
} FeTrax;

void ftx_open(FeTrax *, StProfile *);
/* Returns 1 when the profile changed. */
int  ftx_commit(const FeTrax *, StProfile *);
void ftx_move(FeTrax *, int dir);        /* Up / Down: stops at both ends */
void ftx_grab(FeTrax *);                 /* toggle list rearrangement (0x56b2da) */
void ftx_mode(FeTrax *, int dir);        /* Left / Right: wraps Off, Menu, Racing, All (0x53deb0) */
void ftx_order(FeTrax *);                /* 0x5241e0 */
int  ftx_song(const FeTrax *);           /* track of the focused row, for Accept (0x56b1fe) */
/* A tap in centred 640x480 coordinates. Returns 1 when it was used, 2 when it asks for playback. */
int  ftx_tap(FeTrax *, float x, float y);
int  ftx_bind(FeTrax *, GvScreen *);     /* 0: an authored object is missing */
void ftx_sync(FeTrax *, const ChyronSong *songs /* CHYRON_SONGS or NULL */);
#endif
