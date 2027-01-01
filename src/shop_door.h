#ifndef SHOP_DOOR_H
#define SHOP_DOOR_H
#include <stdint.h>
#include <stddef.h>
#include "nfsu2.h"
/* Shop garage door: four panel placements (group 0xb8a18038 in TRACKS/L4RA.BUN) driven by the NIS
 * DOOR_POSITION controller (src/nis_anim.h NisDoor). Facts: docs/parity/M9-NIS.md section 8. */
int shop_door_model(uint32_t model_key);              /* 1 for the four panel model hashes */
int shop_door_load(const unsigned char *l4ra, size_t size);   /* decode panel motion; 0 when absent */
/* Resolve the model's static placement to one animated instance. Return its
 * zone and key-zero model matrix, or zero to keep the static placement. */
uint32_t shop_door_place(const N2Scene *model,uint32_t key,const float placement[16],float out[16]);
/* A failed bind disables motion. The next update restores the previous door. */
int shop_door_bind(const N2Scene *scene,uint32_t zone);
void shop_door_set_open(float open01);                 /* controller state, 0 closed .. 1 open */
/* Moves one door mesh to the current pose; returns 1 when its vertices changed. */
int shop_door_update_mesh(N2Mesh *m);
void shop_door_forget(const N2Mesh *meshes, int count);  /* drop cached panels of a scene being freed */
#endif
