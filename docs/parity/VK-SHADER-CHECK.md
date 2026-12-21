# Vulkan shader check

## Vulkan 1.0 compilation

Run from a checkout of `f5a205fc248afa226abbc8f2e89bb735d9d6ee33` (before), then from the fixed checkout (after):

```sh
out=$(mktemp -d)
for shader in src/shaders/vk/*; do
    output="$out/${shader##*/}.spv"
    glslangValidator -V --target-env vulkan1.0 -o "$output" "$shader" || exit 1
    spirv-val --target-env vulkan1.0 "$output" || exit 1
done
```

Before and after: both runs exited 0 and produced the same output below. `spirv-val` emitted no diagnostics.

```text
src/shaders/vk/frontend.frag
src/shaders/vk/frontend.vert
src/shaders/vk/headlight_shadow.frag
src/shaders/vk/headlight_shadow.vert
src/shaders/vk/hud.frag
src/shaders/vk/hud.vert
src/shaders/vk/ug2.frag
src/shaders/vk/ug2.vert
src/shaders/vk/world_debug.frag
src/shaders/vk/world_debug.vert
```

## Fix and regression check

- `src/shaders/vk/ug2.vert:48-49`: Added the missing headlight-pool fields to `UG2Params` in the same order as the fragment block and C struct. The vertex shader compiled before the fix but its uniform block was too short. No rendering logic changed.
- `tools/ug2_layout_test.c:12-120`: Added a standalone C check that prints each C `offsetof` next to the reflected std140 offset for each stage. It checks order, offsets, types, array lengths and strides, and total block size.
- `Makefile:589-595`: Added `make ug2-layout-test` to compile the checker and pass it reflection from both stages.

Running the checker with the original vertex reflection reproduced the failure:

```text
size: C 1280, GLSL 1180; members: C 69, GLSL 61; binding: 0
size: C 1280, GLSL 1280; members: C 69, GLSL 69; binding: 0
ug2-layout-test: vertex FAIL, fragment PASS
```

`make ug2-layout-test` after the fix (same pool offsets in both stage tables; excerpt):

```text
C field                    C   GLSL  GLSL field
uPoolOn                 1180   1180  uPoolOn
uHeadPool               1184   1184  uHeadPool_unit
uPoolPad                1188   1188  uPoolPad
uPoolOrigin             1200   1200  uPoolOrigin
uPoolFwd                1216   1216  uPoolFwd
uPoolRight              1232   1232  uPoolRight
uPoolShape              1248   1248  uPoolShape
uPoolColor              1264   1264  uPoolColor
size: C 1280, GLSL 1280; members: C 69, GLSL 69; binding: 0
ug2-layout-test: vertex PASS, fragment PASS
```

## Rendering and sampler audit

- The headlight-pool projection, gating, blend and alpha, and the track-fog formula match desktop GL. The sky colour blend also matches in source. Vulkan reads the non-sampler uniforms through `UG2Params`; the samplers use separate descriptors.
- `src/rhi_vk.c:1414-1420` and `src/rhi_vk.c:3194-3218` map texture slot `n` to set 0, binding `n + 1`. The UG2 samplers use slots 0 through 6: base, two shadow maps, reflection colour and depth, environment cube, and headlight pool. The pool is bound at slot 6 in `src/main.c:13810`. The shadow-pass sampler uses slot 0, and HUD art and silhouette use slots 0 and 1. No declared sampler lacks a C binding path.
- Open: iOS runtime verification and same-scene Vulkan/OpenGL pixel parity. Compilation and source parity do not establish either.
