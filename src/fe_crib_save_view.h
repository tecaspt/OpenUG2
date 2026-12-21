#ifndef FE_CRIB_SAVE_VIEW_H
#define FE_CRIB_SAVE_VIEW_H
#include "fe_crib_save.h"
#include "gui_view.h"
typedef struct {
    GvScreen scr;
    int page, focus, show;
    char profile[64], message[512], button[3][96];
} FeCribSaveView;
void fcsv_open(FeCribSaveView *v, UgAssets *assets, const char *profile);
void fcsv_sync(FeCribSaveView *v, UgAssets *assets, const FeCribSave *save, float ms);
void fcsv_close(FeCribSaveView *v);
/* Coordinates are on the authored 640x480 canvas, centred at (0,0). */
int fcsv_hit(const FeCribSave *save, float x, float y);
#endif
