# Main menu comparison

Fresh **640×480** Quick Race frames, with the selection rim at its dim phase. OpenUG2 uses `build/maincmp-probe/run/p3-desktop/quick-45.png`. Retail uses `reports/parity/retail-emu/run-maincmp-native-1796690042/quick-4.png`. The stock `p3-desktop` script takes its five shots in the garage, so a separate run used the same launch arguments and a capture-only startup sequence. Retail ran with the rig's installed WidescreenFix settings and loaded the Player profile. The crop follows the 640×480 client bounds reported by X11, with no scaling. Retail navigation used only keys. Wine and Weston were stopped and the temporary resolution setting was restored.

RGB MAE is the mean absolute difference of all 8-bit channel values in each half-open crop `(x0,y0,x1,y1)`. Whole-frame MAE is **19.54**. Luma uses Rec. 709 weights on the captured RGB values. Values separated by a slash are OpenUG2 / retail.

| Region | Crop | RGB MAE | Observed difference |
| --- | --- | ---: | --- |
| Logo | (30,20,320,66) | 19.80 | Bright bounds are 221×30 / 222×31 px, both starting at (34,26), at luma ≥150. |
| Main Menu heading | (490,20,610,60) | 16.38 | Both start at y=32. The heading reaches luma p95 of 227 / 199. |
| Carousel rail | (28,76,612,138) | 18.88 | Rail edges land at y=75 and y=137 in both. Mean luma is 111 / 94. |
| Career, Quick Race, Online icons | (130,82,195,132), (285,82,355,132), (455,85,510,130) | 21.93 / 39.29 / 18.56 | OpenUG2 has more pixels at luma ≥150 in all three crops. Quick Race has 1,153 / 593 in the dim phase and 1,530 / 1,249 in the bright phase. Bright-phase center MAE is 31.22 using `quick-14.png` / `quick-5.png`. |
| Quick Race caption | (260,138,380,166) | 16.90 | OpenUG2 starts one pixel higher. Median RGB of green text pixels is (189,228,129) / (141,175,89), using G>100, G>B+25 and G>R. |
| Left and right walls | (6,166,140,324), (510,166,639,278) | 7.91 / 6.15 | The left wall has less visible texture in OpenUG2, with luma p95 of 17 / 39. The right wall is redder in retail, with mean RGB of (19,12,10) / (20,7,6). |
| Vehicle preview | (147,214,535,370) | **53.97** | Silver Golf / dark-blue coupe. Luma p95 is 254 / 182. Bright-phase MAE is 54.00. The car, paint, profile and renderer differ, so this measurement cannot isolate lighting. |
| Turntable lip | (40,390,600,425) | 15.60 | The yellow lip is brighter in OpenUG2, with luma p95 of 83 / 73. |
| Profile text | (57,437,146,467) | 18.41 | “No Profile” / “Player”. Visible pixels at luma ≥150 are 179 / 20. |
| Help bar | (460,425,620,480) | 16.25 | Both show Continue and Quit Game. OpenUG2's outlines are brighter, with crop luma p95 of 147 / 107. |

One Right press selects Customize in OpenUG2 and Online in retail. Retail reaches Customize on the third press, after LAN. Rail MAE is 27.26 after one press and 18.47 with both on Customize, using OpenUG2 `next.png` and retail `right-1.png` / `right-3.png`.

The preview is the largest measured difference. In the decrypted runtime image, the GarageMain path references the main menu at `0x4af451` and `0x4af47f`. The return path references both at `0x55b710` and `0x55b715`. These addresses identify the preview path. The mismatched vehicle state leaves the cause of the rendering delta unresolved.

The requested gate passed in `build/maincmp`. The build reported zero warnings and `p3-desktop` passed its log spec with five screenshots.

## Matched main-menu preview

The GarageMain references at `0x4af451` and `0x4af47f` configure the showroom and transition to UI_Main. The return at `0x55b710` pairs those packages through `0x555f10`. The car itself comes from the current GarageMain assembly at `0x8371b0`. Setup at `0x520651–0x520694` resolves the player-one selection at `0x83aab8` in the car database and assembles it through the record's virtual method and `0x4d8ec0`. The constructor passes the shared assembly through `0x4eacbf → 0x4d8c70`. Quick Race browsing updates the selection at `0x4e261b` and `0x4e26f7` and updates the same assembly. The last browsed car remains on the platform when the player backs out.

Profile deserialization at `0x5345b2` restores the selection key from payload offset `0xc5ab`. The startup selection before profile load was `0xa8ecfbe4` (`STOCK_RX8`, database car type 21). The rig's Player profile selects `0xa8ecfb5f` (`STOCK_RSX`, type 18). Retail creates stock keys from `STOCK_%s` at `0x51657c`, and its stock assembly takes the GLOBALB base-paint key at car record `+0x84c` through `0x503aac → 0x6370b6`. For the RSX, that key is `0x2d392eeb` and resolves to GLOSS_L2_COLOR09, RGB (12, 48, 100). A configured record resolves its model hash at serialized record `+0x1c` and applies the saved base-paint part key at `+0x11c` through `0x516cba → 0x516ad2 → 0x5038f7`.

OpenUG2 now resolves the selected database key in the active profile and uses the stock RX-8 when there is no usable selection. Loading a profile refreshes the preview. Quick Race browsing keeps the stock selection in the active profile payload for its next save. This replaces the earlier assumption that the last career car or the prologue preset supplies the startup preview.

