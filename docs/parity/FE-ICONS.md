# Front-end icon compositing

## Career package and runtime data

`FRONTEND/FrontB.lzc` contains `UI_StartCareer.fng` at decompressed
bundle offset `0x4bba80`. `OPTION_1` and `OPTION_2` (name keys
`0x4b4e3888` and `0x4b4e3889`) start with white RGBA and full UVs.
Their `FadeIn` track `0x5b0d9106` has base alpha 255, a delta of −255
at 40 ms, and a delta of −135 at 180 ms. OpenUG2 evaluates the last key
to alpha 120.

| Entry | Texture key | TPK record offset | Format | Usage / blend |
| --- | --- | --- | --- | --- |
| Resume Career | `0x72c87f3c` | `0x3ac4c` | 128 × 64 DXT3, one level | 2 / 2 |
| Start New Career | `0x3cb92e26` | `0x37134` | 128 × 64 DXT3, one level | 2 / 2 |

The record bytes are at `+0x55` and `+0x56`. Both decoded
textures have white RGB throughout, including texels with zero alpha.
The DXT3 alpha plane supplies the icon coverage. The menu backing
`U2_MENU_BOX_WHITE` and selected highlight `U2_ICON_HIGHLIGHT` have
blend byte 1.

## Original engine evidence

Addresses come from the existing decrypted local
`reports/parity/car-fx/speed2-mem-mainmenu.local.bin` capture. Its
first section starts at VA `0x401000`, file offset 8.
`objdump -D -b binary -m i386 -M intel --adjust-vma=0x400ff8`
maps that section's instructions.

- The registration at `0x7f7f88` pairs `UI_StartCareer.fng` with
  `0x4ed710`. Its constructor selects the Career option setup
  `0x4af110` via vtable slot `+0x14`. The texture arguments appear at
  `0x4af21c` and `0x4af265`.
- The FNG draw submission at `0x51a615` goes through `0x5c7ea0` to
  `0x5c5020`, which binds the texture at `0x5c530b → 0x5bcc30`.
  `0x5bccbc` reads blend byte `+0x56`. Jump-table index 1 at
  `0x5bcf84` selects `0x5bccf3` for byte value 2. It passes
  D3D factors 5 and 2 (`SRCALPHA` and `ONE`) to `0x5bcbc0`.
  Byte value 1 selects `SRCALPHA` and `INVSRCALPHA`.
- The FE pass binds effect slot 8 at `0x5cbfd6`, using the
  `IDI_FE_FX` entry at `0x7ffcb0`. The pixel shader at effect
  resource offset `0x18f8` samples the texture, multiplies by
  diffuse RGBA, then doubles RGB at `0x1914` and preserves alpha.
  This makes the additive RGB contribution
  `2 × sampled.rgb × tint.rgb × sampled.a × tint.a`.
- The effect exposes base minification and magnification filters
  (`0x5d105e` and `0x5d108d` register the parameters). The default
  filter setting is 1 at `0x5be8e9`, which selects D3D linear
  minification at `0x5d209e` and magnification via `0x5be585`.
  The icon records supply only level zero. The shader uses the filtered
  texture sample directly. The observed difference is explained by
  the blend and RGB modulation without an sRGB conversion or a change
  to stored alpha.

## OpenUG2 change

The shared TPK record reader retains the blend byte for both raw records
and decoded slots. The UI renderer enables the additive FE calculation
for textures carrying mode 2. It multiplies the sampled RGB by the
effective alpha and the authored RGB gain in the shader, then adds that
contribution with `ONE / ONE`. This evaluates the source term before
the normalized framebuffer clamps RGB. Texture upload remains straight
RGBA8 with bilinear level-zero sampling in the default build. The FNG
tint and animation alpha continue to reach the shader through the
vertex color.

## Verification

Both OpenUG2 captures use the same local save, 800 × 600 viewport and
input sequence, with the screenshot taken at frame 80. The reference is
`reports/parity/retail-emu/run-fecar6/career-menu.png`. Both captures from
this worktree use the branch's Resume Career icon lookup, which displays
the disc-and-left-arrow artwork where the reference displays a diagonal
arrow. The selected sample measures the renderer change on the same
artwork in this worktree.

- Before and after are at `build/fe-icons/before/career-menu.png` and
  `build/fe-icons/after/career-menu.png`.
- An offscreen GL probe verified additive RGB saturation, transparent
  texels, fractional bilinear coverage, source-over draws between
  additive draws, and restoration of the caller's blend factors.
- The normal build and both check builds completed without compiler
  warnings. `make fe-screens-check` passed, and `make garage-check`
  passed for 31 cars and 11,102 options.

| Sample (x, y) | Before RGB | Blend only RGB | After RGB | Reference RGB |
| --- | --- | --- | --- | --- |
| Selected car body (417, 119) | 136, 144, 124 | 150, 158, 138 | 223, 231, 211 | 222, 235, 203 |
| Unselected car body (624, 118) | 152, 152, 151 | 185, 185, 184 | 255, 255, 255 | 255, 255, 255 |
| Unselected icon edge (601, 115) | 119, 119, 118 | 134, 134, 133 | 174, 174, 173 | 158, 158, 158 |
| Nearby backing (650, 115) | 93, 93, 92 | 93, 93, 92 | 93, 93, 92 | 79, 79, 78 |

Relative to the nearby backing, the edge adds 26 red levels before the
fix, 81 after it, and 79 in the reference.
