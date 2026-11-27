# Front-end backdrop and loading screen (task AY)

## What retail draws behind UI_Main
- `UI_Main.fng` (FrontB.lzc) has 55 nodes and no full-screen image; the widest image is a 564 px menu bar [data, `tools/fng_dump.py --package UI_Main.fng`].
- No backdrop/background texture ships in FrontB.lzc, GlobalB.lzc, GLOBALA.BUN or LanguageTextures.bin: of 728 textures the only large pieces of art are `PC_LOAD` (1024x1024), `U2_LOADING_BG`/`LS_SPLASH` (the same loading art), `CARBONFIBRE`, `TRACK4000_MAP`.
- `MOVIES/` holds `IndustEast`, `IndustWest`, `Suburban`, `UpperClass` `.vp6` (district loops) [inferred: the menu backdrop movies]. The 3D showroom (`FRONTEND/PLATFORMS`) is a separate M4 item.
- Conclusion: retail's backdrop is a VP6 movie. Without a decoder the closest retail still is the shipped loading art.

## Implemented
- `src/fe_backdrop.h`: `febd_draw_cover` draws `PC_load.tga` below row 36% (the logo is drawn by the screen itself) dimmed to 150/255, bottom-anchored, covering the whole window at any aspect. `fem_draw` (`src/fe_menu.c`) uses it on every front-end screen that has no 3D car behind it.
- Loading screen: `febd_zoom_vertices` scales the authored `PC_Loading.fng` draw from the fit scale to the cover scale (crop biased 3:7 top:bottom so the logo survives); no letterbox bars at any aspect.
- Loading animation: `prepare_map_switch` (`src/main.c`) runs the CPU preparation on the loader thread job, uploads in 24-batch steps and presents a loading frame between polls/steps (`loading_present`). Same data, same order; `OPENUG2_LOADING_SYNC=1` restores the old blocking path for A/B timing; `OPENUG2_LOADING_SHOTS=<dir>` writes every 8th pump frame as PNG.

## Open
- VP6 backdrop movies (M3) replace the still when a decoder exists; the still is drawn only as a placeholder.
- The car-switch load and the first-world load before the window opens are still synchronous.
- Career in-race loading (`hud_draw_loading`) keeps its own layout.
