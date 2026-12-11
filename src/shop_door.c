/* Shop garage door panels: retains each panel's closed (world-placed) vertices and applies the
 * decoded panel pose for the controller's open fraction. Pose decode: src/door_anim.c. */
#include "shop_door.h"
#include "door_anim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const uint32_t door_models[4] = {0x10246183u, 0x142ef2a4u, 0x183983c5u, 0x1c4414e6u}; /* A..D */
static DoorAnim door;
static int door_loaded;
static float door_open; static int door_logged_open;
typedef struct { const float *verts; int panel, nverts; float *closed; float applied; } DoorMesh;
static DoorMesh *meshes; static int nmeshes, cap;

int shop_door_model(uint32_t key) {
    for (int i = 0; i < 4; i++) if (key == door_models[i]) return 1;
    return 0;
}
int shop_door_load(const unsigned char *l4ra, size_t size) {
    door_loaded = l4ra && door_anim_load(&door, l4ra, size) && door_anim_panel_count(&door) == 4;
    return door_loaded;
}
void shop_door_set_open(float open01) { door_open = open01 < 0 ? 0 : open01 > 1 ? 1 : open01; }
void shop_door_forget(const N2Mesh *ms, int count) {
    for (int i = 0; i < nmeshes;) {
        int gone = 0;
        for (int k = 0; k < count && !gone; k++) gone = ms[k].prop_door && ms[k].verts == meshes[i].verts;
        if (gone) { free(meshes[i].closed); meshes[i] = meshes[--nmeshes]; } else i++;
    }
}
static DoorMesh *door_mesh(N2Mesh *m) {
    for (int i = 0; i < nmeshes; i++) if (meshes[i].verts == m->verts && meshes[i].nverts == m->nverts) return meshes + i;   /* the vertex buffer survives scene-array moves */
    int panel = -1;
    for (int i = 0; i < 4 && door_loaded; i++) if (door_anim_panel_model(&door, i) == m->world_model_key) panel = i;
    if (panel < 0) return NULL;
    if (nmeshes == cap) {
        int n = cap ? cap * 2 : 16; DoorMesh *g = realloc(meshes, (size_t)n * sizeof *g);
        if (!g) return NULL;
        meshes = g; cap = n;
    }
    float *closed = malloc((size_t)m->nverts * 5 * sizeof *closed);
    if (!closed) return NULL;
    memcpy(closed, m->verts, (size_t)m->nverts * 5 * sizeof *closed);
    meshes[nmeshes] = (DoorMesh){m->verts, panel, m->nverts, closed, 0};
    printf("shop door: panel %c mesh %d verts\n", 'A' + panel, m->nverts);
    return meshes + nmeshes++;
}
int shop_door_update_mesh(N2Mesh *m) {
    if (!m || !m->prop_door || !door_loaded) return 0;
    DoorMesh *d = door_mesh(m);
    if (!d || (d->applied == door_open && m->prop_revision)) return 0;
    float x[16]; door_anim_pose(&door, d->panel, door_open_to_key(door_open), x);
    for (int v = 0; v < m->nverts; v++) {
        const float *c = d->closed + v * 5; float *o = m->verts + v * 5;
        for (int a = 0; a < 3; a++) o[a] = x[a] * c[0] + x[4 + a] * c[1] + x[8 + a] * c[2] + x[12 + a];
    }
    if (door_open == 1.0f && !door_logged_open) {   /* one-shot evidence that the panels reached the open pose */
        door_logged_open = 1;
        printf("shop door: open, panel %c vertex 0 at (%.2f %.2f %.2f)\n", 'A' + d->panel, m->verts[0], m->verts[1], m->verts[2]);
    }
    d->applied = door_open; m->prop_revision++;
    return 1;
}
