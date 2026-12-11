# Ratings with installed performance parts

Source is the decrypted PC main-menu capture used for the stock rating trace,
with image segments starting at `0x401000`, `0x783000` and `0x7e8000`, and the
owner's retail GLOBALB.BUN. Offsets below include the car record's `0x110`-byte
header. The retail builders take a pointer past that header.

## Preview and installed parts

- The performance shop preview at `0x54ff90` reads current and preview
  ratings using `0x5b53a0` (acceleration), `0x5b6a20` (top speed) and
  `0x5b5490` (handling).
- `0x5b4dc0` builds the physics block with `0x5ac4f0`, applies the unique
  flags with `0x5997e0`, then builds the acceleration curve at `0x5b5ab0`.
- `0x500100` looks up category and tier in GLOBALB chunk `0x34A15`. Each
  380-byte package has three 32-bit header fields (category, tier, count)
  and up to four 92-byte descriptors. `0x5a61a0` uses each descriptor's
  component ID at +0 to check installation and reads float axis shares at
  +48. The float `-1` marks an unused axis.
- `0x5a6580` sums shares in tier and descriptor order. Category level is
  three times the mean of the queried axes. When the mean is outside [0,1],
  the routine clamps each axis and recomputes the mean. The queried axis
  counts in category order are 1, 3, 2, 1, 1, 3, 1, 1, 1, 2.

## Fields that feed the bars

In this table, blending means `stock + (target - stock) × share`.

| Category | PC address | Rating inputs |
|---|---|---|
| Weight | `0x5a6b50` | Mass at `0x220` scales by the blend from 1 to `0x450`. Yaw scale at `0x270` blends toward `0x458`. |
| Transmission | `0x5a6bd0` | Round three times axis 2 to select the gearbox at `0x460`, `0x4a0` or `0x4e0`. Use the selected final drives, rear share, and ratios. Count consecutive nonzero forward ratios starting at gearbox +`0x28`. The acceleration bonus at `0x5b5426` instead rounds the category level and multiplies by `0.08 / 3`. |
| Nitrous | `0x5ac55b–0x5ac59f` | Bottle capacity `0x3b0` blends toward `0x690` by axis 0. Torque multiplier `0x3bc` blends toward `0x69c` by axis 1. Their product feeds both speed and acceleration. |
| Engine | `0x5a6d00` | Primary torque adds the nine samples at `0x530` scaled by axis 0. |
| Turbo | `0x5a6e30` | Secondary torque blends toward the nine samples at `0x620` by axis 0. The resulting secondary curve is also added into primary torque. The acceleration curve samples that combined primary curve. |
| Suspension | `0x5a6fa0` | Axis 0 blends progression and stiffness (`0x280/0x284`, `0x2a0/0x2a4`) toward the corresponding fields at `0x6d0/0x6d4` and `0x6f0/0x6f4`. Centre height `0x118` subtracts `0x710` scaled by axis 0. Axis 1 blends anti-roll fields `0x290/0x2b0` toward `0x6e0/0x700`. |
| Brakes | `0x5a7140` | Handling inputs `0x384/0x388` blend toward `0x6c0/0x6c4` by axis 0. |
| ECU | `0x5a71c0` | Round the category level to select idle, redline and limiter additions from `0x560/0x5a0/0x5e0`. The nine samples at `0x5f0` add to the combined torque by axis 0. An installed component 45, 46 or 51 clears the speed governor at `0x3a0`, even at zero ECU share. |
| Tires | `0x5a7360` | Front `0x1ec/0x1f0` and rear `0x20c/0x210` grip blend toward `0x65c/0x660` and `0x67c/0x680` by axis 0. |
| Aero | `0x5a74a0` | `0x374` adds `(0x6a0 + 0x6b0) × axis 0`. `0x378` adds `(0x6a4 + 0x6b4) × axis 1`. Here each offset denotes its field value. |

The captured byte at `0x7fc290` was 1. The branch at `0x5ac5df` then skips the
optional aero package selection at `0x5a6880`. The API takes explicit aero
component bits along with the rest of the installed set.

## Unique flags

`0x5997e0` checks 32-bit flags starting at offset `0x28` of the retail upgrade
state. The table indexes those flags from zero. The public mask uses the same
indices.

| Flag | Operation on the upgraded record |
|---|---|
| 0, weight | Multiply mass by `1 - record[0x3c0]`. |
| 1, transmission | Set rear share to `record[0x3c4]`. |
| 2, nitrous | Add `record[0x3c8]` to the nitrous torque multiplier. |
| 3, engine | Add the nine samples at `0x3e0` to combined torque. |
| 4, turbo | Add the nine samples at `0x428` to combined torque. The routine also updates secondary torque separately. |
| 6, brakes | Add `record[0x3cc]` to `0x384`. |
| 7, ECU | Add the nine samples at `0x404` to combined torque. |
| 8, tires | Add `0x3d0/0x3d4/0x3d8/0x3dc` to `0x1ec/0x20c/0x1f0/0x210`, respectively. |

Flag 5 has no branch in this routine.

## Verification

The vectors in `tools/car_rating_test.c` were checked by replaying the
captured x86 builder and three rating entry points with retail car records,
package descriptors and range data. Across 372 constructed inputs covering
all 31 player cars, the largest absolute difference from the C ratings was
less than 0.000001. The replay used the capture's main-menu settings with no
event-specific physics adjustments.
