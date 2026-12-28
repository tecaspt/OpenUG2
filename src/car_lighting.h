#ifndef CAR_LIGHTING_H
#define CAR_LIGHTING_H
/* Retail car lighting model (front end), reimplemented from facts recorded in
 * reports/parity/car-fx/CAR-FX.md (workspace branch):
 *  - light sets: FRONTEND/FrontB.lzc chunk 0x0003B700, 0x74-byte records
 *    {u32 name hash, ..., +0x20: 3 x {u32 camera_relative, heading deg, elevation deg, r, g, b, intensity}};
 *  - light materials: GLOBAL/GLOBALB.BUN chunks 0x00135200 (u32 hash at +0x0C, 28 floats at +0x30);
 *  - the 10-term spherical-harmonic light the car shader evaluates on N and on the reflected vector,
 *    and the per-material min/range/power constants derived from the 28 floats. */
#include <stdint.h>
#include <stddef.h>

typedef struct ClLight { uint32_t camera_relative; float heading, elevation, rgb[3], intensity; } ClLight;
typedef struct ClLightSet { uint32_t hash; ClLight light[3]; } ClLightSet;
typedef struct ClMaterial { uint32_t hash; float f[28]; } ClMaterial;

/* Shader constants for one material: diffuse min/range (rgba), specular/envmap min/range (rgb in xyz),
 * pow.x = specular power, pow.y = envmap power. */
typedef struct ClMatConsts { float diffuse_min[4], diffuse_range[4], spec_min[4], spec_range[4],
                             env_min[4], env_range[4], pow[4]; } ClMatConsts;

typedef struct ClData {
    ClLightSet *sets; int nsets;
    ClMaterial *mats; int nmats;
} ClData;

/* Loads both tables from the game root; returns 1 when both were found. */
int  cl_load(ClData *d, const char *root);
void cl_free(ClData *d);
/* Returns the retail fallback when the named set is missing. */
const ClLightSet *cl_find_set(const ClData *d, const char *name);
const ClMaterial *cl_find_material(const ClData *d, uint32_t hash);

/* Parsers over already-loaded buffers (exposed for tests). */
int cl_parse_sets(const unsigned char *data, size_t len, ClLightSet **out);
int cl_parse_materials(const unsigned char *data, size_t len, ClMaterial **out);

/* Builds sh[10][4] in the car's object space.
 * view_to_world: 3x3 rotation (row-major, columns = camera right/up/back in world, GL eye axes) used for
 * camera-relative lights; world_to_object: 3x3 rotation (row-major) taking world directions to object space. */
void cl_build_sh(const ClLightSet *set, const float view_to_world[9], const float world_to_object[9],
                 float sh[10][4]);

/* A world light already reduced to a world direction (towards the light) and attenuated RGB. */
typedef struct ClWorldLight { float dir[3], rgb[3]; } ClWorldLight;
/* Spatial attenuation of an eligible world light (squared distances). */
float cl_world_light_attenuation(float distance_squared, float inner_squared, float outer_squared);
/* The fixed driving rig at 0x7f3f00 (camera relative, white, 0.50/0.35/0.10). */
const ClLightSet *cl_driving_set(void);
/* The character set at 0x7f3ff0 (camera relative, white, three lights of 0.2): skinned models within 100 m of
 * the camera (0x5d6c97 -> 0x48f600). */
const ClLightSet *cl_character_set(void);
/* cl_build_sh plus gathered world lights and the optional common RGB normalisation (0x82dae4). */
void cl_build_sh_ex(const ClLightSet *set, const ClWorldLight *extra, int nextra, int rgb_normalise,
                    const float view_to_world[9], const float world_to_object[9], float sh[10][4]);

/* Draw flags come from the geometry range; reflections is the scene setting. */
void cl_material_consts(const float f[28], unsigned draw_flags, int reflections, ClMatConsts *c);

/* Retail eye clamp for the front end: object-space eye scaled to a length in [2.78, 8.0]. */
void cl_local_eye(const float eye_object[3], float out[4]);
void cl_local_eye_clamp(const float eye_object[3], float eye_max, float out[4]);
/* Fills the UG2Params car-model uniforms (SH in part space, eye, view rows, material constants)
 * for one draw. Returns 0 (and clears uCarModel) without a usable light material. */
struct UG2Params;
/* Apply the trunk animation's light scale to the regular audio group. */
void cl_audio_light_scale(struct UG2Params *p, int audio_lit, float trunk_open);
/* Resolve a painted CARSKIN slice; a missing paint leaves its authored material. */
uint32_t cl_paint_material(uint32_t material, uint32_t paint_material);

int cl_draw_setup(const ClData *data, const ClLightSet *set, const ClWorldLight *extra, int nextra,
                  int rgb_normalise, float eye_max, struct UG2Params *p, const float view[16],
                  const float model[16], const float eye[3], uint32_t material, unsigned draw_flags);

#endif
