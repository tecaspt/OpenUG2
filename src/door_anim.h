#ifndef DOOR_ANIM_H
#define DOOR_ANIM_H

#include <stddef.h>
#include <stdint.h>

enum { DOOR_ANIM_PANELS = 4, DOOR_ANIM_KEYS = 91 };

typedef struct DoorAnim {
    float root[16];
    struct {
        float t[DOOR_ANIM_KEYS][3];
        float q[DOOR_ANIM_KEYS][4];
    } panels[DOOR_ANIM_PANELS];
    int loaded;
} DoorAnim;

typedef struct { uint32_t zone; float root[16]; } DoorAnimZone;
int door_anim_load_zones(DoorAnim *d,const unsigned char *l4ra,size_t size,DoorAnimZone *zones,int capacity);
int door_anim_select(DoorAnim *d,const DoorAnimZone *zones,int count,uint32_t zone);

/* Loads the CC_CAR_LOT_1 placement. Returns 1 on success, 0 on failure.
 * The decoded clip owns no heap memory and retains no pointer to the BUN. */
int door_anim_load(DoorAnim *d, const unsigned char *l4ra, size_t size);
int door_anim_panel_count(const DoorAnim *d);
uint32_t door_anim_panel_model(const DoorAnim *d, int i);
/* Absolute model-to-world transform at key zero, independent of the active shop. */
int door_anim_closed(const DoorAnim *d, const DoorAnimZone *zone, int panel, float out[16]);
/* Column-major transform from closed world vertices to the sampled z-up pose. */
void door_anim_pose(const DoorAnim *d, int i, float key, float m[16]);
/* Converts normalized playhead progress to authored key time. */
float door_open_to_key(float open01);

#endif
