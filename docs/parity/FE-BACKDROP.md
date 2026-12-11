# Front-end backdrop and loading screen (task AY)

## What retail draws behind UI_Main
- `UI_Main.fng` (FrontB.lzc) has 55 nodes and no full-screen image; the widest image is a 564 px menu bar [data, `tools/fng_dump.py --package UI_Main.fng`].
- No backdrop/background texture ships in FrontB.lzc, GlobalB.lzc, GLOBALA.BUN or LanguageTextures.bin: of 728 textures the only large pieces of art are `PC_LOAD` (1024x1024), `U2_LOADING_BG`/`LS_SPLASH` (the same loading art), `CARBONFIBRE`, `TRACK4000_MAP`.
- `MOVIES/` holds `IndustEast`, `IndustWest`, `Suburban`, `UpperClass` `.vp6` (district loops) [inferred: the menu backdrop movies].
- Conclusion: retail's backdrop is a VP6 movie. Without a decoder the closest retail still is the shipped loading art.

## The 3D showroom behind UI_Main (tasks CF, CJ)
`src/fe_showroom.c` draws the platform room (`FRONTEND/PLATFORMS`) plus the car on it, and
`fem_draw` layers the menu over it; the still backdrop above is only used on the screens
that have no 3D car behind them. Two things about it are not local to that file:

- **Which car is on show** is decided in `main.c`, not the front end, because `fem_create`
  runs after the boot car load and cannot answer the question at boot.
  `fem_display_car_boot` reads the settings registry the same way the career does: with an
  active profile it shows the player's saved look (`fem_garage_saved_profile`); with none it
  shows the career's own default, i.e. preset row 0 of `GLOBALB` decoded through
  `ch_preset_row_zero` (`pc_list`/`pc_load`), which is `DDAY_PLAYER_CAR` -> `350Z`. A preset
  whose car folder is not installed is refused so a partial data install still shows a car.
  The boot log prints the choice as `showroom car: <car> (<source>)`.
- **How it sits** comes from `src/fe_showroom_car.h`, which mirrors the world car pass
  (`body_ride_height` in `main.c`): body and wheels share one vertical basis, and the pair is
  lifted as a whole onto the authored floor plane of the showroom disc. Re-zeroing the wheel
  meshes separately is what produced the arch gap. `--car` and an explicit profile look still
  win over the display choice; `fe_showroom_car_test` covers the arithmetic.

## Implemented
- `src/fe_backdrop.h`: `febd_draw_cover` cover-crops `PC_load.tga` onto the whole window at any aspect.
  The emitted quad is the window at the layout scale the caller's `febd_zoom_vertices(z)` will leave it
  (divided by `z`, since that call multiplies it back), centred on the layout origin, and the crop comes
  from the *source* rectangle: crop and quad share an aspect by construction, so the art is never
  stretched and never gapped. The previous cut sized the quad from the crop instead of from the window,
  which stretched the art 1.78x vertically at 1280x720 and 2.44x at 4:3, and anchored the band to the
  sheet's bottom edge, which the origin-centred zoom then pushed 280 px too low.
  `febd_cover_shift_y` is an explicit zero and must stay one: an origin-centred band needs no
  correction, and shifting it drags one edge inward, which reads as a letterbox bar. `fem_draw`
  (`src/fe_menu.c`) uses the cover on every front-end screen that has no 3D car behind it, dimmed to
  150/255 above row 36% (the logo is drawn by the screen itself), and passes the *same* `z` to the art
  as it later zooms by - the two calls are one contract; mismatching them re-crops the art rather than
  merely resizing it. `tools/fe_backdrop_test.c` asserts both shipped pairs in *window* pixels, because
  a layout coordinate reaches the window at `x * fit * z` and asserting layout extents is what let a
  wrong-by-the-zoom band pass the test before.
