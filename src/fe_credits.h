#ifndef FE_CREDITS_H
#define FE_CREDITS_H
/* Credits.fng: the lines of the user's CREDITS/<language>.TXT roll up the panel. */
#include "gui_view.h"

typedef struct FeCredits {
    char *text;                          /* UTF-8, one line after another, each NUL-terminated */
    const char **line;
    int nlines;
    float ms;
} FeCredits;

int  fcr_open(FeCredits *, const char *dataroot, const char *language);
void fcr_close(FeCredits *);
void fcr_update(FeCredits *, float ms);
/* Position and opacity of a line `age` ms after it entered; 0 once it is gone. */
int  fcr_place(float age, float *y, float *alpha);
void fcr_draw(const FeCredits *, const UgAssets *, UgCanvas *);
#endif
