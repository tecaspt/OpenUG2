# Vulkan render targets

The Vulkan backend supports logical scene targets with RGBA8 sampled colour and
packed depth/stencil, generational handles, selection, clear, viewport, copies,
readback and automatic unselection at frame end. Scene colour is transitioned
for sampling after unselection and during an ordinary offscreen pass. The
existing pass API supplies RGBA8 and D16 targets and individual cube faces for
the reflection, post chain and environment paths.

The Vulkan smoke test exercises scene creation, selection, viewport, clear,
readback, nested passes, destruction and frame-end recovery alongside the
existing pass, cube and sampling checks. It runs with an offscreen SDL driver
and a software Vulkan implementation; synchronization validation is also used.

Real GPU and window presentation, visual parity in the game, and the complete
reflection, post-chain and car environment sequences with retail assets have not been tested.

## Feature paths

The Vulkan shader table now includes scene compositing, screen tint fallback,
and the opt-in multi-pass post chain. The road reflection and car environment
capture use the shared RGBA8/D16 pass implementation and the Vulkan UG2 shader;
road diagnostic readback uses the active-pass RHI operation. The pass transition
is tracked across a mid-pass readback and subsequent sampling.

`vk-target-features-test` exercises the scene compositor, three post-chain
frames including history, the tint fallback, road capture/blur/apply and diagnostic PNG, and all six
128x128 retail environment faces using the actual renderer helpers. It runs
with the offscreen SDL driver and software Vulkan, including synchronization
validation. GL pass, scene and compositor tests cover the corresponding GL paths.
Hardware GPU and window presentation, retail assets, in-game output and visual
parity remain untested; the game was not run.

A before/after GL compositor test captured the full output at two scales and
post-chain sample pixels; the captured bytes matched. The stripped GL game
binary differs because GL now contains the pass-readback entry point and tracks
the active pass colour attachment. The normal GL diagnostic rendering path is
unchanged.

The rear mirror uses the shared scene target and a Vulkan version of its border
and horizontal flip shader. Movie quads use the scene-composite shader. Showroom
and overbright have Vulkan shader variants; headless synthetic draws cover both.
Retail assets, movie playback and in-game visual parity remain untested.

## GL-only path audit

Paths are identified at their production entry points; the GL backend itself
(`src/rhi_gl.c` and `src/rhi_gl_state.c`) remains the GL implementation.

- Closed: scene target/composite and tint (`src/render_target.c:80`, `src/render_target.c:105`); post chain (`src/post_chain.c:85`); road reflection capture and readback (`src/render.c:330`); car environment (`src/render.c:790`); rear mirror (`src/rear_mirror.c:20`); movie quad (`src/movie_screen.c:192`); showroom and overbright (`src/fe_showroom.c:463`, `src/fe_showroom.c:496`).
- Remaining: authored frontend and SMS UI (`src/fe_menu.c:305`, `src/fe_menu.c:629`, `src/fe_menu.c:1714`, `src/fe_menu.c:1820`), pause UI (`src/pause_menu.c:241`, `src/pause_menu.c:723`) and post-race UI (`src/postrace.c:219`, `src/postrace.c:587`, `src/postrace.c:605`) use `src/ugui/ugui_gl.c:199`; Vulkan substitutes no-ops (`src/vk_ui_stubs.c:21`).
- Remaining: debug overlay (`src/main.c:6027`, `src/main.c:15982`, `src/debugui.cpp:1069`) is excluded from the Vulkan build (`Makefile:1127`).
- Closed: GPS marker shader and depth-only clear (`src/gps_marker.h`). The Vulkan feature test checks shader output, depth rejection and clearing without changing colour. Retail marker assets and in-game appearance remain untested.