- Loading screen (task CC): retail shows the loading art full-bleed, undimmed, with the authored
  `LOADING` caption and its two green bars on top of it [data,
  `reports/parity/retail-emu/ref-retail-loading.png`, the retail executable under the project's Wine rig
  - the real career-start loader. It supersedes `reports/parity/cc/retail-emu/retail-loading-a.png`,
  which correlates only 0.42 with it and is twice as dark (inner mean 67.7 against 33.6), so a
  brightness target read off the old frame sends this screen the wrong way]. `fem_draw` draws the same
  texture from `febd_draw_cover_zoom` with `shade = 255` and `v0 = 0` (the whole art, no crop bias) and
  then rescales the authored `PC_Loading.fng` draw with `febd_zoom_vertices` from the fit scale to the
  cover scale, so the caption and bars follow the same zoom and there are no letterbox bars at any
  aspect. The caption and bars keep their authored z (70/100) *over* the art's 110, because
  `ug_scene_draw` sorts back to front - hiding them, as the darker frame suggested, deletes two
  elements retail actually draws.
  Two authored nodes cannot be used as-is and are hidden while LOADING is up (`fem_hide_nodes`, re-applied
  after every `build_screen` because `drop_view` clears the flag):
  - the scene's own copy of the art, `0xc51ce6f1`, stores `0x55555555` in its `UV1` property
    (90/170 in the 16-bit fixed point `ug_fng_value` decodes), so its quad covers only half the sheet
    [data, `tools/fng_dump.py --package PC_Loading.fng`, node 15];
  - the key-binding group `0xaf4a85eb` and the tip/chrome group `0x164e7598` are authored at sheet rows
    528..897, below the 480-tall layout, so retail clips them and never shows them, while our
    `gv_screen_draw` does not.
  The loading screen is drawn once per frame: `loading_present` (`src/main.c`) draws it at full window
  size and the frame-loop overlay pass skips `fem_draw` while `FEM_SCR_LOADING` is up, because that pass
  draws inside the world pass's 4:3 clip and a second draw re-letterboxed the screen it must fill.
- Loading animation: `prepare_map_switch` (`src/main.c`) runs the CPU preparation on the loader thread job, uploads in 24-batch steps and presents a loading frame between polls/steps (`loading_present`). Same data, same order; `OPENUG2_LOADING_SYNC=1` restores the old blocking path for A/B timing (note that the variable must be *unset* - `getenv` only tests presence, so `OPENUG2_LOADING_SYNC=` with an empty value still selects the blocking path); `OPENUG2_LOADING_SHOTS=<dir>` writes every 8th pump frame as PNG.

## Luminance against the retail career-start loader [task CC2]
Measured with `reports/parity/cc/measure.py` on a real capture of our own career-start loader
(`OPENUG2_LOADING_SHOTS`, 800x600 - the reference's own resolution), against
`reports/parity/retail-emu/ref-retail-loading.png`:

| | frame | inner | bands (6 row bands) |
|---|---|---|---|
| retail | 40.1 | 67.7 | 23 86 35 63 106 83 |
| ours | 52.4 | 80.1 | 35 97 46 76 118 96 |

Layout matches: no letterbox bars either side, the caption's green pixels are 2.25 % of the frame
against retail's 2.55 %, and the bright regions land in the same places (Rachel right, cars
bottom-left). Luminance is 18 % high overall, and 45 % high in the top strip alone (rows 0-60:
22.0 against 10.8). The band-by-band ratio is not constant (1.11 to 2.03), so no single multiplier
closes it: a `shade` that put the 67.7 mean on target would take the already-black retail top strip
(23) below ours and leave the mid-field wrong. The residual is therefore an art-content difference
between the shipped `PC_LOAD` sheet and what retail composites at this screen, not a blend, gamma or
vertex-colour error - our own art at full bright is 2.4x *darker* than our own art measured over the
old `retail-loading-a` target implied, and dimming it to hit a mean the reference does not have would
trade a measured 18 % for an unmeasured loss of the art's own contrast. Kept at `shade = 255`
(undimmed, as retail draws it) with the gap recorded rather than fitted.

## Open
- VP6 backdrop movies (M3) replace the still when a decoder exists; the still is drawn only as a placeholder.
- The car-switch load and the first-world load before the window opens are still synchronous.
- Career in-race loading (`hud_draw_loading`) keeps its own layout.
- Retail's authored progress bar (`ChromeGeneric_LoadingBar.tga`, `generic_loading_bar2.tga`) and the
  `LOADING` caption are off-sheet in `PC_Loading.fng`, so retail itself renders nothing that could be
  copied for a bar; ours likewise shows no bar (matches, not a gap).
