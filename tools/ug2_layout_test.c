/* Compare C member offsets and types to glslang's std140 reflection for each
 * stage. The input is glslangValidator -V -l -q --reflect-all-block-variables. */
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "render_params.h"

/* GLSL sampler-unit placeholders have different names; the two shadow units
 * occupy consecutive elements of one C array. Check C types and shapes at
 * compile time, then compare reflected order, type, count and stride. */
#define MEMBER(f) (((UG2Params *)0)->f)
#define TYPE_CHECK(f, t) (0 * sizeof(char[_Generic(&MEMBER(f), t: 1, default: -1)]))
#define FIELD(f, name, gl, n, stride, t) \
    {#f, name, offsetof(UG2Params, f) + TYPE_CHECK(f, t), gl, n, stride}
#define FLOAT(f) FIELD(f, #f, 0x1406, 1, 0, float *)
#define INT(f, name) FIELD(f, name, 0x1404, 1, 0, int32_t *)
#define VEC3(f) FIELD(f, #f, 0x8b51, 1, 0, float (*)[3])
#define VEC4(f) FIELD(f, #f, 0x8b52, 1, 0, float (*)[4])
#define MAT4(f) FIELD(f, #f, 0x8b5c, 1, 0, float (*)[16])
#define VEC4_ARRAY(f, n) FIELD(f, #f, 0x8b52, n, 16, float (*)[n][4])
#define MAT4_ARRAY(f, n) FIELD(f, #f, 0x8b5c, n, 64, float (*)[n][16])

static const struct {
    const char *c_name, *glsl_name;
    size_t offset;
    unsigned type, count, stride;
} fields[] = {
    MAT4(uMVP), MAT4(uModel), MAT4_ARRAY(uHeadShadowMVP, 2),
    VEC4_ARRAY(uWetLightPos, 8), VEC4_ARRAY(uWetLightColor, 8),
    VEC4_ARRAY(uHeadPos, 2), VEC4(uReflectionParams), VEC4(uHeadShape),
    VEC3(uColor), FLOAT(uVColor), VEC3(uLight), FLOAT(uUseTex),
    VEC3(uFogColor), FLOAT(uFogDensity), VEC3(uCamPos), FLOAT(uUnlit),
    VEC3(uEnvOrigin), FLOAT(uEnvReady), VEC3(uEmissive), FLOAT(uAlpha),
    VEC3(uHeadForward), FLOAT(uSoft), VEC3(uHeadRight), FLOAT(uSpec),
    VEC3(uHeadUp), FLOAT(uDecal), FLOAT(uAmbient), FLOAT(uDiffuse),
    FLOAT(uEnv), FLOAT(uUVCheck), FLOAT(uGloss), FLOAT(uFlipN),
    FLOAT(uWetness), FLOAT(uWeatherTime), FLOAT(uRainIntensity),
    FLOAT(uPaintLights), FLOAT(uRoadReflection), FLOAT(uPaintMask),
    FLOAT(uRimTint), FLOAT(uVista), FLOAT(uAlphaTest), FLOAT(uTextureAlpha),
    FLOAT(uEmissiveTex), FLOAT(uFresnel), FLOAT(uClearcoat), FLOAT(uHeadGain),
    FLOAT(uHeadLow), FLOAT(uHeadShadow), INT(uTex, "uTex_unit"),
    INT(uEnvCube, "uEnvCube_unit"), INT(uReflectionColor, "uReflectionColor_unit"),
    INT(uReflectionDepth, "uReflectionDepth_unit"),
    INT(uHeadShadowMap[0], "uHeadShadowMap0_unit"),
    INT(uHeadShadowMap[1], "uHeadShadowMap1_unit"),
    VEC4_ARRAY(uCarSH, 10), VEC4_ARRAY(uCarMat, 7), VEC4(uCarEye),
    VEC4_ARRAY(uCarView, 3), FLOAT(uCarModel), FLOAT(uTrackFogStart),
    FLOAT(uTrackFogFloor), FLOAT(uPoolOn), INT(uHeadPool, "uHeadPool_unit"),
    FLOAT(uPoolPad), VEC4(uPoolOrigin), VEC4(uPoolFwd), VEC4(uPoolRight),
    VEC4(uPoolShape), VEC4(uPoolColor),
};

_Static_assert(sizeof(float) == 4 && sizeof(int32_t) == 4, "std140 uses 32-bit scalars");
_Static_assert(_Alignof(UG2Params) == 16, "std140 block alignment");
_Static_assert(TYPE_CHECK(uHeadShadowMap, int32_t (*)[2]) == 0, "two shadow units");

static int check(const char *stage, const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) { perror(path); return 1; }
    const size_t expected = sizeof fields / sizeof fields[0];
    size_t i = 0, bytes = 0, members = 0;
    int binding = -1, blocks = 0, failed = 0;
    char line[512];
    printf("%s UG2Params\n%-22s %5s  %5s  %s\n", stage, "C field", "C", "GLSL", "GLSL field");
    while (fgets(line, sizeof line, fp)) {
        char name[64];
        size_t offset;
        unsigned type, count, stride = 0;
        if (strncmp(line, "UG2Params.", 10) == 0) {
            const char *array = strstr(line, ", arrayStride ");
            if (sscanf(line, "UG2Params.%63[^:]: offset %zu, type %x, size %u",
                       name, &offset, &type, &count) != 4 ||
                (array && sscanf(array, ", arrayStride %u", &stride) != 1)) {
                fprintf(stderr, "%s: invalid member reflection: %s", stage, line);
                failed = 1;
                continue;
            }
            if (i >= expected) {
                printf("%-22s %5s  %5zu  %s (unexpected)\n", "-", "-", offset, name);
                failed = 1;
            } else {
                int match = !strcmp(fields[i].glsl_name, name) && fields[i].offset == offset &&
                            fields[i].type == type && fields[i].count == count && fields[i].stride == stride;
                printf("%-22s %5zu  %5zu  %s%s\n", fields[i].c_name, fields[i].offset,
                       offset, name, match ? "" : " (mismatch)");
                if (!match) {
                    printf("  expected %s: type 0x%x, count %u, stride %u; got 0x%x, %u, %u\n",
                           fields[i].glsl_name, fields[i].type, fields[i].count, fields[i].stride,
                           type, count, stride);
                    failed = 1;
                }
            }
            i++;
        } else if (strncmp(line, "UG2Params:", 10) == 0) {
            int index;
            unsigned stages;
            if (sscanf(line, "UG2Params: offset -1, type %*x, size %zu, index %d, binding %d, stages %u, numMembers %zu",
                       &bytes, &index, &binding, &stages, &members) == 5) blocks++;
        }
    }
    if (ferror(fp)) { perror(path); failed = 1; }
    fclose(fp);
    for (size_t j = i; j < expected; j++)
        printf("%-22s %5zu  %5s  %s (missing)\n", fields[j].c_name, fields[j].offset, "-", fields[j].glsl_name);
    printf("size: C %zu, GLSL %zu; members: C %zu, GLSL %zu; binding: %d\n",
           sizeof(UG2Params), bytes, expected, members, binding);
    return failed || i != expected || blocks != 1 || bytes != sizeof(UG2Params) ||
           members != expected || binding != 0;
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "usage: %s VERT_REFLECTION FRAG_REFLECTION\n", argv[0]);
        return EXIT_FAILURE;
    }
    int vert = check("vertex", argv[1]);
    int frag = check("fragment", argv[2]);
    printf("ug2-layout-test: vertex %s, fragment %s\n", vert ? "FAIL" : "PASS", frag ? "FAIL" : "PASS");
    return vert || frag ? EXIT_FAILURE : EXIT_SUCCESS;
}