Both 640×480 Quick Race frames use Player and the stock RSX. OpenUG2 loaded the same profile bytes from temporary storage without a car override. The frames are `build/maincar-capture/quick-45.png` and `reports/parity/retail-emu/run-maincar-verified-640/quick.png`. Retail's live base-paint slot contained `0x2d392eeb` at capture. Wine was driven with keys, then stopped with `wineserver -k` before Weston was stopped. The retail frame includes the game cursor over the car.

| Region | Crop | RGB MAE | Rec. 709 luma p95 (OpenUG2 / retail) |
| --- | --- | ---: | ---: |
| RSX preview | (147,214,535,370) | **40.77** | **228.27 / 182.27** |

OpenUG2 startup checks also selected the stock RX-8 with empty profile storage and the Celica with paint `0xb8bcbde5` when a disposable profile copy selected that configured record.
A keys-only OpenUG2 run browsed from the RSX to the A3 in Quick Race Car Select and returned to Main Menu with the A3 still on the platform (`build/maincar-capture/browse.log`).

The requested `build,p3-desktop` gate passed in `build/maincar` with zero build warnings and five screenshots.

## Main-menu lighting follow-up

The same matched RSX crop (147,214,535,370) was measured at frame 45 before and after the main menu began using the GarageMain stock lamp masks, cover blend and parked transforms. See the register and draw addresses in [FE-SHOWROOM.md](FE-SHOWROOM.md#main-menu-rsx-lighting).

| Capture | RGB MAE | Rec. 709 luma p95 |
| --- | ---: | ---: |
| Retail | 0.00 | 182.27 |
| OpenUG2 before | 40.77 | 228.27 |
| OpenUG2 after | 24.28 | 224.04 |

The frame pairs are `build/carlight-before/quick-45.png` and `build/carlight-after/quick-45.png` against the retail frame above. A local diagnostic that suppresses only the addition of the filtered overbright to the streak history measured MAE 22.88 and luma p95 183.33. Retail's main-menu draw executes the overbright and streak composite at `0x5ccba5` and `0x5ccbf0`.

### Pre-streak and raw scene comparisons

Retail captures use the same stock RSX and crop. The live comparison suppresses streak injection with a zero at `0x7875b8` (read at `0x5ccb59`) and bypasses grading with a zero at `0x870d00` (tested at `0x5cb9d8`). Restoring both values returned retail p95 to 181.52. OpenUG2 captures use the frame-45 shader ablations with the same profile. RGB MAE pairs OpenUG2 with retail at the same stage.

| Stage | Retail luma p95 | OpenUG2 luma p95 | RGB MAE |
| --- | ---: | ---: | ---: |
| Final | 182.27 | 224.04 | 24.28 |
| Streak injection suppressed | 133.59 | 183.33 | 22.09 |
| Grading and streak injection suppressed | 106.71 | 157.52 | 23.05 |
| Raw scene, separate environment-map pair | 106.09 | 157.52 | 23.06 |
| Raw scene with car environment term suppressed | 62.10 | 70.05 | 16.47 |

The raw p95 gap is 50.81. Suppressing car environment through `0x870cb8 → 0x5bd610` and its OpenUG2 shader equivalent reduces the paired gap from 51.43 to 7.96. In the raw OpenUG2-only specular ablation p95 is 133.14, with RGB MAE 20.52 to the retail capture with both highlights enabled. The matched environment ablation isolates the larger p95 contribution to the term sampled by `IDI_CAR_FX` at resource offset `0x3448`. The active stock paint uploads at `0x669035` and `0x66903d` establish the coefficient match for that material.

Retail pairs are in `build/carlight2-raw` and `build/carlight2-env`. OpenUG2 raw diagnostics are in `build/carlight2-open-raw`, `build/carlight2-open-no-env` and `build/carlight2-open-no-spec`.

### Stock paint alpha diagnostic

At the direct RSX paint draw returning to `0x5cf7c9`, the s1 binding at `0x668db4` supplies the paint RGB and reflection mask together. OpenUG2 sends the stock RGB with alpha 255 when drawing these ranges without a texture. Using **128/255**, the dominant alpha measured on retail's bound atlas, for those ranges alone gives the following 640×480 frame-45 comparison against the same retail reference. The retail shader multiplies the combined specular and environment highlight by diffuse alpha at `IDI_CAR_FX + 0x35bc`.

| Capture | RGB MAE | Rec. 709 luma p95 |
| --- | ---: | ---: |
| Retail | 0.00 | 182.27 |
| OpenUG2 at f71f7e9 | 24.28 | 224.04 |
| OpenUG2 with stock paint alpha diagnostic | 14.77 | 191.85 |
| OpenUG2 with reconstructed atlas on stock paint ranges | 14.72 | 191.85 |

The frame is `build/carlight2-alpha-final/quick-45.png`. With grading and streak injection suppressed, the same change moves p95 **157.52 → 118.53** and RGB MAE **23.05 → 16.61** against retail raw p95 **106.71**. The frame is `build/carlight2-alpha-raw/quick-45.png`. The diagnostic uses the stock `GLOSS` attribute. Retail builds the full spatial mask from the stock `_DOORLINE` and `_DOORLINE_MASK` textures at `0x611f10`.

The atlas diagnostic binds the reconstructed texture on the OpenUG2 stock paint ranges at draw time and uses the vertex UVs already present on those ranges. The frame is `build/carlight2-open-atlas/quick-45.png`. The construction and the texel comparison are recorded in [FE-SHOWROOM.md](FE-SHOWROOM.md#stock-rsx-paint-reflection-mask).
