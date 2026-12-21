#ifndef FE_DYNO_NOS_VIEW_H
#define FE_DYNO_NOS_VIEW_H
#include "ugui/ugui_scene.h"
#include <stdio.h>
#include <string.h>

/* Show the authored grid and fixed controls; the application draws live geometry. */
static inline int fe_dyno_nos_bind(UgScene *scene) {
    if (!scene) return 0;
    int root=ug_scene_find_name(scene,0xed03d1d3u);
    int icon=ug_scene_find_name(scene,0x9c90d375u);
    if (root<0 || icon<0 || !scene->nodes[icon].tex) return 0;
    for (int i=0;i<scene->n;i++) {
        int p=i, remaining=scene->n;
        while (p>=0 && p<scene->n && p!=root && remaining-- > 0) p=scene->nodes[p].parent;
        if (p==root) scene->nodes[i].app_hidden=0;
    }
    const uint32_t shown[] = {0x9b483b01u, 0x9b483b02u,
        0xd1cda594u, 0x9345e4a7u, 0x654668ecu, 0xcb9a2c64u};
    for (unsigned i=0;i<sizeof shown/sizeof shown[0];i++) {
        int at=ug_scene_find_name(scene,shown[i]);
        if (at>=0 && (scene->nodes[at].obj->type==UG_OBJ_TEXT || scene->nodes[at].tex))
            scene->nodes[at].app_hidden=0;
    }
    return 1;
}
static inline void fe_dyno_nos_captions(UgScene *scene, const char *duration, const char *torque) {
    if (!scene) return;
    int at=ug_scene_find_name(scene,0x83841a5eu);
    if (at>=0) scene->nodes[at].text_override=duration;
    at=ug_scene_find_name(scene,0xcb9a2c64u);
    if (at>=0) scene->nodes[at].text_override=torque;
}
static inline void fe_dyno_nos_title(char *out, size_t size, const char *format, const char *unit) {
    if (!out || !size || !format || !unit) return;
    const char *place=strstr(format,"%s");
    if (place) snprintf(out,size,"%.*s%s%s",(int)(place-format),format,unit,place+2);
    else snprintf(out,size,"%s",format);
}
#endif
