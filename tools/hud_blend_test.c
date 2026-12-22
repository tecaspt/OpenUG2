#include <stdio.h>
#include "hud_asset.h"
static int N, F;
#define CK(c) do { N++; if (!(c)) { F++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)
int main(void) {
    /* retail switch 0x5bccbc: 1 = SRCALPHA/INVSRCALPHA, 2 = SRCALPHA/ONE */
    CK(ha_blend_pipe(0, 0) == HA_PIPE_ALPHA);
    CK(ha_blend_pipe(1, 0) == HA_PIPE_ALPHA);
    CK(ha_blend_pipe(2, 0) == HA_PIPE_ADD);
    /* 5 (DESTALPHA/INVDESTALPHA) is used by no HUD texture: ordinary blending */
    CK(ha_blend_pipe(5, 0) == HA_PIPE_ALPHA);
    /* 6 (DESTALPHA/ONE) is only reached through the NOS mask draw */
    CK(ha_blend_pipe(6, 0) == HA_PIPE_ALPHA);
    CK(ha_blend_pipe(6, 1) == HA_PIPE_ADD);
    CK(ha_blend_pipe(1, 1) == HA_PIPE_ADD);
    CK(ha_blend_pipe(255, 0) == HA_PIPE_ALPHA);
    printf("hud_blend_test: %d checks, %d failed\n", N, F);
    return F ? 1 : 0;
}
